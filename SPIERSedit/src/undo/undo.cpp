/**
 * @file
 * Source: Undo
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "app/logging.h"
#include "project/curve.h"
#include "app/globals.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "undo/undo.h"
#include "project/projectmanager.h"

#include <QLocale>
#include <QScopeGuard>

#include <QHash>
#include <QSet>
#include <QStringList>

namespace {
/// Before XOR after, compressed; empty if the buffers are the same
QByteArray compressedXor(const uchar *before, const uchar *after, qsizetype size)
{
    if (memcmp(before, after, static_cast<size_t>(size)) == 0) return QByteArray();
    QByteArray difference(size, Qt::Uninitialized);
    uchar *out = reinterpret_cast<uchar *>(difference.data());
    for (qsizetype i = 0; i < size; i++) out[i] = before[i] ^ after[i];
    return qCompress(difference, 1); //mostly zeros: the fastest level compresses them well
}

/**
 *
 * As compressedXor(), for two grey images of the same size and format: only
 * the pixels are compared. The bytes that pad each row to a multiple of four
 * are never written and differ between copies (an image loaded from the
 * compressed slice cache or a file gets new ones), so they are left out: their
 * XOR is zero, and applying the change leaves them as they are.
 *
 **/
QByteArray compressedImageXor(const QImage &before, const QImage &after)
{
    const qsizetype rowBytes = (static_cast<qsizetype>(after.width()) * after.depth() + 7) / 8;
    const qsizetype stride = after.bytesPerLine();
    bool same = true;
    for (int y = 0; y < after.height() && same; y++)
    {
        same = memcmp(before.constScanLine(y), after.constScanLine(y), static_cast<size_t>(rowBytes)) == 0;
    }
    if (same) return QByteArray();
    QByteArray difference(after.sizeInBytes(), 0);
    for (int y = 0; y < after.height(); y++)
    {
        const uchar *beforeRow = before.constScanLine(y);
        const uchar *afterRow = after.constScanLine(y);
        uchar *out = reinterpret_cast<uchar *>(difference.data()) + y * stride;
        for (qsizetype i = 0; i < rowBytes; i++) out[i] = beforeRow[i] ^ afterRow[i];
    }
    return qCompress(difference, 1);
}

/// XORs @p change (as compressedXor() gave it) into @p target
void applyXor(uchar *target, qsizetype size, const QByteArray &change)
{
    const QByteArray difference = qUncompress(change);
    if (difference.size() != size)
    {
        qCWarning(lcUndo, "Undo: a stored change does not fit its buffer (%lld bytes for %lld); not applied",
                  static_cast<long long>(difference.size()), static_cast<long long>(size));
        return;
    }
    const uchar *in = reinterpret_cast<const uchar *>(difference.constData());
    for (qsizetype i = 0; i < size; i++) target[i] ^= in[i];
}

/// A curve's automatic range as the undo history keeps it
CurveAutomation automationOf(const Curve *curve)
{
    CurveAutomation automation;
    automation.automatic = curve->automaticallyInterpolated;
    automation.startSlice = curve->automaticStartSlice;
    automation.endSlice = curve->automaticEndSlice;
    return automation;
}

/// A curve's properties as the undo history keeps them
CurveProperties propertiesOf(const Curve *curve)
{
    CurveProperties properties;
    properties.name = curve->name;
    for (int c = 0; c < 3; c++) properties.colour[c] = curve->colour[c];
    properties.closed = curve->closed;
    properties.filled = curve->filled;
    properties.segment = curve->segment;
    properties.listOrder = curve->listOrder;
    return properties;
}

/// Bytes a stored point list holds
qint64 pointsSize(const PointList &points)
{
    return static_cast<qint64>(points.x.size() + points.y.size()) * static_cast<qint64>(sizeof(double)) + points.fixed.size();
}

