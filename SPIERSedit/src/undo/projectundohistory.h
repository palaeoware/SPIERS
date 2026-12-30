/**
 * @file
 * Header: Undo and redo history of one project
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef PROJECTUNDOHISTORY_H
#define PROJECTUNDOHISTORY_H

#include "project/pointlist.h"

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QSharedPointer>

class UndoEvent;

/// Whether a curve is automatically interpolated, and over which stored slices (Curve's Automatic... fields)
struct CurveAutomation
{
    bool automatic = false; /// Curve::automaticallyInterpolated
    int startSlice = -1;    /// Curve::automaticStartSlice
    int endSlice = -1;      /// Curve::automaticEndSlice

    bool operator==(const CurveAutomation &other) const
    {
        return automatic == other.automatic && startSlice == other.startSlice && endSlice == other.endSlice;
    }
    bool operator!=(const CurveAutomation &other) const
    {
        return !(*this == other);
    }
};

/// A curve's settings shown in the Curves panel (Curve's fields of the same names)
struct CurveProperties
{
    QString name;               /// Curve::name
    int colour[3] = {0, 0, 0};  /// Curve::colour
    bool closed = false;        /// Curve::closed
    bool filled = false;        /// Curve::filled
    int segment = 0;            /// Curve::segment
    int listOrder = 0;          /// Curve::listOrder

    bool operator==(const CurveProperties &other) const
    {
        return name == other.name && colour[0] == other.colour[0] && colour[1] == other.colour[1] && colour[2] == other.colour[2]
               && closed == other.closed && filled == other.filled && segment == other.segment && listOrder == other.listOrder;
    }
    bool operator!=(const CurveProperties &other) const
    {
        return !(*this == other);
    }
};

/**
 *
 * The undo and redo steps of one project, newest first, and the approximate
 * memory they use. Used on the GUI thread only, without a lock.
 *
 * Steps are held by QSharedPointer: the pointer is made in the undo code,
 * where UndoEvent is a complete type, and keeps the deleter from there. This
 * class and Project need only the forward declaration, and a project deletes
 * its own steps when it is destroyed.
 *
 * The memory total is counted here, not by the steps: a step counts its
 * stored data plus STEP_OVERHEAD when it is added, and gives back exactly
 * that when it is deleted, so the total is always that of the steps held.
 * (The old global TotalUndoSize drifted: each Undo added 100 bytes that
 * nothing took back, and each deletion took off 100 bytes never added.)
 *
 **/
class ProjectUndoHistory
{
public:
    using Step = QSharedPointer<UndoEvent>;

    ProjectUndoHistory();

    /// Undo steps, newest first
    const QList<Step> &undoSteps() const;
    /// Redo steps, newest first
    const QList<Step> &redoSteps() const;

    /// Add a new undo step holding dataSize bytes of stored data; @p sliceChange marks a slice change (UndoEvent::FileNumber set)
    void addUndo(const Step &step, qint64 dataSize, bool sliceChange = false);
    /// The newest undo step was changed in place (a run of setting changes extends it): views of the lists refresh
    void noteNewestStepChanged();
    /// As noteNewestStepChanged(), when the step now holds @p dataSize bytes of data (a run that merged pixel changes)
    void noteNewestStepChanged(qint64 dataSize);
    /// Move the newest undo step to the front of the redo list
    void moveNewestUndoToRedo();
    /// Move the newest redo step to the front of the undo list
    void moveNewestRedoToUndo();
    /// Delete the oldest undo step (the list must not be empty)
    void deleteOldestUndo();
    /// Delete the oldest undo steps until the memory in use is within limitBytes, but never the two newest
    /// (the step Undo takes back and the one it restores): a 3D stroke's step may be over the limit alone.
    /// Never leaves a slice change as the oldest step: Undo takes it with the start step after it as one press,
    /// so with nothing older it would empty the list; it goes too, and the start step after it is the oldest.
    void trimToMemoryLimit(qint64 limitBytes);
    /// Delete every redo step
    void clearRedo();
    /// Delete every undo and redo step
    void clear();

    /// Approximate memory used by the undo and redo steps, in bytes: each step's data plus STEP_OVERHEAD
    qint64 totalSize() const;
    /// Changes whenever the lists change (the undo history panel redraws when it does)
    quint64 revision() const;

    /**
     *
     * The current slice's pixel buffers as the newest undo step left them.
     * A step keeps only how the buffers differ from this (see UndoEvent);
     * Undo and Redo apply those differences to the editor's buffers. The
     * copies are implicitly shared with the editor's buffers until the next
     * edit writes a buffer, which then gets a copy of its own: while painting,
     * the baseline costs about one slice of memory (not counted in
     * totalSize()). clear() empties it: the next step is a start, with
     * nothing to keep.
     *
     **/
    struct PixelBaseline
    {
        bool valid = false;     /// False until a step records it (after clear(), or in a new project)
        int slice = -1;         /// The slice the buffers belong to
        QByteArray masks;       /// Project::masks() then
        QByteArray locks;       /// Project::locks() then
        QList<QImage> greys;    /// Each segment's grey image then
    };
    PixelBaseline &pixelBaseline();

    /**
     *
     * Every curve as the newest undo step left it: whether and where it is
     * automatically interpolated, and its points on every stored slice (one
     * PointList per SplinePoints entry, so every source slice with z
     * sampling). A step keeps only the points that differ from this
     * (UndoEvent::CurveChanges), on any slice. The copies share their data
     * with the curves until a curve is edited. Curves are matched by their
     * Curve::id, so deleting or adding curves does not shift them. clear()
     * empties it: the next step is a start.
     *
     **/
    struct CurveBaseline
    {
        bool valid = false;                 /// False until a step records it
        QList<int> ids;                     /// Each curve's Curve::id, in the curves' order
        QList<CurveAutomation> automation;  /// One for each curve
        QList<CurveProperties> properties;  /// One for each curve
        QList<QList<PointList>> points;     /// One list for each curve: its points on each stored slice
    };
    CurveBaseline &curveBaseline();

    /// Whether a slice move made by Undo or Redo is kept out of the history
    bool storingSuppressed() const;
    /// Keep slice moves out of the history while Undo or Redo moves the slice
    void setStoringSuppressed(bool suppressed);

    /// Bytes counted for each step on top of its stored data (a guess for the step's own lists and images)
    static constexpr int STEP_OVERHEAD = 100;

private:
    void deleteStep(qint64 dataSize);

    QList<Step> m_undoSteps;                     /// Newest first
    QList<qint64> m_undoSizes;                      /// Stored data of each undo step, in the same order
    QList<Step> m_redoSteps;                     /// Newest first
    QList<bool> m_undoSliceChanges;                 /// Whether each undo step is a slice change, in the same order
    QList<bool> m_redoSliceChanges;                 /// Whether each redo step is a slice change, in the same order
    QList<qint64> m_redoSizes;                      /// Stored data of each redo step, in the same order
    PixelBaseline m_pixelBaseline;               /// The pixel buffers as the newest step left them
    CurveBaseline m_curveBaseline;               /// The curves as the newest step left them
    quint64 m_revision = 0;                      /// Incremented by every change to the lists
    qint64 m_totalSize;                          /// Approximate memory in use (was TotalUndoSize)
    bool m_storingSuppressed;                    /// Was HorribleBodgeFlagDontStoreUndo
};

#endif // PROJECTUNDOHISTORY_H
