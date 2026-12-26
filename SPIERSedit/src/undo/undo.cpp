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

#include "project/curve.h"
#include "app/globals.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "undo/undo.h"

#include <QCheckBox>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>

#include <QHash>
#include <QSet>
#include <QStringList>

namespace
{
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
        qWarning("Undo: a stored change does not fit its buffer (%lld bytes for %lld); not applied",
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
    automation.automatic = curve->AutomaticallyInterpolated;
    automation.startSlice = curve->AutomaticStartSlice;
    automation.endSlice = curve->AutomaticEndSlice;
    return automation;
}

/// A curve's properties as the undo history keeps them
CurveProperties propertiesOf(const Curve *curve)
{
    CurveProperties properties;
    properties.name = curve->Name;
    for (int c = 0; c < 3; c++) properties.colour[c] = curve->Colour[c];
    properties.closed = curve->Closed;
    properties.filled = curve->Filled;
    properties.segment = curve->Segment;
    properties.listOrder = curve->ListOrder;
    return properties;
}

/// Bytes a stored point list holds
qint64 pointsSize(const PointList &points)
{
    return static_cast<qint64>(points.X.size() + points.Y.size()) * static_cast<qint64>(sizeof(double)) + points.Fixed.size();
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
bool compareCurvesWithBaseline(QList<UndoCurveChange> *changes)
{
    const ProjectUndoHistory::CurveBaseline &baseline = requireProject()->undoHistory().curveBaseline();
    const QList<Curve *> curves = requireProject()->curves();
    static const PointList NO_POINTS;
    QHash<int, int> baselineIndex; //Curve::Id to its place in the baseline
    for (int i = 0; i < baseline.ids.count() && i < baseline.points.count() && i < baseline.automation.count() && i < baseline.properties.count(); i++)
    {
        baselineIndex.insert(baseline.ids.at(i), i);
    }
    bool differs = false;
    for (const Curve *item : curves)
    {
        const int base = baselineIndex.value(item->Id, -1);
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
            change.CurveId = item->Id;
            change.AutomationBefore = automationBefore;
            change.AutomationAfter = automationNow;
            change.PropertiesBefore = propertiesBefore;
            change.PropertiesAfter = propertiesNow;
            changes->append(change);
        }
        for (int slice = 0; slice < item->SplinePoints.count(); slice++)
        {
            const PointList &now = *item->SplinePoints.at(slice);
            const PointList &before = known && slice < baseline.points.at(base).count() ? baseline.points.at(base).at(slice) : NO_POINTS;
            if (now == before) continue;
            differs = true;
            if (!changes) return true;
            UndoCurveChange change;
            change.CurveId = item->Id;
            change.StoredSlice = slice;
            change.Before = before;
            change.After = now;
            changes->append(change);
        }
    }
    return differs;
}

/// How the editor's buffers differ from the pixel baseline (empty if it is of another slice)
QList<UndoPixelChange> pixelChangesSinceBaseline();

/// Records how the editor's buffers differ from the baseline in @p event (the caller then makes them the baseline)
void recordPixelChanges(UndoEvent *event)
{
    event->PixelChanges.append(pixelChangesSinceBaseline());
}

/// Adds how the editor's buffers differ from the baseline to @p step's pixel changes (a run of one setting)
void mergePixelChangesIntoStep(UndoEvent *step)
{
    for (const UndoPixelChange &change : pixelChangesSinceBaseline())
    {
        bool merged = false;
        for (int i = 0; i < step->PixelChanges.count(); i++)
        {
            if (step->PixelChanges.at(i).Type != change.Type) continue;
            // Both are XORs, one after the other: their XOR is the whole change
            QByteArray combined = qUncompress(step->PixelChanges.at(i).Change);
            const QByteArray more = qUncompress(change.Change);
            if (combined.size() != more.size())
            {
                qWarning("Undo: buffer %d changed size within a run; its change is not merged", change.Type);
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
            if (any) step->PixelChanges[i].Change = qCompress(combined, 1);
            else step->PixelChanges.removeAt(i); //the run ended where it began
            merged = true;
            break;
        }
        if (!merged) step->PixelChanges.append(change);
    }
}

QList<UndoPixelChange> pixelChangesSinceBaseline()
{
    QList<UndoPixelChange> changes;
    PixelBuffersLocker pixelsLocker;
    const ProjectUndoHistory::PixelBaseline &baseline = requireProject()->undoHistory().pixelBaseline();
    const QByteArray &masks = requireProject()->masks();
    const QByteArray &locks = requireProject()->locks();
    const QList<QImage *> &greyArrays = requireProject()->greyArrays();
    if (baseline.valid && baseline.slice == requireProject()->currentFile())
    {
        auto add = [&changes](int type, const uchar *before, qsizetype beforeSize, const uchar *after, qsizetype afterSize)
        {
            if (beforeSize != afterSize)
            {
                qWarning("Undo: buffer %d changed size (%lld to %lld bytes); its change is not kept",
                         type, static_cast<long long>(beforeSize), static_cast<long long>(afterSize));
                return;
            }
            UndoPixelChange change;
            change.Type = type;
            change.Change = compressedXor(before, after, afterSize);
            if (!change.Change.isEmpty()) changes.append(change);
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
                qWarning("Undo: grey image %d changed size or format; its change is not kept", segment);
                continue;
            }
            UndoPixelChange change;
            change.Type = segment;
            change.Change = compressedImageXor(before, after);
            if (!change.Change.isEmpty()) changes.append(change);
        }
    }
    else if (baseline.valid)
    {
        qWarning("Undo: the pixel baseline is of slice %d, not %d; this step keeps no changes", baseline.slice, requireProject()->currentFile());
    }
    return changes;
}
}

