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

#include "globals.h"
#include "undo.h"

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
    bool differs = false;
    for (int curve = 0; curve < curves.count(); curve++)
    {
        const Curve *item = curves.at(curve);
        const bool known = curve < baseline.points.count() && curve < baseline.automation.count();
        const CurveAutomation automationBefore = known ? baseline.automation.at(curve) : CurveAutomation();
        const CurveAutomation automationNow = automationOf(item);
        if (automationNow != automationBefore)
        {
            differs = true;
            if (!changes) return true;
            UndoCurveChange change;
            change.Curve = curve;
            change.AutomationBefore = automationBefore;
            change.AutomationAfter = automationNow;
            changes->append(change);
        }
        for (int slice = 0; slice < item->SplinePoints.count(); slice++)
        {
            const PointList &now = *item->SplinePoints.at(slice);
            const PointList &before = known && slice < baseline.points.at(curve).count() ? baseline.points.at(curve).at(slice) : NO_POINTS;
            if (now == before) continue;
            differs = true;
            if (!changes) return true;
            UndoCurveChange change;
            change.Curve = curve;
            change.StoredSlice = slice;
            change.Before = before;
            change.After = now;
            changes->append(change);
        }
    }
    return differs;
}

/// Records how the editor's buffers differ from the baseline in @p event, then makes them the baseline
void recordPixelChanges(UndoEvent *event)
{
    PixelBuffersLocker pixelsLocker;
    const ProjectUndoHistory::PixelBaseline &baseline = requireProject()->undoHistory().pixelBaseline();
    const QByteArray &masks = requireProject()->masks();
    const QByteArray &locks = requireProject()->locks();
    const QList<QImage *> &greyArrays = requireProject()->greyArrays();
    if (baseline.valid && baseline.slice == requireProject()->currentFile())
    {
        auto add = [event](int type, const uchar *before, qsizetype beforeSize, const uchar *after, qsizetype afterSize)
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
            if (!change.Change.isEmpty()) event->PixelChanges.append(change);
        };
        add(-3, reinterpret_cast<const uchar *>(baseline.masks.constData()), baseline.masks.size(),
            reinterpret_cast<const uchar *>(masks.constData()), masks.size());
        add(-2, reinterpret_cast<const uchar *>(baseline.locks.constData()), baseline.locks.size(),
            reinterpret_cast<const uchar *>(locks.constData()), locks.size());
        // A segment added since the baseline has nothing to compare with: Undo leaves it, as the old copies did
        for (int segment = 0; segment < baseline.greys.count() && segment < greyArrays.count(); segment++)
        {
            if (!greyArrays[segment]) continue;
            add(segment, baseline.greys[segment].constBits(), baseline.greys[segment].sizeInBytes(),
                greyArrays[segment]->constBits(), greyArrays[segment]->sizeInBytes());
        }
    }
    else if (baseline.valid)
    {
        qWarning("Undo: the pixel baseline is of slice %d, not %d; this step keeps no changes", baseline.slice, requireProject()->currentFile());
    }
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
    baseline.automation.clear();
    baseline.points.clear();
    for (const Curve *curve : requireProject()->curves())
    {
        baseline.automation.append(automationOf(curve));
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

void ApplyUndoCurveChanges(const UndoEvent &event, bool after)
{
    const QList<Curve *> curves = requireProject()->curves();
    bool applied = false;
    for (const UndoCurveChange &change : event.CurveChanges)
    {
        if (change.Curve < 0 || change.Curve >= curves.count()) continue;
        Curve *curve = curves.at(change.Curve);
        if (change.StoredSlice < 0)
        {
            const CurveAutomation &automation = after ? change.AutomationAfter : change.AutomationBefore;
            curve->AutomaticallyInterpolated = automation.automatic;
            curve->AutomaticStartSlice = automation.startSlice;
            curve->AutomaticEndSlice = automation.endSlice;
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
}

void RenumberUndoCurves(const QList<int> &newIndex)
{
    auto renumber = [&newIndex](UndoEvent *event)
    {
        QList<UndoCurveChange> kept;
        for (UndoCurveChange change : std::as_const(event->CurveChanges))
        {
            if (change.Curve < 0 || change.Curve >= newIndex.count() || newIndex.at(change.Curve) < 0) continue; //a deleted curve
            change.Curve = newIndex.at(change.Curve);
            kept.append(change);
        }
        event->CurveChanges = kept;
    };
    ProjectUndoHistory &history = requireProject()->undoHistory();
    for (const ProjectUndoHistory::Step &step : history.undoSteps()) renumber(step.data());
    for (const ProjectUndoHistory::Step &step : history.redoSteps()) renumber(step.data());

    // The baseline keeps the curves that remain, in their new order
    ProjectUndoHistory::CurveBaseline &baseline = history.curveBaseline();
    QList<CurveAutomation> automation;
    QList<QList<PointList>> points;
    for (int curve = 0; curve < newIndex.count() && curve < baseline.points.count() && curve < baseline.automation.count(); curve++)
    {
        if (newIndex.at(curve) < 0) continue;
        automation.append(baseline.automation.at(curve));
        points.append(baseline.points.at(curve));
    }
    baseline.automation = automation;
    baseline.points = points;
}

CurveCommandStep::CurveCommandStep(MainWindow *window, const QString &description)
    : m_window(window), m_description(description)
{
    m_window->MakeUndo(); //edits not yet stored are a step of their own
}

CurveCommandStep::~CurveCommandStep()
{
    if (!CurvesDifferFromUndoBaseline()) return; //the command changed nothing (or stopped before it did)
    requireProject()->setCurvesUndoDirty(true);
    m_window->MakeUndo(m_description);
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
    for (const UndoCurveChange &change : CurveChanges) size += CURVE_CHANGE_OVERHEAD + pointsSize(change.Before) + pointsSize(change.After);
    for (const UndoPixelChange &change : PixelChanges) size += change.Change.size();
    for (const ThreeDStrokeSlice &slice : OtherSlices) size += ThreeDStroke::storedSize(slice);
    return size;
}

void StoreUndoEvent(UndoEvent *event)
{
    requireProject()->undoHistory().addUndo(ProjectUndoHistory::Step(event), event->dataSize());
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