/// Bytes counted for each curve change on top of its points (the change and its lists)
constexpr qint64 CURVE_CHANGE_OVERHEAD = 64;

/**
 *
 * Compares every curve, on every stored slice, with the curve baseline and
 * appends each difference to @p changes; with @p changes null, stops at the
 * first. A curve added since the baseline is compared with an empty curve
 * (so Undo empties it again). Curves compare at once where they still share
 * their lists with the baseline. Returns whether anything differs.
 *
 **/
bool compareCurvesWithBaseline(Project &project, QList<UndoCurveChange> *changes)
{
    const ProjectUndoHistory::CurveBaseline &baseline = project.undoHistory().curveBaseline();
    const QList<Curve *> curves = project.curves();
    static const PointList NO_POINTS;
    QHash<int, int> baselineIndex; //Curve::id to its place in the baseline
    for (int i = 0; i < baseline.ids.count() && i < baseline.points.count() && i < baseline.automation.count() && i < baseline.properties.count(); i++)
    {
        baselineIndex.insert(baseline.ids.at(i), i);
    }
    bool differs = false;
    for (const Curve *item : curves)
    {
        const int base = baselineIndex.value(item->id, -1);
        const bool known = base >= 0;
        const CurveAutomation automationBefore = known ? baseline.automation.at(base) : CurveAutomation();
        const CurveAutomation automationNow = automationOf(item);
        const CurveProperties propertiesNow = propertiesOf(item);
        // A curve added since the baseline is kept whole by its add step: its properties are not a change
        const CurveProperties propertiesBefore = known ? baseline.properties.at(base) : propertiesNow;
        if (automationNow != automationBefore || propertiesNow != propertiesBefore)
        {
            differs = true;
            if (!changes) return true;
            UndoCurveChange change;
            change.curveId = item->id;
            change.automationBefore = automationBefore;
            change.automationAfter = automationNow;
            change.propertiesBefore = propertiesBefore;
            change.propertiesAfter = propertiesNow;
            changes->append(change);
        }
        for (int slice = 0; slice < item->splinePoints.count(); slice++)
        {
            const PointList &now = *item->splinePoints.at(slice);
            const PointList &before = known && slice < baseline.points.at(base).count() ? baseline.points.at(base).at(slice) : NO_POINTS;
            if (now == before) continue;
            differs = true;
            if (!changes) return true;
            UndoCurveChange change;
            change.curveId = item->id;
            change.storedSlice = slice;
            change.before = before;
            change.after = now;
            changes->append(change);
        }
    }
    return differs;
}

} // namespace

/// Records how the editor's buffers differ from the baseline in @p event (the caller then makes them the baseline)
static void recordPixelChanges(Project &project, UndoEvent *event)
{
    event->pixelChanges.append(pixelChangesSinceBaseline(project));
}

/// Adds how the editor's buffers differ from the baseline to @p step's pixel changes (a run of one setting)
void mergePixelChangesIntoStep(Project &project, UndoEvent *step)
{
    for (const UndoPixelChange &change : pixelChangesSinceBaseline(project))
    {
        bool merged = false;
        for (int i = 0; i < step->pixelChanges.count(); i++)
        {
            if (step->pixelChanges.at(i).type != change.type) continue;
            // Both are XORs, one after the other: their XOR is the whole change
            QByteArray combined = qUncompress(step->pixelChanges.at(i).change);
            const QByteArray more = qUncompress(change.change);
            if (combined.size() != more.size())
            {
                qCWarning(lcUndo, "Undo: buffer %d changed size within a run; its change is not merged", change.type);
                merged = true;
                break;
            }
            uchar *out = reinterpret_cast<uchar *>(combined.data());
            const uchar *in = reinterpret_cast<const uchar *>(more.constData());
            bool any = false;
            for (qsizetype b = 0; b < combined.size(); b++)
            {
                out[b] ^= in[b];
                if (out[b]) any = true;
            }
            if (any) step->pixelChanges[i].change = qCompress(combined, 1);
            else step->pixelChanges.removeAt(i); //the run ended where it began
            merged = true;
            break;
        }
        if (!merged) step->pixelChanges.append(change);
    }
}