void CaptureUndoBaseline()
{
    PixelBuffersLocker pixelsLocker;
    ProjectUndoHistory::PixelBaseline &baseline = requireProject()->undoHistory().pixelBaseline();
    baseline.valid = true;
    baseline.slice = requireProject()->currentFile();
    baseline.masks = requireProject()->masks();
    baseline.locks = requireProject()->locks();
    baseline.greys.clear();
    for (const QImage *grey : requireProject()->greyArrays()) baseline.greys.append(grey ? *grey : QImage());
}

bool ResetToUndoBaseline()
{
    PixelBuffersLocker pixelsLocker;
    const ProjectUndoHistory::PixelBaseline &baseline = requireProject()->undoHistory().pixelBaseline();
    if (!baseline.valid || baseline.slice != requireProject()->currentFile())
    {
        qWarning("Undo: no pixel baseline for slice %d (it is of slice %d); the step's pixel change is not applied",
                 requireProject()->currentFile(), baseline.valid ? baseline.slice : -1);
        return false;
    }
    QByteArray &masks = requireProject()->masks();
    QByteArray &locks = requireProject()->locks();
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    if (masks.size() == baseline.masks.size() && masks != baseline.masks) masks = baseline.masks;
    if (locks.size() == baseline.locks.size() && locks != baseline.locks) locks = baseline.locks;
    for (int segment = 0; segment < baseline.greys.count() && segment < greyArrays.count(); segment++)
    {
        QImage *grey = greyArrays[segment];
        if (grey && grey->sizeInBytes() == baseline.greys[segment].sizeInBytes() && *grey != baseline.greys[segment]) *grey = baseline.greys[segment];
    }
    return true;
}

void CaptureCurveUndoBaseline()
{
    ProjectUndoHistory::CurveBaseline &baseline = requireProject()->undoHistory().curveBaseline();
    baseline.valid = true;
    baseline.ids.clear();
    baseline.automation.clear();
    baseline.properties.clear();
    baseline.points.clear();
    for (const Curve *curve : requireProject()->curves())
    {
        baseline.ids.append(curve->Id);
        baseline.automation.append(automationOf(curve));
        baseline.properties.append(propertiesOf(curve));
        QList<PointList> points;
        points.reserve(curve->SplinePoints.count());
        for (const PointList *slicePoints : curve->SplinePoints) points.append(*slicePoints);
        baseline.points.append(points);
    }
}

bool CurvesDifferFromUndoBaseline()
{
    if (!requireProject()->undoHistory().curveBaseline().valid) return true;
    return compareCurvesWithBaseline(nullptr);
}

