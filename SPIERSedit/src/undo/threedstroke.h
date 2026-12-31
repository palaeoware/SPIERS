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

#include <functional>

class Project;

/**
 *
 * The mouse button a stroke paints with in the slice view. Left paints (adds
 * brightness, the left mask or segment, locks), right does the opposite or
 * uses the right mask or segment; middle pans the view.
 *
 **/
enum class StrokeButton
{
    None = 0,   /// No button down
    Left = 1,   /// Left button
    Right = 2,  /// Right button
    Middle = 3  /// Middle button: pans the view
};

/**
 *
 * The part of one slice a 3D stroke changes: the rectangle around the path
 * (grown by the brush size) of each buffer the brush mode writes. Only the
 * pixels the stroke changed are kept, compressed: @c changes holds, for each
 * stored byte, before XOR after (zero where nothing changed), and
 * @c oldValues the byte before the stroke where it changed (zero elsewhere).
 * Both are mostly zeros, so they compress to about the size of what the
 * stroke changed, not of the rectangle. Undo writes back the old values,
 * Redo old XOR change, at the changed bytes only. Cancelling a stroke and
 * the undo step of a stroke both use them; @c before (the stored part
 * uncompressed) is kept only while the record is being made, and for the
 * whole current slice while a drag is drawn.
 *
 **/
struct ThreeDStrokeSlice
{
    int slice = -1;         /// Working slice number
    QRect area;             /// The part stored, in working image pixels
    bool masks = false;     /// The masks are stored
    bool locks = false;     /// The locks are stored
    QList<int> segments;    /// The segments whose grey data is stored
    QByteArray before;      /// The stored part before the stroke, uncompressed (masks, locks, then each segment's grey); see above
    QByteArray changes;     /// qCompress()ed: each stored byte's before XOR after
    QByteArray oldValues;   /// qCompress()ed: each stored byte before the stroke where it changed, zero elsewhere
};

/**
 *
 * A ThreeDStrokeSlice's changes and old values, uncompressed (see ThreeDStroke::decompress()).
 *
 **/
struct ThreeDStrokeChanges
{
    QByteArray changes;   /// Each stored byte's before XOR after
    QByteArray oldValues; /// Each stored byte before the stroke where it changed, zero elsewhere
};

/**
 *
 * The undo records of a 3D brush stroke: what it changed on each slice other
 * than the current one, and how to put that back (Undo) or on again (Redo).
 * The stroke itself is painted by ThreeDStrokePainter (gui/views).
 *
 **/
class ThreeDStroke
{
public:
    /// The path's bounding rectangle in working image pixels, grown by the brush size and clipped to the slice
    static QRect pathArea(Project &project, const QList<QPoint> &path);

    /**
     *
     * A record for @p slice and @p area that names the buffers the current
     * brush mode writes, with no data yet.
     *
     **/
    static ThreeDStrokeSlice describe(Project &project, int slice, const QRect &area);

    /**
     *
     * Records the buffers the current brush mode writes, within @p area, of
     * the slice in the editor's buffers (@p slice): the record's @c before.
     *
     **/
    static ThreeDStrokeSlice capture(Project &project, int slice, const QRect &area);

    /// The record's buffers, within its area, as they are in the editor's buffers now
    static QByteArray pack(Project &project, const ThreeDStrokeSlice &record);

    /// Puts @p data (a whole stored part, as pack() gives it) into the editor's buffers and marks them changed
    static void unpack(Project &project, const ThreeDStrokeSlice &record, const QByteArray &data);

    /**
     *
     * Keeps what the stroke changed in the slice in the editor's buffers:
     * compares them with the record's @c before, fills @c changes and
     * @c oldValues, and drops @c before. Returns false if the stroke changed
     * nothing there (the slice past the brush's reach, which the stroke
     * visits to find its end): such a record need not be kept.
     * With @p uncompressed, the changes are put there, not compressed, and the
     * record's @c changes and @c oldValues are left for the caller to fill
     * from compress() (which can run on another thread).
     *
     **/
    static bool recordChanges(Project &project, ThreeDStrokeSlice *record, ThreeDStrokeChanges *uncompressed = nullptr);

    /// The changes and old values compressed, as a record keeps them. Touches no project data: safe on any thread
    static ThreeDStrokeChanges compress(const ThreeDStrokeChanges &uncompressed);

    /**
     *
     * Writes the record's slice, in the editor's buffers, as it was before
     * the stroke (@p after false) or after it, at the bytes the stroke
     * changed.
     *
     **/
    static void restore(Project &project, const ThreeDStrokeSlice &record, bool after);

    /// As restore(), with the record's changes already decompressed; with @p parts, only the buffers whose entry is true
    static void restore(Project &project, const ThreeDStrokeSlice &record, const ThreeDStrokeChanges &changes, bool after, const QList<bool> *parts);

    /// The record's changes and old values, uncompressed. Touches no project data: safe on any thread
    static ThreeDStrokeChanges decompress(const ThreeDStrokeSlice &record);
    /**
     *
     * Adds @p more (records made after @p into's) to @p into: a record for a
     * slice @p into already holds is combined with it (one record from the
     * state before the first to the state after the second), others are
     * appended. Returns false, changing nothing, if a record cannot be
     * combined (same slice, but another area or other buffers).
     *
     **/
    static bool mergeRecords(QList<ThreeDStrokeSlice> *into, const QList<ThreeDStrokeSlice> &more);


    /// Bytes the record keeps (what the undo history counts)
    static qint64 storedSize(const ThreeDStrokeSlice &record);

    /// Loads into the editor's buffers what the record holds, for its slice (with @p parts, only the buffers whose entry is true)
    static void loadSlice(Project &project, const ThreeDStrokeSlice &record, const QList<bool> *parts = nullptr);

    /**
     *
     * Puts the records' slices as they were before the stroke (Undo) or after
     * it (Redo) into their files. The current slice's buffers are saved first and reloaded after.
     * @p progress is told how many records are done.
     *
     **/
    static void applyToSlices(Project &project, const QList<ThreeDStrokeSlice> &records, bool after, const std::function<void(int)> &progress);


private:
    /// For each buffer the record stores (masks, locks, then each segment), whether the stroke changed any byte of it
    static QList<bool> changedParts(const ThreeDStrokeSlice &record, const ThreeDStrokeChanges &changes);
};

#endif // THREEDSTROKE_H