QList<UndoPixelChange> pixelChangesSinceBaseline(Project &project)
{
    QList<UndoPixelChange> changes;
    PixelBuffersLocker pixelsLocker(project);
    const ProjectUndoHistory::PixelBaseline &baseline = project.undoHistory().pixelBaseline();
    const QByteArray &masks = project.masks();
    const QByteArray &locks = project.locks();
    const QList<QImage *> &greyArrays = project.greyArrays();
    if (baseline.valid && baseline.slice == project.currentFile())
    {
        auto add = [&changes](int type, const uchar *before, qsizetype beforeSize, const uchar *after, qsizetype afterSize)
        {
            if (beforeSize != afterSize)
            {
                qCWarning(lcUndo, "Undo: buffer %d changed size (%lld to %lld bytes); its change is not kept",
                          type, static_cast<long long>(beforeSize), static_cast<long long>(afterSize));
                return;
            }
            UndoPixelChange change;
            change.type = type;
            change.change = compressedXor(before, after, afterSize);
            if (!change.change.isEmpty()) changes.append(change);
        };
        add(-3, reinterpret_cast<const uchar *>(baseline.masks.constData()), baseline.masks.size(),
            reinterpret_cast<const uchar *>(masks.constData()), masks.size());
        add(-2, reinterpret_cast<const uchar *>(baseline.locks.constData()), baseline.locks.size(),
            reinterpret_cast<const uchar *>(locks.constData()), locks.size());
        // A segment added since the baseline has nothing to compare with: Undo leaves it, as the old copies did
        for (int segment = 0; segment < baseline.greys.count() && segment < greyArrays.count(); segment++)
        {
            if (!greyArrays[segment]) continue;
            const QImage &before = baseline.greys[segment];
            const QImage &after = *greyArrays[segment];
            if (before.size() != after.size() || before.bytesPerLine() != after.bytesPerLine() || before.depth() != after.depth())
            {
                qCWarning(lcUndo, "Undo: grey image %d changed size or format; its change is not kept", segment);
                continue;
            }
            UndoPixelChange change;
            change.type = segment;
            change.change = compressedImageXor(before, after);
            if (!change.change.isEmpty()) changes.append(change);
        }
    }
    else if (baseline.valid)
    {
        qCWarning(lcUndo, "Undo: the pixel baseline is of slice %d, not %d; this step keeps no changes", baseline.slice, project.currentFile());
    }
    return changes;
}

void captureUndoBaseline(Project &project)
{
    PixelBuffersLocker pixelsLocker(project);
    ProjectUndoHistory::PixelBaseline &baseline = project.undoHistory().pixelBaseline();
    baseline.valid = true;
    baseline.slice = project.currentFile();
    baseline.masks = project.masks();
    baseline.locks = project.locks();
    baseline.greys.clear();
    for (const QImage *grey : project.greyArrays()) baseline.greys.append(grey ? *grey : QImage());
}

bool resetToUndoBaseline(Project &project)
{
    PixelBuffersLocker pixelsLocker(project);
    const ProjectUndoHistory::PixelBaseline &baseline = project.undoHistory().pixelBaseline();
    if (!baseline.valid || baseline.slice != project.currentFile())
    {
        qCWarning(lcUndo, "Undo: no pixel baseline for slice %d (it is of slice %d); the step's pixel change is not applied",
                  project.currentFile(), baseline.valid ? baseline.slice : -1);
        return false;
    }
    QByteArray &masks = project.masks();
    QByteArray &locks = project.locks();
    QList<QImage *> &greyArrays = project.greyArrays();
    if (masks.size() == baseline.masks.size() && masks != baseline.masks) masks = baseline.masks;
    if (locks.size() == baseline.locks.size() && locks != baseline.locks) locks = baseline.locks;
    for (int segment = 0; segment < baseline.greys.count() && segment < greyArrays.count(); segment++)
    {
        QImage *grey = greyArrays[segment];
        if (grey && grey->sizeInBytes() == baseline.greys[segment].sizeInBytes() && *grey != baseline.greys[segment]) *grey = baseline.greys[segment];
    }
    return true;
}