bool ApplyUndoCurveChanges(const UndoEvent &event, bool after)
{
    QHash<int, Curve *> curveWithId;
    for (Curve *curve : requireProject()->curves()) curveWithId.insert(curve->Id, curve);
    const ProjectSlices slices = requireProject()->slices();
    bool applied = false;
    bool propertiesChanged = false;
    for (const UndoCurveChange &change : event.CurveChanges)
    {
        Curve *curve = curveWithId.value(change.CurveId, nullptr);
        if (!curve) continue; //the curve has been deleted
        if (change.StoredSlice < 0)
        {
            const CurveAutomation &automation = after ? change.AutomationAfter : change.AutomationBefore;
            curve->AutomaticallyInterpolated = automation.automatic;
            curve->AutomaticStartSlice = automation.startSlice;
            curve->AutomaticEndSlice = automation.endSlice;
            const CurveProperties &properties = after ? change.PropertiesAfter : change.PropertiesBefore;
            const CurveProperties current = propertiesOf(curve);
            if (properties != current)
            {
                // A segment-linked curve's shape and segment decide that segment's pixels: its slices change, as the panel's edits mark them
                const bool segmentPixels = (current.segment != 0 || properties.segment != 0)
                                           && (current.closed != properties.closed || current.filled != properties.filled || current.segment != properties.segment);
                curve->Name = properties.name;
                for (int c = 0; c < 3; c++) curve->Colour[c] = properties.colour[c];
                curve->Closed = properties.closed;
                curve->Filled = properties.filled;
                curve->Segment = properties.segment;
                curve->ListOrder = properties.listOrder;
                propertiesChanged = true;
                for (int j = 0; segmentPixels && j < slices.files.count(); j++)
                {
                    const int stored = j * slices.zsparsity;
                    if (stored < curve->SplinePoints.count() && curve->SplinePoints[stored]->Count > 0) requireProject()->setFileDirty(j, true);
                }
            }
        }
        else
        {
            if (change.StoredSlice >= curve->SplinePoints.count()) continue;
            *curve->SplinePoints[change.StoredSlice] = after ? change.After : change.Before;
        }
        applied = true;
    }
    // Saved with the project (as before, the slices of a curve linked to a segment are not marked changed)
    if (applied) requireProject()->setCurvesDirty(true);
    return propertiesChanged;
}

bool UndoOutputObjectRecord::operator==(const UndoOutputObjectRecord &other) const
{
    return Name == other.Name && Resample == other.Resample && Colour[0] == other.Colour[0] && Colour[1] == other.Colour[1]
           && Colour[2] == other.Colour[2] && ComponentMasks == other.ComponentMasks && ComponentSegments == other.ComponentSegments
           && CurveComponents == other.CurveComponents && ListOrder == other.ListOrder && IsGroup == other.IsGroup && Parent == other.Parent
           && Key == other.Key && Show == other.Show && Merge == other.Merge && Expanded == other.Expanded;
}

QList<UndoCurveRecord> CurrentCurveRecords()
{
    QList<UndoCurveRecord> records;
    const QList<Curve *> curves = requireProject()->curves();
    for (int i = 0; i < curves.count(); i++)
    {
        const Curve *curve = curves.at(i);
        UndoCurveRecord record;
        record.Index = i;
        record.Id = curve->Id;
        record.Properties = propertiesOf(curve);
        record.Automation = automationOf(curve);
        record.Points.reserve(curve->SplinePoints.count());
        for (const PointList *points : curve->SplinePoints) record.Points.append(*points);
        records.append(record);
    }
    return records;
}

QList<UndoOutputObjectRecord> CurrentOutputObjectRecords()
{
    QList<UndoOutputObjectRecord> records;
    for (const OutputObject *object : requireProject()->outputObjects())
    {
        UndoOutputObjectRecord record;
        record.Name = object->Name;
        record.Resample = object->Resample;
        for (int c = 0; c < 3; c++) record.Colour[c] = object->Colour[c];
        record.ComponentMasks = object->ComponentMasks;
        record.ComponentSegments = object->ComponentSegments;
        record.CurveComponents = object->CurveComponents;
        record.ListOrder = object->ListOrder;
        record.IsGroup = object->IsGroup;
        record.Parent = object->Parent;
        record.Key = object->Key;
        record.Show = object->Show;
        record.Merge = object->Merge;
        record.Expanded = object->Expanded;
        records.append(record);
    }
    return records;
}

Curve *CurveFromRecord(const UndoCurveRecord &record)
{
    Curve *curve = new Curve(record.Properties.name); //takes a new Id and colour: both replaced below
    curve->Id = record.Id;
    for (int c = 0; c < 3; c++) curve->Colour[c] = record.Properties.colour[c];
    curve->Closed = record.Properties.closed;
    curve->Filled = record.Properties.filled;
    curve->Segment = record.Properties.segment;
    curve->ListOrder = record.Properties.listOrder;
    curve->AutomaticallyInterpolated = record.Automation.automatic;
    curve->AutomaticStartSlice = record.Automation.startSlice;
    curve->AutomaticEndSlice = record.Automation.endSlice;
    for (int slice = 0; slice < curve->SplinePoints.count() && slice < record.Points.count(); slice++) *curve->SplinePoints[slice] = record.Points.at(slice);
    return curve;
}

