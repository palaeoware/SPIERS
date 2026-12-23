/**
 * @file
 * Header: 3D Brush Stroke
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

#ifndef THREEDSTROKE_H
#define THREEDSTROKE_H

#include <QByteArray>
#include <QList>
#include <QPoint>
#include <QRect>
#include <QVector>

/**
 *
 * The part of one slice a 3D stroke changes: the rectangle around the path
 * (grown by the brush size) of each buffer the brush mode writes, before and
 * after the stroke. Cancelling a stroke puts back @c before; the undo step of
 * a stroke holds one for each slice other than the current one.
 *
 **/
struct ThreeDStrokeSlice
{
    int slice = -1;         /// Working slice number
    QRect area;             /// The part stored, in working image pixels
    bool masks = false;     /// The masks are stored
    bool locks = false;     /// The locks are stored
    QList<int> segments;    /// The segments whose grey data is stored
    QByteArray before;      /// The stored part before the stroke (masks, locks, then each segment's grey)
    QByteArray after;       /// The stored part after the stroke, in the same order
};

/**
 *
 * A stroke of the 3D brush. While the button is held, each point of the path
 * is painted on the current slice only, and recorded; on release the whole
 * path is applied to the other slices the brush reaches
 * (ProgressDialog::Apply3DStroke()). The static functions paint one point on
 * the slice held in the editor's buffers, with the brush already sized for
 * that slice; they are shared by the drag and by the work on release.
 *
 **/
class ThreeDStroke
{
public:
    bool active() const;
    int button() const;
    const QList<QPoint> &path() const;

    /**
     *
     * Starts a stroke with the given button (1 left, 2 right) on the current
     * slice: sizes the brush for it and gets what a recalc stroke reads.
     *
     **/
    void begin(int button);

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

    /// The path's bounding rectangle in working image pixels, grown by the brush size and clipped to the slice
    static QRect pathArea(const QList<QPoint> &path);

    /**
     *
     * Records the buffers the current brush mode writes, within @p area, of
     * the slice in the editor's buffers (@p slice): the record's @c before.
     *
     **/
    static ThreeDStrokeSlice capture(int slice, const QRect &area);

    /// The record's buffers, within its area, as they are in the editor's buffers now
    static QByteArray pack(const ThreeDStrokeSlice &record);

    /// Puts @p data (the record's @c before or @c after) back into the editor's buffers and marks them changed
    static void unpack(const ThreeDStrokeSlice &record, const QByteArray &data);

    /// Loads into the editor's buffers what the record holds, for its slice
    static void loadSlice(const ThreeDStrokeSlice &record);

    /**
     *
     * Puts the records' @c before (Undo) or @c after (Redo) into their slices'
     * files. The current slice's buffers are saved first and reloaded after.
     *
     **/
    static void applyToSlices(const QList<ThreeDStrokeSlice> &records, bool after);

    /**
     *
     * What a recalc stroke reads on the slice in the editor's buffers: the
     * locks from the masks, and in LCE generation the grey sample. Other
     * modes need nothing.
     *
     **/
    static void prepareSlice(QVector<uchar> *lceSample, QByteArray *locks);

    /// Paints one point of a path on the slice in the editor's buffers, in the current brush mode
    static void paintPoint(int x, int y, int button, QVector<uchar> *lceSample, QByteArray *locks);

private:
    bool m_active = false;      /// A 3D stroke is in progress (the button is held)
    int m_button = 0;           /// Button of the stroke: 1 left, 2 right
    QList<QPoint> m_path;       /// Points of the path, in working image pixels
    QVector<uchar> m_lceSample; /// Recalc in LCE generation: the current slice's grey sample
    QByteArray m_locks;         /// Recalc: the current slice's locks from its masks
    ThreeDStrokeSlice m_currentSliceBefore; /// The whole current slice when the stroke began
};

#endif // THREEDSTROKE_H