void captureCurveUndoBaseline(Project &project)
{
    ProjectUndoHistory::CurveBaseline &baseline = project.undoHistory().curveBaseline();
    baseline.valid = true;
    baseline.ids.clear();
    baseline.automation.clear();
    baseline.properties.clear();
    baseline.points.clear();
    for (const Curve *curve : project.curves())
    {
        baseline.ids.append(curve->id);
        baseline.automation.append(automationOf(curve));
        baseline.properties.append(propertiesOf(curve));
        QList<PointList> points;
        points.reserve(curve->splinePoints.count());
        for (const PointList *slicePoints : curve->splinePoints) points.append(*slicePoints);
        baseline.points.append(points);
    }
}

bool curvesDifferFromUndoBaseline(Project &project)
{
    if (!project.undoHistory().curveBaseline().valid) return true;
    return compareCurvesWithBaseline(project, nullptr);
}

bool applyUndoCurveChanges(Project &project, const UndoEvent &event, bool after)
{
    QHash<int, Curve *> curveWithId;
    for (Curve *curve : project.curves()) curveWithId.insert(curve->id, curve);
    const ProjectSlices slices = project.slices();
    bool applied = false;
    bool propertiesChanged = false;
    for (const UndoCurveChange &change : event.curveChanges)
    {
        Curve *curve = curveWithId.value(change.curveId, nullptr);
        if (!curve) continue; //the curve has been deleted
        if (change.storedSlice < 0)
        {
            const CurveAutomation &automation = after ? change.automationAfter : change.automationBefore;
            curve->automaticallyInterpolated = automation.automatic;
            curve->automaticStartSlice = automation.startSlice;
            curve->automaticEndSlice = automation.endSlice;
            const CurveProperties &properties = after ? change.propertiesAfter : change.propertiesBefore;
            const CurveProperties current = propertiesOf(curve);
            if (properties != current)
            {
                // A segment-linked curve's shape and segment decide that segment's pixels: its slices change, as the panel's edits mark them
                const bool segmentPixels = (current.segment != 0 || properties.segment != 0)
                                           && (current.closed != properties.closed || current.filled != properties.filled || current.segment != properties.segment);
                curve->name = properties.name;
                for (int c = 0; c < 3; c++) curve->colour[c] = properties.colour[c];
                curve->closed = properties.closed;
                curve->filled = properties.filled;
                curve->segment = properties.segment;
                curve->listOrder = properties.listOrder;
                propertiesChanged = true;
                for (int j = 0; segmentPixels && j < slices.files.count(); j++)
                {
                    const int stored = j * slices.zsparsity;
                    if (stored < curve->splinePoints.count() && curve->splinePoints[stored]->count > 0) project.setFileDirty(j, true);
                }
            }
        }
        else
        {
            if (change.storedSlice >= curve->splinePoints.count()) continue;
            *curve->splinePoints[change.storedSlice] = after ? change.after : change.before;
        }
        applied = true;
    }
    // Saved with the project (as before, the slices of a curve linked to a segment are not marked changed)
    if (applied) project.setCurvesDirty(true);
    return propertiesChanged;
}

bool UndoOutputObjectRecord::operator==(const UndoOutputObjectRecord &other) const
{
    return name == other.name && resample == other.resample && colour[0] == other.colour[0] && colour[1] == other.colour[1]
           && colour[2] == other.colour[2] && componentMasks == other.componentMasks && componentSegments == other.componentSegments
           && curveComponents == other.curveComponents && listOrder == other.listOrder && isGroup == other.isGroup && parent == other.parent
           && key == other.key && show == other.show && merge == other.merge && expanded == other.expanded;
}