OutputObject *OutputObjectFromRecord(const UndoOutputObjectRecord &record)
{
    OutputObject *object = new OutputObject(record.Name);
    object->Resample = record.Resample;
    for (int c = 0; c < 3; c++) object->Colour[c] = record.Colour[c];
    object->ComponentMasks = record.ComponentMasks;
    object->ComponentSegments = record.ComponentSegments;
    object->CurveComponents = record.CurveComponents;
    object->ListOrder = record.ListOrder;
    object->IsGroup = record.IsGroup;
    object->Parent = record.Parent;
    object->Key = record.Key;
    object->Show = record.Show;
    object->Merge = record.Merge;
    object->Expanded = record.Expanded;
    object->TempSelected = false;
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
    if (Id != other.Id) return false;
    for (int c = 0; c < 3; c++)
    {
        if (ForeColour[c] != other.ForeColour[c] || BackColour[c] != other.BackColour[c]) return false;
    }
    return Name == other.Name && Show == other.Show && Write == other.Write && Contrast == other.Contrast && Lock == other.Lock
           && ListOrder == other.ListOrder;
}

bool UndoSegmentProperties::operator==(const UndoSegmentProperties &other) const
{
    return Id == other.Id && Name == other.Name && Colour[0] == other.Colour[0] && Colour[1] == other.Colour[1] && Colour[2] == other.Colour[2]
           && Locked == other.Locked && Activated == other.Activated && ListOrder == other.ListOrder;
}

QList<UndoMaskProperties> CurrentMaskProperties()
{
    QList<UndoMaskProperties> list;
    for (const Mask *mask : requireProject()->maskSettings())
    {
        UndoMaskProperties properties;
        properties.Id = mask->Id;
        properties.Name = mask->Name;
        for (int c = 0; c < 3; c++)
        {
            properties.ForeColour[c] = mask->ForeColour[c];
            properties.BackColour[c] = mask->BackColour[c];
        }
        properties.Show = mask->Show;
        properties.Write = mask->Write;
        properties.Contrast = mask->Contrast;
        properties.Lock = mask->Lock;
        properties.ListOrder = mask->ListOrder;
        list.append(properties);
    }
    return list;
}

QList<UndoSegmentProperties> CurrentSegmentProperties()
{
    QList<UndoSegmentProperties> list;
    for (const Segment *segment : requireProject()->segments())
    {
        UndoSegmentProperties properties;
        properties.Id = segment->Id;
        properties.Name = segment->Name;
        for (int c = 0; c < 3; c++) properties.Colour[c] = segment->Colour[c];
        properties.Locked = segment->Locked;
        properties.Activated = segment->Activated;
        properties.ListOrder = segment->ListOrder;
        list.append(properties);
    }
    return list;
}

bool UndoSegmentGeneration::operator==(const UndoSegmentGeneration &other) const
{
    return Id == other.Id && LinPercent[0] == other.LinPercent[0] && LinPercent[1] == other.LinPercent[1] && LinPercent[2] == other.LinPercent[2]
           && LinGlobal == other.LinGlobal && LinInvert == other.LinInvert && RangeBase == other.RangeBase && RangeTop == other.RangeTop;
}

bool UndoGenerationSettings::operator==(const UndoGenerationSettings &other) const
{
    const ProjectGenerationSettings &a = Project;
    const ProjectGenerationSettings &b = other.Project;
    return Segments == other.Segments && a.lceBoost == b.lceBoost && a.lceRadius == b.lceRadius && a.lceAdjust == b.lceAdjust
           && a.rangeHardFill == b.rangeHardFill && a.rangeSelectedOnly == b.rangeSelectedOnly && a.hiddenMasksLocked == b.hiddenMasksLocked
           && a.gradientDensity == b.gradientDensity && a.gradientMinDist == b.gradientMinDist && a.gradientMinDistValue == b.gradientMinDistValue
           && a.gradientMaxDist == b.gradientMaxDist && a.gradientMaxDistValue == b.gradientMaxDistValue && a.radialCentreX == b.radialCentreX
           && a.radialCentreY == b.radialCentreY && a.radialRadius == b.radialRadius && a.radialAdjust == b.radialAdjust;
}

