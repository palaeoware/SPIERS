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

//max amount of memory (roughly) for buffer


//constructor for data holding object - pass it type and it grabs data
UndoDataObject::UndoDataObject(
    int type,
    int curve_index,
    int storedCurveSlice)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    Type = type;
    FileNumber = requireProject()->currentFile();
    CurveFileNumberIsStoredIndex = false;
    CurveAutomaticallyInterpolated = false;
    CurveAutomaticStartSlice = -1;
    CurveAutomaticEndSlice = -1;
    undosize = 0;
    if (type == -1)
    {
        const int sourceSlice =
            storedCurveSlice >= 0
            ? storedCurveSlice
            : requireProject()->currentFile() * slices.zsparsity;
        CurvePoints.X =
            curves[curve_index]->SplinePoints[sourceSlice]->X;
        CurvePoints.Y =
            curves[curve_index]->SplinePoints[sourceSlice]->Y;
        CurvePoints.Fixed =
            curves[curve_index]->SplinePoints[sourceSlice]
            ->Fixed;
        CurvePoints.Count =
            curves[curve_index]->SplinePoints[sourceSlice]
            ->Count;
        CurveNumber = curve_index;
        FileNumber =
            storedCurveSlice >= 0
            ? storedCurveSlice
            : requireProject()->currentFile();
        CurveFileNumberIsStoredIndex =
            storedCurveSlice >= 0;
        CurveAutomaticallyInterpolated =
            curves[curve_index]->AutomaticallyInterpolated;
        CurveAutomaticStartSlice =
            curves[curve_index]->AutomaticStartSlice;
        CurveAutomaticEndSlice =
            curves[curve_index]->AutomaticEndSlice;
        undosize = static_cast<int>(
                       CurvePoints.Count * sizeof(double) * 2
                       + CurvePoints.Fixed.size());
    }
}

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

//constructor for event object - it finds all dirty arrays and stashes them OR stores a move event
//If it's not a move event (e.g. from timer) it's passed -1, -1
//If we need to stash all curves for all slices, passed -1, -2
UndoEvent::UndoEvent(int Dfrom, int Dto)
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    //qDebug()<<"Creating Undo "<<Dfrom<<","<<Dto<<" pointer"<<this;
    bool OK = false;
    FileNumber = Dfrom;
    FileTo = Dto;
    DataObjects.clear();
    Type = "";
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
    }
    if (OK)
    {
        if (FileTo == -2) //store all curves
        {
            for (int i = 0; i < curveCount; i++)
            {
                for (int storedSlice = 0;
                        storedSlice
                        < curves[i]->SplinePoints.size();
                        storedSlice++)
                {
                    DataObjects.append(
                        new UndoDataObject(
                            -1,
                            i,
                            storedSlice));
                }
            }
        }
        else
            for (int i = 0; i < curveCount; i++)
            {
                UndoDataObject *d = new  UndoDataObject(-1, i);
                d->FileNumber = requireProject()->currentFile();
                DataObjects.append(d);
            }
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
UndoEvent::~UndoEvent()
{
    qDeleteAll(DataObjects.begin(), DataObjects.end());
}

qint64 UndoEvent::dataSize() const
{
    qint64 size = 0;
    for (const UndoDataObject *o : DataObjects) size += o->undosize;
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
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    //qDebug()<<"Doing an undo pointer is "<<this<<" object count is "<<DataObjects.count()<<" type is "<<Type;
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
        foreach (UndoDataObject *o, DataObjects)
        {
            //according to type restore - and mark as dirty for file io purposes
            if (o->Type == -1) //curves
            {
                //qDebug()<<"Undoing a curve, filenumber "<<o->FileNumber;
                if (o->CurveNumber >= 0 && o->CurveNumber < curveCount)
                {
                    const int storedSlice =
                        o->CurveFileNumberIsStoredIndex
                        ? o->FileNumber
                        : o->FileNumber * slices.zsparsity;
                    if (storedSlice < 0
                            || storedSlice
                            >= curves[o->CurveNumber]
                            ->SplinePoints.size())
                    {
                        continue;
                    }
                    PointList *points =
                        curves[o->CurveNumber]
                        ->SplinePoints[storedSlice];
                    points->X = o->CurvePoints.X;
                    points->Y = o->CurvePoints.Y;
                    points->Fixed = o->CurvePoints.Fixed;
                    points->Count = o->CurvePoints.Count;
                    curves[o->CurveNumber]
                        ->AutomaticallyInterpolated =
                            o->CurveAutomaticallyInterpolated;
                    curves[o->CurveNumber]
                        ->AutomaticStartSlice =
                            o->CurveAutomaticStartSlice;
                    curves[o->CurveNumber]
                        ->AutomaticEndSlice =
                            o->CurveAutomaticEndSlice;
                    requireProject()->setCurvesDirty(true);
                    requireProject()->setCurvesUndoDirty(false);
                }
            }
        }
    }
}

//Similar to undo - but moves work in opposite direction
void UndoEvent::Redo(MainWindow *m)
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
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
        foreach (UndoDataObject *o, DataObjects)
        {
            //according to type restore - and mark as dirty for file io purposes
            if (o->Type == -1)
            {
                if (o->CurveNumber >= 0 && o->CurveNumber < curveCount)
                {
                    const int storedSlice =
                        o->CurveFileNumberIsStoredIndex
                        ? o->FileNumber
                        : o->FileNumber * slices.zsparsity;
                    if (storedSlice < 0
                            || storedSlice
                            >= curves[o->CurveNumber]
                            ->SplinePoints.size())
                    {
                        continue;
                    }
                    PointList *points =
                        curves[o->CurveNumber]
                        ->SplinePoints[storedSlice];
                    points->X = o->CurvePoints.X;
                    points->Y = o->CurvePoints.Y;
                    points->Fixed = o->CurvePoints.Fixed;
                    points->Count = o->CurvePoints.Count;
                    curves[o->CurveNumber]
                        ->AutomaticallyInterpolated =
                            o->CurveAutomaticallyInterpolated;
                    curves[o->CurveNumber]
                        ->AutomaticStartSlice =
                            o->CurveAutomaticStartSlice;
                    curves[o->CurveNumber]
                        ->AutomaticEndSlice =
                            o->CurveAutomaticEndSlice;
                    requireProject()->setCurvesDirty(true);
                    requireProject()->setCurvesUndoDirty(false);
                }
            }
        }
    }
}