QList<UndoCurveRecord> currentCurveRecords(Project &project)
{
    QList<UndoCurveRecord> records;
    const QList<Curve *> curves = project.curves();
    for (int i = 0; i < curves.count(); i++)
    {
        const Curve *curve = curves.at(i);
        UndoCurveRecord record;
        record.index = i;
        record.id = curve->id;
        record.properties = propertiesOf(curve);
        record.automation = automationOf(curve);
        record.points.reserve(curve->splinePoints.count());
        for (const PointList *points : curve->splinePoints) record.points.append(*points);
        records.append(record);
    }
    return records;
}

QList<UndoOutputObjectRecord> currentOutputObjectRecords(Project &project)
{
    QList<UndoOutputObjectRecord> records;
    for (const OutputObject *object : project.outputObjects())
    {
        UndoOutputObjectRecord record;
        record.name = object->name;
        record.resample = object->resample;
        for (int c = 0; c < 3; c++) record.colour[c] = object->colour[c];
        record.componentMasks = object->componentMasks;
        record.componentSegments = object->componentSegments;
        record.curveComponents = object->curveComponents;
        record.listOrder = object->listOrder;
        record.isGroup = object->isGroup;
        record.parent = object->parent;
        record.key = object->key;
        record.show = object->show;
        record.merge = object->merge;
        record.expanded = object->expanded;
        records.append(record);
    }
    return records;
}

Curve *curveFromRecord(Project &project, const UndoCurveRecord &record)
{
    Curve *curve = new Curve(project, record.properties.name); //takes a new Id and colour: both replaced below
    curve->id = record.id;
    for (int c = 0; c < 3; c++) curve->colour[c] = record.properties.colour[c];
    curve->closed = record.properties.closed;
    curve->filled = record.properties.filled;
    curve->segment = record.properties.segment;
    curve->listOrder = record.properties.listOrder;
    curve->automaticallyInterpolated = record.automation.automatic;
    curve->automaticStartSlice = record.automation.startSlice;
    curve->automaticEndSlice = record.automation.endSlice;
    for (int slice = 0; slice < curve->splinePoints.count() && slice < record.points.count(); slice++) *curve->splinePoints[slice] = record.points.at(slice);
    return curve;
}

OutputObject *outputObjectFromRecord(Project &project, const UndoOutputObjectRecord &record)
{
    OutputObject *object = new OutputObject(project, record.name);
    object->resample = record.resample;
    for (int c = 0; c < 3; c++) object->colour[c] = record.colour[c];
    object->componentMasks = record.componentMasks;
    object->componentSegments = record.componentSegments;
    object->curveComponents = record.curveComponents;
    object->listOrder = record.listOrder;
    object->isGroup = record.isGroup;
    object->parent = record.parent;
    object->key = record.key;
    object->show = record.show;
    object->merge = record.merge;
    object->expanded = record.expanded;
    object->tempSelected = false;
    return object;
}

bool UndoOutputSettings::operator==(const UndoOutputSettings &other) const
{
    return slicePerMM == other.slicePerMM && pixPerMM == other.pixPerMM && skewDown == other.skewDown && skewLeft == other.skewLeft
           && mirroring == other.mirroring && firstOutputFile == other.firstOutputFile && lastOutputFile == other.lastOutputFile
           && xyDownsample == other.xyDownsample && zDownsample == other.zDownsample && pixelSensitivity == other.pixelSensitivity;
}

bool UndoMaskProperties::operator==(const UndoMaskProperties &other) const
{
    if (id != other.id) return false;
    for (int c = 0; c < 3; c++)
    {
        if (foreColour[c] != other.foreColour[c] || backColour[c] != other.backColour[c]) return false;
    }
    return name == other.name && show == other.show && write == other.write && contrast == other.contrast && lock == other.lock
           && listOrder == other.listOrder;
}