bool KeepLargeUndo(qint64 estimate, const QString &title, const QString &question)
{
    if (estimate <= guiState().threeDUndoAskBytes()) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Keep) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Discard) return false;

    guiState().noteLargeUndoQuestionShown();
    QMessageBox box(QMessageBox::Question, title, question, QMessageBox::NoButton, g_mainWindow);
    QPushButton *keepButton = box.addButton(QStringLiteral("Keep undo"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("No undo"), QMessageBox::RejectRole);
    box.setDefaultButton(keepButton);
    box.setEscapeButton(keepButton); //Escape or closing the box must not throw the undo history away
    box.setCheckBox(new QCheckBox(QStringLiteral("Don't ask again this session")));
    box.exec();
    const bool keep = box.clickedButton() == keepButton;
    if (box.checkBox()->isChecked())
    {
        guiState().setThreeDUndoChoice(keep ? GuiState::ThreeDUndoChoice::Keep : GuiState::ThreeDUndoChoice::Discard);
    }
    return keep;
}

UndoGenerationSettings CurrentGenerationSettings()
{
    UndoGenerationSettings settings;
    for (const Segment *segment : requireProject()->segments())
    {
        UndoSegmentGeneration generation;
        generation.Id = segment->Id;
        for (int c = 0; c < 3; c++) generation.LinPercent[c] = segment->LinPercent[c];
        generation.LinGlobal = segment->LinGlobal;
        generation.LinInvert = segment->LinInvert;
        generation.RangeBase = segment->RangeBase;
        generation.RangeTop = segment->RangeTop;
        settings.Segments.append(generation);
    }
    settings.Project = requireProject()->generationSettings();
    return settings;
}

UndoOutputSettings CurrentOutputSettings()
{
    UndoOutputSettings settings;
    settings.slicePerMM = requireProject()->slicePerMM();
    settings.pixPerMM = requireProject()->pixPerMM();
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    settings.skewDown = display.skewDown;
    settings.skewLeft = display.skewLeft;
    const ProjectOutputSettings output = requireProject()->outputSettings();
    settings.mirroring = output.mirroring;
    settings.firstOutputFile = output.firstOutputFile;
    settings.lastOutputFile = output.lastOutputFile;
    settings.xyDownsample = output.xyDownsample;
    settings.zDownsample = output.zDownsample;
    settings.pixelSensitivity = output.pixelSensitivity;
    return settings;
}

CommandStep::CommandStep(MainWindow *window, const QString &description, bool mergeRuns)
    : m_window(window), m_description(description), m_mergeRuns(mergeRuns)
{
    m_recording = guiState().openCommandSteps() == 0 && (!mergeRuns || guiState().active());
    if (guiState().openCommandSteps() == 0) m_window->commandSliceWork().label = description;
    guiState().setOpenCommandSteps(guiState().openCommandSteps() + 1);
    if (!m_recording) return;
    m_window->MakeUndo(); //edits not yet stored are a step of their own
    m_curvesBefore = CurrentCurveRecords();
    m_outputObjectsBefore = CurrentOutputObjectRecords();
    m_settingsBefore = CurrentOutputSettings();
    m_masksBefore = CurrentMaskProperties();
    m_segmentsBefore = CurrentSegmentProperties();
    m_generationBefore = CurrentGenerationSettings();
}

