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
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    Type = type;
    FileNumber = requireProject()->currentFile();
    CurveFileNumberIsStoredIndex = false;
    CurveAutomaticallyInterpolated = false;
    CurveAutomaticStartSlice = -1;
    CurveAutomaticEndSlice = -1;
    //todo - get my data from the object in question
    if (type == -3)
    {
        StoredData = maskBuffer;
        undosize = maskBuffer.size();
    }
    if (type == -2)
    {
        StoredData = lockBuffer;
        undosize = lockBuffer.size();
    }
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
    if (type >= 0)
    {
        StoredImage = *greyArrays[type];
        undosize = (int) (greyArrays[type]->sizeInBytes());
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

    //qDebug()<<"Making an undo"<<Dfrom<<","<<Dto<<" pointer is "<<this;
    //for now - stash all at every point
    if (OK) DataObjects.append(new UndoDataObject(-3));
    if (OK) DataObjects.append(new UndoDataObject(-2));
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
        if (OK) DataObjects.append(new UndoDataObject(i));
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
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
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
        foreach (UndoDataObject *o, DataObjects)
        {
            //according to type restore - and mark as dirty for file io purposes
            if (o->Type == -3)
            {
                maskBuffer = o->StoredData;
                requireProject()->setMasksDirty(true);
                requireProject()->setMasksUndoDirty(false);
            }
            if (o->Type == -2)
            {
                lockBuffer = o->StoredData;
                requireProject()->setLocksDirty(true);
                requireProject()->setLocksUndoDirty(false);
            }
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
            if (o->Type >= 0)
            {
                *greyArrays[o->Type] = o->StoredImage;
                segments[o->Type]->Dirty = true;
                segments[o->Type]->UndoDirty = false;
            }
        }
    }
}

//Similar to undo - but moves work in opposite direction
void UndoEvent::Redo(MainWindow *m)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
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
        foreach (UndoDataObject *o, DataObjects)
        {
            //according to type restore - and mark as dirty for file io purposes
            if (o->Type == -3)
            {
                maskBuffer = o->StoredData;
                requireProject()->setMasksDirty(true);
                requireProject()->setMasksUndoDirty(false);
            }
            if (o->Type == -2)
            {
                lockBuffer = o->StoredData;
                requireProject()->setLocksDirty(true);
                requireProject()->setLocksUndoDirty(false);
            }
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
            if (o->Type >= 0)
            {
                *greyArrays[o->Type] = o->StoredImage;
                segments[o->Type]->Dirty = true;
                segments[o->Type]->UndoDirty = false;
            }
        }
    }
}