bool UndoSegmentProperties::operator==(const UndoSegmentProperties &other) const
{
    return id == other.id && name == other.name && colour[0] == other.colour[0] && colour[1] == other.colour[1] && colour[2] == other.colour[2]
           && locked == other.locked && activated == other.activated && listOrder == other.listOrder;
}

QList<UndoMaskProperties> currentMaskProperties(Project &project)
{
    QList<UndoMaskProperties> list;
    for (const Mask *mask : project.maskSettings())
    {
        UndoMaskProperties properties;
        properties.id = mask->id;
        properties.name = mask->name;
        for (int c = 0; c < 3; c++)
        {
            properties.foreColour[c] = mask->foreColour[c];
            properties.backColour[c] = mask->backColour[c];
        }
        properties.show = mask->show;
        properties.write = mask->write;
        properties.contrast = mask->contrast;
        properties.lock = mask->lock;
        properties.listOrder = mask->listOrder;
        list.append(properties);
    }
    return list;
}

QList<UndoSegmentProperties> currentSegmentProperties(Project &project)
{
    QList<UndoSegmentProperties> list;
    for (const Segment *segment : project.segments())
    {
        UndoSegmentProperties properties;
        properties.id = segment->id;
        properties.name = segment->name;
        for (int c = 0; c < 3; c++) properties.colour[c] = segment->colour[c];
        properties.locked = segment->locked;
        properties.activated = segment->activated;
        properties.listOrder = segment->listOrder;
        list.append(properties);
    }
    return list;
}

bool UndoSegmentGeneration::operator==(const UndoSegmentGeneration &other) const
{
    return id == other.id && linPercent[0] == other.linPercent[0] && linPercent[1] == other.linPercent[1] && linPercent[2] == other.linPercent[2]
           && linGlobal == other.linGlobal && linInvert == other.linInvert && rangeBase == other.rangeBase && rangeTop == other.rangeTop;
}

bool UndoGenerationSettings::operator==(const UndoGenerationSettings &other) const
{
    const ProjectGenerationSettings &a = project;
    const ProjectGenerationSettings &b = other.project;
    return segments == other.segments && a.lceBoost == b.lceBoost && a.lceRadius == b.lceRadius && a.lceAdjust == b.lceAdjust
           && a.rangeHardFill == b.rangeHardFill && a.rangeSelectedOnly == b.rangeSelectedOnly && a.hiddenMasksLocked == b.hiddenMasksLocked
           && a.gradientDensity == b.gradientDensity && a.gradientMinDist == b.gradientMinDist && a.gradientMinDistValue == b.gradientMinDistValue
           && a.gradientMaxDist == b.gradientMaxDist && a.gradientMaxDistValue == b.gradientMaxDistValue && a.radialCentreX == b.radialCentreX
           && a.radialCentreY == b.radialCentreY && a.radialRadius == b.radialRadius && a.radialAdjust == b.radialAdjust;
}

UndoGenerationSettings currentGenerationSettings(Project &project)
{
    UndoGenerationSettings settings;
    for (const Segment *segment : project.segments())
    {
        UndoSegmentGeneration generation;
        generation.id = segment->id;
        for (int c = 0; c < 3; c++) generation.linPercent[c] = segment->linPercent[c];
        generation.linGlobal = segment->linGlobal;
        generation.linInvert = segment->linInvert;
        generation.rangeBase = segment->rangeBase;
        generation.rangeTop = segment->rangeTop;
        settings.segments.append(generation);
    }
    settings.project = project.generationSettings();
    return settings;
}