CommandStep::~CommandStep()
{
    guiState().setOpenCommandSteps(guiState().openCommandSteps() - 1);
    // The outermost step takes the pixel work done inside it (Generate over slices)
    MainWindow::CommandSliceWork sliceWork;
    if (guiState().openCommandSteps() == 0) sliceWork = std::exchange(m_window->commandSliceWork(), MainWindow::CommandSliceWork());
    // The run's answer, kept with the revision the history has once this step is done with
    auto rememberAnswer = qScopeGuard([&sliceWork]()
    {
        if (!sliceWork.answered) return;
        GuiState::LargeUndoRunAnswer answer;
        answer.label = sliceWork.label;
        answer.revision = requireProject()->undoHistory().revision();
        answer.keep = sliceWork.keep;
        answer.valid = true;
        guiState().setLargeUndoRunAnswer(answer);
    });
    if (sliceWork.discardUndo)
    {
        m_window->ClearUndoHistory(QStringLiteral("%1 without undo").arg(m_description)); //nothing recorded: undoing past it would restore only this slice
        return;
    }
    if (!m_recording) return;
    // Generate with nothing to change (the same settings again) stores no step, as other commands do
    const bool slicesChanged = !sliceWork.otherSlices.isEmpty() || (sliceWork.currentSliceChanged && !pixelChangesSinceBaseline().isEmpty());
    // Curves added or deleted (the point comparison sees neither: a new curve is empty, a deleted one is gone)
    const QList<UndoCurveRecord> curvesNow = CurrentCurveRecords();
    QSet<int> idsBefore;
    QSet<int> idsNow;
    for (const UndoCurveRecord &record : m_curvesBefore) idsBefore.insert(record.Id);
    for (const UndoCurveRecord &record : curvesNow) idsNow.insert(record.Id);
    QList<UndoCurveRecord> removed;
    QList<UndoCurveRecord> added;
    for (const UndoCurveRecord &record : m_curvesBefore) if (!idsNow.contains(record.Id)) removed.append(record);
    for (const UndoCurveRecord &record : curvesNow) if (!idsBefore.contains(record.Id)) added.append(record);
    const QList<UndoOutputObjectRecord> objectsNow = CurrentOutputObjectRecords();
    const bool objectsChanged = objectsNow != m_outputObjectsBefore;
    const UndoOutputSettings settingsNow = CurrentOutputSettings();
    const bool settingsChanged = settingsNow != m_settingsBefore;
    const UndoGenerationSettings generationNow = CurrentGenerationSettings();
    const bool generationChanged = generationNow != m_generationBefore;
    const bool curvesChanged = !removed.isEmpty() || !added.isEmpty() || CurvesDifferFromUndoBaseline();
    // Masks and segments by Id: one there before and after whose settings differ
    QList<UndoMaskChange> maskChanges;
    for (const UndoMaskProperties &now : CurrentMaskProperties())
    {
        for (const UndoMaskProperties &before : std::as_const(m_masksBefore))
        {
            if (before.Id == now.Id && before != now) maskChanges.append({now.Id, before, now});
        }
    }
    QList<UndoSegmentChange> segmentChanges;
    for (const UndoSegmentProperties &now : CurrentSegmentProperties())
    {
        for (const UndoSegmentProperties &before : std::as_const(m_segmentsBefore))
        {
            if (before.Id == now.Id && before != now) segmentChanges.append({now.Id, before, now});
        }
    }
    const bool masksOrSegmentsChanged = !maskChanges.isEmpty() || !segmentChanges.isEmpty();
    if (!curvesChanged && !objectsChanged && !settingsChanged && !generationChanged && !masksOrSegmentsChanged && !slicesChanged) return; //the command changed nothing

    // A run of changes to one setting: extend the newest step if it is this setting's and nothing (no other step,
    // Undo or Redo: each changes the history's revision) came after it. With Generate auto on, the current
    // slice's grey changed too: the step's pixel changes take this change in as well
    ProjectUndoHistory &history = requireProject()->undoHistory();
    const bool onlySettings = (settingsChanged || generationChanged) && !curvesChanged && !objectsChanged && !masksOrSegmentsChanged;
    if (m_mergeRuns && onlySettings && history.redoSteps().isEmpty() && !history.undoSteps().isEmpty())
    {
        UndoEvent *newest = history.undoSteps().first().data();
        bool sameRun = newest->Description == m_description && newest->MergeRevision == history.revision()
                             && newest->Slice == requireProject()->currentFile()
                             && newest->StoredOutputSettings == settingsChanged && newest->StoredGenerationSettings == generationChanged
                             && (!settingsChanged || newest->OutputSettingsAfter == m_settingsBefore)
                             && (!generationChanged || newest->GenerationSettingsAfter == m_generationBefore);
        // Generate auto over several slices: each slice's records combine with the step's (first, as it may fail)
        if (sameRun && !ThreeDStroke::mergeRecords(&newest->OtherSlices, sliceWork.otherSlices)) sameRun = false;
        if (sameRun)
        {
            if (settingsChanged) newest->OutputSettingsAfter = settingsNow;
            if (generationChanged) newest->GenerationSettingsAfter = generationNow;
            mergePixelChangesIntoStep(newest);
            CaptureUndoBaseline();
            history.noteNewestStepChanged(newest->dataSize());
            newest->MergeRevision = history.revision();
            return;
        }
    }

    requireProject()->setCurvesUndoDirty(true);
    m_window->MakeUndo(m_description, [&](UndoEvent &event)
    {
        event.MaskChanges = maskChanges;
        event.SegmentChanges = segmentChanges;
        event.OtherSlices = sliceWork.otherSlices;
        if (settingsChanged)
        {
            event.StoredOutputSettings = true;
            event.OutputSettingsBefore = m_settingsBefore;
            event.OutputSettingsAfter = settingsNow;
        }
        if (generationChanged)
        {
            event.StoredGenerationSettings = true;
            event.GenerationSettingsBefore = m_generationBefore;
            event.GenerationSettingsAfter = generationNow;
        }
        event.CurvesRemoved = removed;
        event.CurvesAdded = added;
        if (objectsChanged)
        {
            event.StoredOutputObjects = true;
            event.OutputObjectsBefore = m_outputObjectsBefore;
            event.OutputObjectsAfter = objectsNow;
        }
    });
    if (m_mergeRuns && onlySettings && !history.undoSteps().isEmpty())
    {
        UndoEvent *stored = history.undoSteps().first().data();
        if ((stored->StoredOutputSettings || stored->StoredGenerationSettings) && stored->Description == m_description)
        {
            stored->MergeRevision = history.revision(); //a run starts
        }
    }
}

