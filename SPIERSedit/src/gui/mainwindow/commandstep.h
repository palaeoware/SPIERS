/**
 * @file
 * Header: CommandStep, the undo step of one command, and the large undo question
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

#ifndef COMMANDSTEP_H
#define COMMANDSTEP_H

#include "undo/undo.h"

#include <QList>
#include <QString>

#include <memory>

class MainWindow;
class SliceChangeRecorder;

/**
 *
 * Whether to keep undo for work whose undo data may need @p estimate bytes
 * (a 3D stroke, Generate over many slices). At or below
 * GuiState::threeDUndoAskBytes() (1 GB) it is kept; above it the user is
 * asked @p question (it explains Keep undo and No undo) in a box titled
 * @p title, unless "Don't ask again" was ticked earlier in the session.
 *
 **/
bool keepLargeUndo(qint64 estimate, const QString &title, const QString &question);

/**
 *
 * The recorder generation uses inside a CommandStep (set by MainWindow with
 * setGenerationRecorderFactory()): whole-slice records of the segments
 * @p segments on each slice of @p selectedSlices other than the current one,
 * handed to the open step's commandSliceWork() by finish(). Above the undo
 * memory threshold it asks keepLargeUndo() first (once a step or run).
 *
 **/
std::unique_ptr<SliceChangeRecorder> makeGenerationUndoRecorder(const QList<int> &selectedSlices, const QList<int> &segments);

/**
 *
 * A command (on curves or output objects) as one undo step. Made before the command changes
 * anything, it stores edits not yet stored as their own step and notes the
 * curves and output objects; when it goes out of scope, it stores what the
 * command changed (points on every slice, curves added or deleted, the output
 * objects, the output settings, mask and segment settings) as a step
 * labelled @p description (no step
 * if nothing changed). Undo and Redo then work as for any edit.
 *
 * With @p mergeRuns (a setting changed by a spin box), a change that only
 * changes the output settings and follows a step of the same label, with
 * nothing in between, extends that step instead: a drag is one step. Such a
 * step records nothing while the program is not active (a project being
 * set up fills in the controls).
 *
 * A step made while another is open (one command calling another, or a
 * control changing another) records nothing: the outer step has it all.
 *
 **/
class CommandStep
{
public:
    CommandStep(MainWindow *window, const QString &description, bool mergeRuns = false);
    ~CommandStep();

private:
    Q_DISABLE_COPY(CommandStep)
    MainWindow *m_window;   /// Stores the steps
    QString m_description;  /// The command's step label
    bool m_mergeRuns;       /// A run of changes with this label is one step
    bool m_recording;       /// False inside another step, or for a merging step while the program is not active
    UndoOutputSettings m_settingsBefore;                    /// The output settings before the command
    QList<UndoMaskProperties> m_masksBefore;                /// The masks' settings before the command
    QList<UndoSegmentProperties> m_segmentsBefore;          /// The segments' settings before the command
    UndoGenerationSettings m_generationBefore;              /// The generation settings before the command
    QList<UndoCurveRecord> m_curvesBefore;                  /// The curves before the command
    QList<UndoOutputObjectRecord> m_outputObjectsBefore;    /// The output objects before the command
};

#endif // COMMANDSTEP_H