UndoOutputSettings currentOutputSettings(Project &project)
{
    UndoOutputSettings settings;
    settings.slicePerMM = project.slicePerMM();
    settings.pixPerMM = project.pixPerMM();
    const ProjectDisplaySettings display = project.displaySettings();
    settings.skewDown = display.skewDown;
    settings.skewLeft = display.skewLeft;
    const ProjectOutputSettings output = project.outputSettings();
    settings.mirroring = output.mirroring;
    settings.firstOutputFile = output.firstOutputFile;
    settings.lastOutputFile = output.lastOutputFile;
    settings.xyDownsample = output.xyDownsample;
    settings.zDownsample = output.zDownsample;
    settings.pixelSensitivity = output.pixelSensitivity;
    return settings;
}

void applyUndoPixelChanges(Project &project, const UndoEvent &event)
{
    PixelBuffersLocker pixelsLocker(project);
    QByteArray &masks = project.masks();
    QByteArray &locks = project.locks();
    QList<QImage *> &greyArrays = project.greyArrays();
    for (const UndoPixelChange &change : event.pixelChanges)
    {
        if (change.type == -3) applyXor(reinterpret_cast<uchar *>(masks.data()), masks.size(), change.change);
        else if (change.type == -2) applyXor(reinterpret_cast<uchar *>(locks.data()), locks.size(), change.change);
        else if (change.type >= 0 && change.type < greyArrays.count() && greyArrays[change.type])
            applyXor(greyArrays[change.type]->bits(), greyArrays[change.type]->sizeInBytes(), change.change);
    }
}

//constructor for event object - it records the changes since the newest step OR stores a move event
//If it's not a move event (e.g. from timer) it's passed -1, -1
UndoEvent::UndoEvent(Project &project, int fromFile, int toFile)
{
    const QList<Segment *> segments = project.segments();
    const int segmentCount = project.segmentCount();
    bool ok = false;
    fileNumber = fromFile;
    fileTo = toFile;
    if (project.masksUndoDirty() || project.locksUndoDirty() || project.curvesUndoDirty()) ok = true;
    else for (int i = 0; i < segmentCount; i++) if (segments[i]->undoDirty) ok = true;

    // For the undo history panel: what changed since the last step (callers that know better replace it)
    slice = project.currentFile();
    created = QDateTime::currentDateTime();
    QStringList changed;
    if (project.masksUndoDirty()) changed << QStringLiteral("masks");
    if (project.locksUndoDirty()) changed << QStringLiteral("locks");
    if (project.curvesUndoDirty()) changed << QStringLiteral("curves");
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->undoDirty)
        {
            changed << QStringLiteral("segments");
            break;
        }
    }
    if (fileNumber >= 0) description = QStringLiteral("Leave slice %1").arg(fileNumber + 1);
    else if (changed.isEmpty()) description = QStringLiteral("No change");
    else description = QStringLiteral("Edited ") + changed.join(QStringLiteral(", "));

    // The pixel buffers: only how they changed since the newest step (a slice change keeps none)
    if (ok && fileNumber < 0)
    {
        storedPixels = true;
        segmentsStored = segmentCount;
        recordPixelChanges(project, this);
        captureUndoBaseline(project);
        // The curves on every slice: what changed since the newest step (nothing for a start, which has no baseline yet)
        if (project.undoHistory().curveBaseline().valid) compareCurvesWithBaseline(project, &curveChanges);
        captureCurveUndoBaseline(project);
    }
    for (int i = 0; i < segmentCount; i++)
    {
        segments[i]->undoDirty = false;
    }

    project.setMasksUndoDirty(false);
    project.setLocksUndoDirty(false);
    project.setCurvesUndoDirty(false);
}