void ApplyUndoPixelChanges(const UndoEvent &event)
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &masks = requireProject()->masks();
    QByteArray &locks = requireProject()->locks();
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    for (const UndoPixelChange &change : event.PixelChanges)
    {
        if (change.Type == -3) applyXor(reinterpret_cast<uchar *>(masks.data()), masks.size(), change.Change);
        else if (change.Type == -2) applyXor(reinterpret_cast<uchar *>(locks.data()), locks.size(), change.Change);
        else if (change.Type >= 0 && change.Type < greyArrays.count() && greyArrays[change.Type])
            applyXor(greyArrays[change.Type]->bits(), greyArrays[change.Type]->sizeInBytes(), change.Change);
    }
}

//constructor for event object - it records the changes since the newest step OR stores a move event
//If it's not a move event (e.g. from timer) it's passed -1, -1
UndoEvent::UndoEvent(int Dfrom, int Dto)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //qDebug()<<"Creating Undo "<<Dfrom<<","<<Dto<<" pointer"<<this;
    bool OK = false;
    FileNumber = Dfrom;
    FileTo = Dto;
    if (requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty()) OK = true;
    else for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) OK = true;

    // For the undo history panel: what changed since the last step (callers that know better replace it)
    Slice = requireProject()->currentFile();
    Created = QDateTime::currentDateTime();
    QStringList changed;
    if (requireProject()->masksUndoDirty()) changed << QStringLiteral("masks");
    if (requireProject()->locksUndoDirty()) changed << QStringLiteral("locks");
    if (requireProject()->curvesUndoDirty()) changed << QStringLiteral("curves");
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->UndoDirty)
        {
            changed << QStringLiteral("segments");
            break;
        }
    }
    if (FileNumber >= 0) Description = QStringLiteral("Leave slice %1").arg(FileNumber + 1);
    else if (changed.isEmpty()) Description = QStringLiteral("No change");
    else Description = QStringLiteral("Edited ") + changed.join(QStringLiteral(", "));

    // The pixel buffers: only how they changed since the newest step (a slice change keeps none)
    if (OK && FileNumber < 0)
    {
        StoredPixels = true;
        SegmentsStored = segmentCount;
        recordPixelChanges(this);
        CaptureUndoBaseline();
        // The curves on every slice: what changed since the newest step (nothing for a start, which has no baseline yet)
        if (requireProject()->undoHistory().curveBaseline().valid) compareCurvesWithBaseline(&CurveChanges);
        CaptureCurveUndoBaseline();
    }
    for (int i = 0; i < segmentCount; i++)
    {
        segments[i]->UndoDirty = false;
    }

    requireProject()->setMasksUndoDirty(false);
    requireProject()->setLocksUndoDirty(false);
    requireProject()->setCurvesUndoDirty(false);
}

