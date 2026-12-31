/**
 * @file
 * Header: 3D brush stroke painting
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

#ifndef THREEDSTROKEPAINTER_H
#define THREEDSTROKEPAINTER_H

#include "undo/threedstroke.h"

#include <QByteArray>
#include <QList>
#include <QPoint>
#include <QVector>

class WorkProgress;

/**
 *
 * A stroke of the 3D brush. While the button is held, each point of the path
 * is painted on the current slice only, and recorded; on release the whole
 * path is applied to the other slices the brush reaches (replay()). The
 * static functions paint one point on the slice held in the editor's buffers,
 * with the brush already sized for that slice; they are shared by the drag
 * and by the work on release. The undo records of the other slices are
 * ThreeDStroke's (undo/).
 *
 **/
class ThreeDStrokePainter
{
public:
    bool active() const;
    StrokeButton button() const;
    const QList<QPoint> &path() const;

    /**
     *
     * Starts a stroke with the given button (1 left, 2 right) on the current
     * slice: sizes the brush for it and gets what a recalc stroke reads.
     *
     **/
    void begin(StrokeButton button);

    /**
     *
     * Adds a point of the path and paints it on the current slice. A point
     * equal to the last one is skipped. Returns whether it was added.
     *
     **/
    bool addPoint(int x, int y);

    /// Ends the stroke and clears its path
    void end();

    /// The whole current slice as it was when the stroke began, for cancelling it
    const ThreeDStrokeSlice &currentSliceBefore() const;

    /**
     *
     * The most memory the undo records of a stroke along @p path can need
     * before compression: for each other slice the brush reaches, the
     * rectangle around the path in each buffer the mode writes, twice (the
     * changes and the old values). What is stored is usually far less.
     *
     **/
    static qint64 estimateUndoBytes(const QList<QPoint> &path);

    /// The number of slices other than the current one that the 3D brush reaches
    static int otherSlicesReached();



    /**
     *
     * Applies a 3D brush stroke along @p path to every slice the brush reaches:
     * forwards from the current slice, then backwards, each slice with the
     * brush's cross-section at its distance, showing @p progress. With
     * @p currentSliceBefore the current slice was painted during the drag (this
     * is how it was before) and is only saved here. Escape or the close button
     * cancels the whole stroke: every slice it changed is put back, the current
     * one included, and this returns false. Otherwise @p changes, if given,
     * receives the part of each other slice the stroke changed, before and
     * after. With @p keepRecords false (the user chose no undo for a large
     * stroke) nothing is recorded: Escape then stops the stroke but cannot
     * remove it.
     *
     **/
    static bool replay(WorkProgress &progress, const QList<QPoint> &path, StrokeButton button, const ThreeDStrokeSlice *currentSliceBefore,
                       QList<ThreeDStrokeSlice> *changes = nullptr, bool keepRecords = true);


private:
    bool m_active = false;      /// A 3D stroke is in progress (the button is held)
    StrokeButton m_button = StrokeButton::None; /// Button of the stroke: left or right
    QList<QPoint> m_path;       /// Points of the path, in working image pixels
    QVector<uchar> m_lceSample; /// Recalc in LCE generation: the current slice's grey sample
    QByteArray m_locks;         /// Recalc: the current slice's locks from its masks
    ThreeDStrokeSlice m_currentSliceBefore; /// The whole current slice when the stroke began

private:
    /**
     *
     * What a recalc stroke reads on the slice in the editor's buffers: the
     * locks from the masks, and in LCE generation the grey sample. Other
     * modes need nothing.
     *
     **/
    static void prepareSlice(QVector<uchar> *lceSample, QByteArray *locks);
    /// Paints one point of a path on the slice in the editor's buffers, in the current brush mode
    static void paintPoint(int x, int y, StrokeButton button, QVector<uchar> *lceSample, QByteArray *locks);
};

#endif // THREEDSTROKEPAINTER_H
