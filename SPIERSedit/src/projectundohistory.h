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

#include <QList>
#include <QSharedPointer>

class UndoEvent;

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

    /// Add a new undo step holding dataSize bytes of stored data
    void addUndo(const Step &step, qint64 dataSize);
    /// Move the newest undo step to the front of the redo list
    void moveNewestUndoToRedo();
    /// Move the newest redo step to the front of the undo list
    void moveNewestRedoToUndo();
    /// Delete the oldest undo step (the list must not be empty)
    void deleteOldestUndo();
    /// Delete the oldest undo steps until the memory in use is within limitBytes, but never the two newest
    /// (the step Undo takes back and the one it restores): a 3D stroke's step may be over the limit alone
    void trimToMemoryLimit(qint64 limitBytes);
    /// Delete every redo step
    void clearRedo();
    /// Delete every undo and redo step
    void clear();

    /// Approximate memory used by the undo and redo steps, in bytes: each step's data plus STEP_OVERHEAD
    qint64 totalSize() const;
    /// Changes whenever the lists change (the undo history panel redraws when it does)
    quint64 revision() const;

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
    QList<qint64> m_redoSizes;                      /// Stored data of each redo step, in the same order
    quint64 m_revision = 0;                      /// Incremented by every change to the lists
    qint64 m_totalSize;                          /// Approximate memory in use (was TotalUndoSize)
    bool m_storingSuppressed;                    /// Was HorribleBodgeFlagDontStoreUndo
};

#endif // PROJECTUNDOHISTORY_H