// The undo history counts the memory: dataSize() and ProjectUndoHistory::STEP_OVERHEAD for each step
qint64 UndoEvent::dataSize() const
{
    qint64 size = 0;
    for (const UndoCurveChange &change : CurveChanges)
    {
        size += CURVE_CHANGE_OVERHEAD + pointsSize(change.Before) + pointsSize(change.After)
                + (change.PropertiesBefore.name.size() + change.PropertiesAfter.name.size()) * 2;
    }
    for (const QList<UndoCurveRecord> *records : {&CurvesRemoved, &CurvesAdded})
    {
        for (const UndoCurveRecord &record : *records)
        {
            size += CURVE_CHANGE_OVERHEAD + record.Properties.name.size() * 2;
            for (const PointList &points : record.Points) size += pointsSize(points);
        }
    }
    if (StoredOutputSettings) size += 2 * static_cast<qint64>(sizeof(UndoOutputSettings));
    if (StoredGenerationSettings)
    {
        size += 2 * static_cast<qint64>(sizeof(UndoGenerationSettings))
                + (GenerationSettingsBefore.Segments.count() + GenerationSettingsAfter.Segments.count()) * static_cast<qint64>(sizeof(UndoSegmentGeneration));
    }
    size += MaskChanges.count() * (CURVE_CHANGE_OVERHEAD + 2 * static_cast<qint64>(sizeof(UndoMaskProperties)));
    size += SegmentChanges.count() * (CURVE_CHANGE_OVERHEAD + 2 * static_cast<qint64>(sizeof(UndoSegmentProperties)));
    for (const QList<UndoOutputObjectRecord> *records : {&OutputObjectsBefore, &OutputObjectsAfter})
    {
        for (const UndoOutputObjectRecord &record : *records)
        {
            size += CURVE_CHANGE_OVERHEAD + record.Name.size() * 2
                    + (record.ComponentMasks.size() + record.ComponentSegments.size() + record.CurveComponents.size()) * static_cast<qint64>(sizeof(int));
        }
    }
    for (const UndoPixelChange &change : PixelChanges) size += change.Change.size();
    for (const ThreeDStrokeSlice &slice : OtherSlices) size += ThreeDStroke::storedSize(slice);
    return size;
}

void StoreUndoEvent(UndoEvent *event)
{
    requireProject()->undoHistory().addUndo(ProjectUndoHistory::Step(event), event->dataSize(), event->FileNumber != -1);
}

//Copy undo information back whence it came - assumes currentfile is correct
void UndoEvent::Undo(MainWindow *m)
{
    const QList<Segment *> segments = requireProject()->segments();
    if (FileNumber != -1) //move event
    {
        requireProject()->undoHistory().setStoringSuppressed(true); //flag the move system not to store a new undo event
        (m->SliderPos)->setValue(FileNumber + 1); //will move image - WILL also create a new undo[0]
        //m->Moveimage(FileNumber+1); //do the code first - bit of a bodge
        requireProject()->undoHistory().setStoringSuppressed(false);
    }
    else
    {
        // The pixel buffers were put in this step's state by the caller (ApplyUndoPixelChanges()): mark them changed
        if (StoredPixels)
        {
            requireProject()->setMasksDirty(true);
            requireProject()->setMasksUndoDirty(false);
            requireProject()->setLocksDirty(true);
            requireProject()->setLocksUndoDirty(false);
            for (int i = 0; i < SegmentsStored && i < segments.count(); i++)
            {
                segments[i]->Dirty = true;
                segments[i]->UndoDirty = false;
            }
        }
    }
}

//Similar to undo - but moves work in opposite direction
void UndoEvent::Redo(MainWindow *m)
{
    const QList<Segment *> segments = requireProject()->segments();
    if (FileNumber != -1) //move event
    {
        requireProject()->undoHistory().setStoringSuppressed(true); //flag the move system not to store a new undo event
        (m->SliderPos)->setValue(FileTo + 1); //will move image
        //m->Moveimage(FileTo+1); //do the code first - bit of a bodge
        requireProject()->undoHistory().setStoringSuppressed(false);
    }
    else
    {
        // The pixel buffers were put in this step's state by the caller (ApplyUndoPixelChanges()): mark them changed
        if (StoredPixels)
        {
            requireProject()->setMasksDirty(true);
            requireProject()->setMasksUndoDirty(false);
            requireProject()->setLocksDirty(true);
            requireProject()->setLocksUndoDirty(false);
            for (int i = 0; i < SegmentsStored && i < segments.count(); i++)
            {
                segments[i]->Dirty = true;
                segments[i]->UndoDirty = false;
            }
        }
    }
}

