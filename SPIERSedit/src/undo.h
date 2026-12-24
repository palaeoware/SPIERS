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
#include "projectundohistory.h"
#include "threedstroke.h"

/**
 *
 * How one pixel buffer of the current slice changed in an undo step: the
 * buffer before XOR after, compressed. Mostly zeros, it compresses to about
 * the size of what was painted; applying it again turns either state into
 * the other.
 *
 **/
struct UndoPixelChange
{
    int Type = 0;           /// -3 masks, -2 locks, 0 and up the segment's grey image
    QByteArray Change;      /// qCompress()ed before XOR after
};

/**
 *
 * How one curve changed in an undo step, against the step before: its points
 * on one stored slice (StoredSlice, an index into Curve::SplinePoints, so the
 * working slice times zsparsity) or, with StoredSlice -1, whether and over
 * which slices it is automatically interpolated. Undo puts back the Before
 * values, Redo the After values. The point lists share their data with the
 * curves and the other steps until one of them is edited.
 *
 **/
struct UndoCurveChange
{
    int Curve = -1;                     /// Index of the curve in Project::curves()
    int StoredSlice = -1;               /// Index into the curve's SplinePoints; -1: the automatic range changed
    PointList Before;                   /// The points before the step
    PointList After;                    /// The points after it
    CurveAutomation AutomationBefore;   /// The automatic range before the step (StoredSlice -1)
    CurveAutomation AutomationAfter;    /// The automatic range after it (StoredSlice -1)
};

/**
 *
 * One step of the undo history: the state of the current slice when it was
 * made. A step does not copy the slice: it keeps how the pixel buffers
 * changed since the step before (PixelChanges, against the history's pixel
 * baseline) and how the curves changed, on any slice (CurveChanges, against
 * the curve baseline). Undo applies the newest step's changes to the
 * editor's buffers and the curves, which gives the state of the step under
 * it; Redo applies the redone step's changes. A start step (and the step
 * after a slice change) changes nothing: its state is the slice as loaded.
 * A slice change itself (FileNumber not -1) only moves the slice.
 *
 **/
class UndoEvent
{
public:
    UndoEvent(int Dfrom, int Dto);
    /// Bytes of data stored by this step (the undo history counts them)
    qint64 dataSize() const;
    void Undo(MainWindow *m);
    void Redo(MainWindow *m);
    int FileNumber; //if this ISN'T -1 then it's index of file moved to - a move event in fact
    int FileTo; //move To this (for redo)
    QList<UndoCurveChange> CurveChanges;    /// How the curves changed since the step before (on any slice)
    QList<UndoPixelChange> PixelChanges;    /// How the pixel buffers changed since the step before
    bool StoredPixels = false;  /// The step recorded the pixel buffers (every step but a slice change): Undo and Redo mark them changed
    int SegmentsStored = 0;     /// The number of segments then
    QList<ThreeDStrokeSlice> OtherSlices; /// A 3D stroke's step: the part of each other slice it changed, before and after
    QString Description;    /// What made the step, for the undo history panel ("Edited masks", "Go to slice 4", "3D stroke ...")
    int Slice = -1;         /// The current slice (0-based) when the step was made
    QDateTime Created;      /// When the step was made
};

/// Add a new step to the current project's undo history, which takes ownership
void StoreUndoEvent(UndoEvent *event);

/// Makes the editor's pixel buffers the undo history's pixel baseline (after a step, Undo, Redo or loading another slice)
void CaptureUndoBaseline();

/**
 *
 * Puts the editor's pixel buffers back to the undo history's pixel baseline
 * if they differ from it: before a step's changes are applied, the buffers
 * must be the state of the newest step. (Changes not stored in a step are
 * dropped, as the old full copies overwrote them.) Returns false, with a
 * warning, if there is no baseline of the current slice: a change applied
 * then would turn the slice into garbage, so the caller must not apply it.
 *
 **/
bool ResetToUndoBaseline();

/// Applies @p event's pixel changes to the editor's buffers (either direction: before XOR change gives after)
void ApplyUndoPixelChanges(const UndoEvent &event);

/// Makes every curve, on every slice, the undo history's curve baseline (after a step, Undo and Redo)
void CaptureCurveUndoBaseline();

/// Whether any curve differs from the undo history's curve baseline (true if there is no baseline)
bool CurvesDifferFromUndoBaseline();

/// Puts the curves @p event changed back to their state before it (@p after false) or after it (@p after true)
void ApplyUndoCurveChanges(const UndoEvent &event, bool after);

/**
 *
 * After curves are deleted: @p newIndex gives each old curve's new index
 * (-1 for a deleted curve). Renumbers the curve changes of every undo and
 * redo step and the curve baseline, and drops those of deleted curves.
 *
 **/
void RenumberUndoCurves(const QList<int> &newIndex);

/**
 *
 * A curve command as one undo step. Made before the command changes
 * anything, it stores edits not yet stored as their own step; when it goes
 * out of scope, it stores what the command changed, on every slice, as a
 * step labelled @p description (no step if no curve changed). Undo and Redo
 * then work as for any edit.
 *
 **/
class CurveCommandStep
{
public:
    CurveCommandStep(MainWindow *window, const QString &description);
    ~CurveCommandStep();

private:
    Q_DISABLE_COPY(CurveCommandStep)
    MainWindow *m_window;   /// Stores the steps
    QString m_description;  /// The command's step label
};

#endif // __UNDO_H__
