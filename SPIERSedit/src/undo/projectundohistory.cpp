/**
 * @file
 * Source: Undo and redo history of one project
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

#include "undo/projectundohistory.h"

ProjectUndoHistory::ProjectUndoHistory()
    : m_totalSize(0),
      m_storingSuppressed(false)
{
}

const QList<ProjectUndoHistory::Step> &ProjectUndoHistory::undoSteps() const
{
    return m_undoSteps;
}

const QList<ProjectUndoHistory::Step> &ProjectUndoHistory::redoSteps() const
{
    return m_redoSteps;
}

void ProjectUndoHistory::addUndo(const Step &step, qint64 dataSize, bool sliceChange)
{
    m_revision++;
    m_undoSteps.prepend(step);
    m_undoSizes.prepend(dataSize);
    m_undoSliceChanges.prepend(sliceChange);
    m_totalSize += dataSize + STEP_OVERHEAD;
}

void ProjectUndoHistory::noteNewestStepChanged()
{
    m_revision++;
}

void ProjectUndoHistory::noteNewestStepChanged(qint64 dataSize)
{
    m_revision++;
    if (m_undoSizes.isEmpty()) return;
    m_totalSize += dataSize - m_undoSizes.first();
    m_undoSizes.first() = dataSize;
}

void ProjectUndoHistory::moveNewestUndoToRedo()
{
    m_revision++;
    m_redoSteps.prepend(m_undoSteps.takeFirst());
    m_redoSizes.prepend(m_undoSizes.takeFirst());
    m_redoSliceChanges.prepend(m_undoSliceChanges.takeFirst());
}

void ProjectUndoHistory::moveNewestRedoToUndo()
{
    m_revision++;
    m_undoSteps.prepend(m_redoSteps.takeFirst());
    m_undoSizes.prepend(m_redoSizes.takeFirst());
    m_undoSliceChanges.prepend(m_redoSliceChanges.takeFirst());
}

void ProjectUndoHistory::deleteOldestUndo()
{
    m_revision++;
    m_undoSteps.removeLast();
    m_undoSliceChanges.removeLast();
    deleteStep(m_undoSizes.takeLast());
}

void ProjectUndoHistory::trimToMemoryLimit(qint64 limitBytes)
{
    while (m_totalSize > limitBytes && m_undoSteps.count() > 2)
    {
        deleteOldestUndo();
    }
    // A slice change left oldest could only be undone with the state it left, which is gone
    while (m_undoSteps.count() > 1 && m_undoSliceChanges.last())
    {
        deleteOldestUndo();
    }
}

void ProjectUndoHistory::clearRedo()
{
    m_revision++;
    for (qint64 dataSize : std::as_const(m_redoSizes))
    {
        deleteStep(dataSize);
    }
    m_redoSteps.clear();
    m_redoSizes.clear();
    m_redoSliceChanges.clear();
}

void ProjectUndoHistory::clear()
{
    m_revision++;
    m_pixelBaseline = PixelBaseline();
    m_curveBaseline = CurveBaseline();
    for (qint64 dataSize : std::as_const(m_undoSizes))
    {
        deleteStep(dataSize);
    }
    m_undoSteps.clear();
    m_undoSizes.clear();
    m_undoSliceChanges.clear();
    clearRedo();
    m_totalSize = 0;
}

ProjectUndoHistory::PixelBaseline &ProjectUndoHistory::pixelBaseline()
{
    return m_pixelBaseline;
}

ProjectUndoHistory::CurveBaseline &ProjectUndoHistory::curveBaseline()
{
    return m_curveBaseline;
}

quint64 ProjectUndoHistory::revision() const
{
    return m_revision;
}

qint64 ProjectUndoHistory::totalSize() const
{
    return m_totalSize;
}

bool ProjectUndoHistory::storingSuppressed() const
{
    return m_storingSuppressed;
}

void ProjectUndoHistory::setStoringSuppressed(bool suppressed)
{
    m_storingSuppressed = suppressed;
}

/**
 *
 * A deleted step gives back exactly what addUndo() counted for it.
 *
 **/
void ProjectUndoHistory::deleteStep(qint64 dataSize)
{
    m_totalSize -= dataSize + STEP_OVERHEAD;
}