// The undo history counts the memory: dataSize() and ProjectUndoHistory::STEP_OVERHEAD for each step
qint64 UndoEvent::dataSize() const
{
    qint64 size = 0;
    for (const UndoCurveChange &change : curveChanges)
    {
        size += CURVE_CHANGE_OVERHEAD + pointsSize(change.before) + pointsSize(change.after)
                + (change.propertiesBefore.name.size() + change.propertiesAfter.name.size()) * 2;
    }
    for (const QList<UndoCurveRecord> *records : {&curvesRemoved, &curvesAdded})
    {
        for (const UndoCurveRecord &record : *records)
        {
            size += CURVE_CHANGE_OVERHEAD + record.properties.name.size() * 2;
            for (const PointList &points : record.points) size += pointsSize(points);
        }
    }
    if (storedOutputSettings) size += 2 * static_cast<qint64>(sizeof(UndoOutputSettings));
    if (storedGenerationSettings)
    {
        size += 2 * static_cast<qint64>(sizeof(UndoGenerationSettings))
                + (generationSettingsBefore.segments.count() + generationSettingsAfter.segments.count()) * static_cast<qint64>(sizeof(UndoSegmentGeneration));
    }
    size += maskChanges.count() * (CURVE_CHANGE_OVERHEAD + 2 * static_cast<qint64>(sizeof(UndoMaskProperties)));
    size += segmentChanges.count() * (CURVE_CHANGE_OVERHEAD + 2 * static_cast<qint64>(sizeof(UndoSegmentProperties)));
    for (const QList<UndoOutputObjectRecord> *records : {&outputObjectsBefore, &outputObjectsAfter})
    {
        for (const UndoOutputObjectRecord &record : *records)
        {
            size += CURVE_CHANGE_OVERHEAD + record.name.size() * 2
                    + (record.componentMasks.size() + record.componentSegments.size() + record.curveComponents.size()) * static_cast<qint64>(sizeof(int));
        }
    }
    for (const UndoPixelChange &change : pixelChanges) size += change.change.size();
    for (const ThreeDStrokeSlice &record : otherSlices) size += ThreeDStroke::storedSize(record);
    return size;
}

void storeUndoEvent(Project &project, UndoEvent *event)
{
    project.undoHistory().addUndo(ProjectUndoHistory::Step(event), event->dataSize(), event->fileNumber != -1);
}

//Copy undo information back whence it came - assumes currentfile is correct
void UndoEvent::undo(Project &project, const std::function<void(int)> &goToSlice)
{
    const QList<Segment *> segments = project.segments();
    if (fileNumber != -1) //move event
    {
        project.undoHistory().setStoringSuppressed(true); //flag the move system not to store a new undo event
        goToSlice(fileNumber); //will move image - WILL also create a new undo[0]
        project.undoHistory().setStoringSuppressed(false);
    }
    else
    {
        // The pixel buffers were put in this step's state by the caller (applyUndoPixelChanges()): mark them changed
        if (storedPixels)
        {
            project.setMasksDirty(true);
            project.setMasksUndoDirty(false);
            project.setLocksDirty(true);
            project.setLocksUndoDirty(false);
            for (int i = 0; i < segmentsStored && i < segments.count(); i++)
            {
                segments[i]->dirty = true;
                segments[i]->undoDirty = false;
            }
        }
    }
}

//Similar to undo - but moves work in opposite direction
void UndoEvent::redo(Project &project, const std::function<void(int)> &goToSlice)
{
    const QList<Segment *> segments = project.segments();
    if (fileNumber != -1) //move event
    {
        project.undoHistory().setStoringSuppressed(true); //flag the move system not to store a new undo event
        goToSlice(fileTo); //will move image
        project.undoHistory().setStoringSuppressed(false);
    }
    else
    {
        // The pixel buffers were put in this step's state by the caller (applyUndoPixelChanges()): mark them changed
        if (storedPixels)
        {
            project.setMasksDirty(true);
            project.setMasksUndoDirty(false);
            project.setLocksDirty(true);
            project.setLocksUndoDirty(false);
            for (int i = 0; i < segmentsStored && i < segments.count(); i++)
            {
                segments[i]->dirty = true;
                segments[i]->undoDirty = false;
            }
        }
    }
}

