/**
 * @file
 * Source: CommandStep, the undo step of one command, and the large undo question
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

#include "gui/mainwindow/commandstep.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/projectmanager.h"
#include "undo/threedstroke.h"

#include <QCheckBox>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>

bool KeepLargeUndo(qint64 estimate, const QString &title, const QString &question)
{
    if (estimate <= guiState().threeDUndoAskBytes()) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Keep) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Discard) return false;

    guiState().noteLargeUndoQuestionShown();
    QMessageBox box(QMessageBox::Question, title, question, QMessageBox::NoButton, g_mainWindow);
    QPushButton *keepButton = box.addButton(QStringLiteral("Keep undo"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("No undo"), QMessageBox::RejectRole);
    box.setDefaultButton(keepButton);
    box.setEscapeButton(keepButton); //Escape or closing the box must not throw the undo history away
    box.setCheckBox(new QCheckBox(QStringLiteral("Don't ask again this session")));
    box.exec();
    const bool keep = box.clickedButton() == keepButton;
    if (box.checkBox()->isChecked())
    {
        guiState().setThreeDUndoChoice(keep ? GuiState::ThreeDUndoChoice::Keep : GuiState::ThreeDUndoChoice::Discard);
    }
    return keep;
}

CommandStep::CommandStep(MainWindow *window, const QString &description, bool mergeRuns)
    : m_window(window), m_description(description), m_mergeRuns(mergeRuns)
{
    m_recording = guiState().openCommandSteps() == 0 && (!mergeRuns || guiState().active());
    if (guiState().openCommandSteps() == 0) m_window->commandSliceWork().label = description;
    guiState().setOpenCommandSteps(guiState().openCommandSteps() + 1);
    if (!m_recording) return;
    m_window->MakeUndo(); //edits not yet stored are a step of their own
    m_curvesBefore = CurrentCurveRecords();
    m_outputObjectsBefore = CurrentOutputObjectRecords();
    m_settingsBefore = CurrentOutputSettings();
    m_masksBefore = CurrentMaskProperties();
    m_segmentsBefore = CurrentSegmentProperties();
    m_generationBefore = CurrentGenerationSettings();
}

CommandStep::~CommandStep()
{
    guiState().setOpenCommandSteps(guiState().openCommandSteps() - 1);
    // The outermost step takes the pixel work done inside it (Generate over slices)
    MainWindow::CommandSliceWork sliceWork;
    if (guiState().openCommandSteps() == 0) sliceWork = std::exchange(m_window->commandSliceWork(), MainWindow::CommandSliceWork());
    // The run's answer, kept with the revision the history has once this step is done with
    auto rememberAnswer = qScopeGuard([&sliceWork]()
    {
        if (!sliceWork.answered) return;
        GuiState::LargeUndoRunAnswer answer;
        answer.label = sliceWork.label;
        answer.revision = requireProject()->undoHistory().revision();
        answer.keep = sliceWork.keep;
        answer.valid = true;
        guiState().setLargeUndoRunAnswer(answer);
    });
    if (sliceWork.discardUndo)
    {
        m_window->ClearUndoHistory(QStringLiteral("%1 without undo").arg(m_description)); //nothing recorded: undoing past it would restore only this slice
        return;
    }
    if (!m_recording) return;
    // Generate with nothing to change (the same settings again) stores no step, as other commands do
    const bool slicesChanged = !sliceWork.otherSlices.isEmpty() || (sliceWork.currentSliceChanged && !pixelChangesSinceBaseline().isEmpty());
    // Curves added or deleted (the point comparison sees neither: a new curve is empty, a deleted one is gone)
    const QList<UndoCurveRecord> curvesNow = CurrentCurveRecords();
    QSet<int> idsBefore;
    QSet<int> idsNow;
    for (const UndoCurveRecord &record : m_curvesBefore) idsBefore.insert(record.Id);
    for (const UndoCurveRecord &record : curvesNow) idsNow.insert(record.Id);
    QList<UndoCurveRecord> removed;
    QList<UndoCurveRecord> added;
    for (const UndoCurveRecord &record : m_curvesBefore) if (!idsNow.contains(record.Id)) removed.append(record);
    for (const UndoCurveRecord &record : curvesNow) if (!idsBefore.contains(record.Id)) added.append(record);
    const QList<UndoOutputObjectRecord> objectsNow = CurrentOutputObjectRecords();
    const bool objectsChanged = objectsNow != m_outputObjectsBefore;
    const UndoOutputSettings settingsNow = CurrentOutputSettings();
    const bool settingsChanged = settingsNow != m_settingsBefore;
    const UndoGenerationSettings generationNow = CurrentGenerationSettings();
    const bool generationChanged = generationNow != m_generationBefore;
    const bool curvesChanged = !removed.isEmpty() || !added.isEmpty() || CurvesDifferFromUndoBaseline();
    // Masks and segments by Id: one there before and after whose settings differ
    QList<UndoMaskChange> maskChanges;
    for (const UndoMaskProperties &now : CurrentMaskProperties())
    {
        for (const UndoMaskProperties &before : std::as_const(m_masksBefore))
        {
            if (before.Id == now.Id && before != now) maskChanges.append({now.Id, before, now});
        }
    }
    QList<UndoSegmentChange> segmentChanges;
    for (const UndoSegmentProperties &now : CurrentSegmentProperties())
    {
        for (const UndoSegmentProperties &before : std::as_const(m_segmentsBefore))
        {
            if (before.Id == now.Id && before != now) segmentChanges.append({now.Id, before, now});
        }
    }
    const bool masksOrSegmentsChanged = !maskChanges.isEmpty() || !segmentChanges.isEmpty();
    if (!curvesChanged && !objectsChanged && !settingsChanged && !generationChanged && !masksOrSegmentsChanged && !slicesChanged) return; //the command changed nothing

    // A run of changes to one setting: extend the newest step if it is this setting's and nothing (no other step,
    // Undo or Redo: each changes the history's revision) came after it. With Generate auto on, the current
    // slice's grey changed too: the step's pixel changes take this change in as well
    ProjectUndoHistory &history = requireProject()->undoHistory();
    const bool onlySettings = (settingsChanged || generationChanged) && !curvesChanged && !objectsChanged && !masksOrSegmentsChanged;
    if (m_mergeRuns && onlySettings && history.redoSteps().isEmpty() && !history.undoSteps().isEmpty())
    {
        UndoEvent *newest = history.undoSteps().first().data();
        bool sameRun = newest->Description == m_description && newest->MergeRevision == history.revision()
                             && newest->Slice == requireProject()->currentFile()
                             && newest->StoredOutputSettings == settingsChanged && newest->StoredGenerationSettings == generationChanged
                             && (!settingsChanged || newest->OutputSettingsAfter == m_settingsBefore)
                             && (!generationChanged || newest->GenerationSettingsAfter == m_generationBefore);
        // Generate auto over several slices: each slice's records combine with the step's (first, as it may fail)
        if (sameRun && !ThreeDStroke::mergeRecords(&newest->OtherSlices, sliceWork.otherSlices)) sameRun = false;
        if (sameRun)
        {
            if (settingsChanged) newest->OutputSettingsAfter = settingsNow;
            if (generationChanged) newest->GenerationSettingsAfter = generationNow;
            mergePixelChangesIntoStep(newest);
            CaptureUndoBaseline();
            history.noteNewestStepChanged(newest->dataSize());
            newest->MergeRevision = history.revision();
            return;
        }
    }

    requireProject()->setCurvesUndoDirty(true);
    m_window->MakeUndo(m_description, [&](UndoEvent &event)
    {
        event.MaskChanges = maskChanges;
        event.SegmentChanges = segmentChanges;
        event.OtherSlices = sliceWork.otherSlices;
        if (settingsChanged)
        {
            event.StoredOutputSettings = true;
            event.OutputSettingsBefore = m_settingsBefore;
            event.OutputSettingsAfter = settingsNow;
        }
        if (generationChanged)
        {
            event.StoredGenerationSettings = true;
            event.GenerationSettingsBefore = m_generationBefore;
            event.GenerationSettingsAfter = generationNow;
        }
        event.CurvesRemoved = removed;
        event.CurvesAdded = added;
        if (objectsChanged)
        {
            event.StoredOutputObjects = true;
            event.OutputObjectsBefore = m_outputObjectsBefore;
            event.OutputObjectsAfter = objectsNow;
        }
    });
    if (m_mergeRuns && onlySettings && !history.undoSteps().isEmpty())
    {
        UndoEvent *stored = history.undoSteps().first().data();
        if ((stored->StoredOutputSettings || stored->StoredGenerationSettings) && stored->Description == m_description)
        {
            stored->MergeRevision = history.revision(); //a run starts
        }
    }
}
