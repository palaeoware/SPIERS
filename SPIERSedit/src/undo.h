/**
 * @file
 * Header: Undo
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

#ifndef __UNDO_H__
#define __UNDO_H__

#include <QImage>
#include <QByteArray>
#include <QDateTime>
#include <QList>

#include "mainwindow.h"
#include "globals.h"
#include "curves.h"
#include "threedstroke.h"

/**
 * @brief The UndoDataObject class
 */
class UndoDataObject
{
public:
    UndoDataObject(
        int type,
        const int curve_index = -1,
        int storedCurveSlice = -1);
    int Type; //-3=masks, -2=locks, -1=curves, 0+ = segments (seg number)
    QByteArray StoredData;
    QImage StoredImage;
    PointList CurvePoints;
    int CurveNumber;
    int FileNumber;
    bool CurveFileNumberIsStoredIndex;
    bool CurveAutomaticallyInterpolated;
    int CurveAutomaticStartSlice;
    int CurveAutomaticEndSlice;
    int undosize;

};

/**
 * @brief The UndoEvent class
 */
class UndoEvent
{
public:
    UndoEvent(int Dfrom, int Dto);
    ~UndoEvent();
    /// Bytes of data stored by this step (the undo history counts them)
    qint64 dataSize() const;
    void Undo(MainWindow *m);
    void Redo(MainWindow *m);
    QString Type;
    int FileNumber; //if this ISN'T -1 then it's index of file moved to - a move event in fact
    int FileTo; //move To this (for redo)
    QList <class UndoDataObject *> DataObjects;
    QList<ThreeDStrokeSlice> OtherSlices; /// A 3D stroke's step: the part of each other slice it changed, before and after
    QString Description;    /// What made the step, for the undo history panel ("Edited masks", "Go to slice 4", "3D stroke ...")
    int Slice = -1;         /// The current slice (0-based) when the step was made
    QDateTime Created;      /// When the step was made
};

/// Add a new step to the current project's undo history, which takes ownership
void StoreUndoEvent(UndoEvent *event);

#endif // __UNDO_H__
