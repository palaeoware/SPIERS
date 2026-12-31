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
#include "io/slices/slicefiles.h"
#include "project/projectmanager.h"
#include "undo/slicechangerecorder.h"
#include "undo/threedstroke.h"

#include <QCheckBox>
#include <QFuture>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRect>
#include <QScopeGuard>
#include <QtConcurrent/QtConcurrentRun>

namespace {
/**
 *
 * Records what Generate changes on each selected slice other than the
 * current one, for its undo step (the current slice's change is in the step's
 * pixel changes). Only inside a CommandStep, which takes the records when it
 * ends; elsewhere (machine learning, test data) nothing is recorded. Above the
 * undo memory threshold the user is asked first; no undo records nothing and
 * the step clears the history instead. Use: before(slice), generate the
 * slice, after(); finish() once the loop is done.
 *
 **/
class GenerationUndoRecorder : public SliceChangeRecorder
{
public:
    GenerationUndoRecorder(const QList<int> &selectedSlices, const QList<int> &segments)
    {
        if (guiState().openCommandSteps() == 0 || segments.isEmpty()) return;
        const ProjectGeometry geometry = m_project->geometry();
        qint64 otherSlices = 0;
        for (int slice : selectedSlices) if (slice != m_project->currentFile()) otherSlices++;
        if (otherSlices == 0) return;
        // Each slice stores its changes and its old values for the segments it writes: at most twice the grey data
        const qint64 estimate = otherSlices * segments.count() * static_cast<qint64>(geometry.fwidth4) * geometry.fheight * 2;
        // Asked once for a step, and once for a run of changes (a held arrow, a drag) that the step continues
        MainWindow::CommandSliceWork &work = g_mainWindow->commandSliceWork();
        const GuiState::LargeUndoRunAnswer run = guiState().largeUndoRunAnswer();
        bool keep = true;
        if (work.answered) keep = work.keep;
        else if (run.valid && run.label == work.label && run.revision == m_project->undoHistory().revision()) keep = run.keep;
        else keep = keepLargeUndo(estimate, QStringLiteral("Generate Undo"),
                                      QStringLiteral("Making this generation undoable may need up to %1 of memory (it changes %2 other slices).\n\n"
                                                     "Keep undo: the generation can be undone. Older undo steps are dropped while the undo memory limit is exceeded.\n\n"
                                                     "No undo: nothing is stored. The generation cannot be undone, and the undo history is cleared.")
                                      .arg(QLocale().formattedDataSize(estimate)).arg(otherSlices));
        work.answered = true;
        work.keep = keep;
        if (!keep)
        {
            work.discardUndo = true;
            return;
        }
        m_recording = true;
        m_area = QRect(0, 0, geometry.fwidth, geometry.fheight);
        m_segments = segments;
    }

    /// Before @p slice is generated: loads it (generation loads it again, unchanged) and keeps what it writes
    void before(int slice) override
    {
        m_current = ThreeDStrokeSlice();
        if (!m_recording || slice == m_project->currentFile()) return;
        loadSliceData(*m_project, slice);
        m_current.slice = slice;
        m_current.area = m_area;
        m_current.segments = m_segments;
        m_current.before = ThreeDStroke::pack(*m_project, m_current);
    }

    /// After the slice given to before() was generated (it is still in the editor's buffers): keeps what changed
    void after() override
    {
        if (m_current.slice < 0) return;
        ThreeDStrokeChanges uncompressed;
        if (ThreeDStroke::recordChanges(*m_project, &m_current, &uncompressed))
        {
            m_records.append(m_current);
            m_compressing.append(QtConcurrent::run(&ThreeDStroke::compress, uncompressed));
        }
        m_current = ThreeDStrokeSlice();
    }

    /// Hands the finished records to the open CommandStep, and notes that the current slice may have changed
    void finish() override
    {
        if (guiState().openCommandSteps() == 0) return;
        for (int i = 0; i < m_records.count(); i++) //complete once compressed
        {
            const ThreeDStrokeChanges compressed = m_compressing[i].result();
            m_records[i].changes = compressed.changes;
            m_records[i].oldValues = compressed.oldValues;
        }
        MainWindow::CommandSliceWork &work = g_mainWindow->commandSliceWork();
        work.currentSliceChanged = true;
        // A step that generates twice (a range drag also sets the range boxes, which generate) keeps one record a slice
        if (!ThreeDStroke::mergeRecords(&work.otherSlices, m_records)) work.otherSlices.append(m_records);
        m_records.clear();
        m_compressing.clear();
    }

private:
    ProjectPtr m_project = requireProject();            /// The project generated (the open one when the generation starts)
    bool m_recording = false;                           /// Recording: inside a CommandStep, and undo kept
    QRect m_area;                                       /// The whole slice
    QList<int> m_segments;                              /// The segments generation writes
    ThreeDStrokeSlice m_current;                        /// The slice being generated (slice -1: none)
    QList<ThreeDStrokeSlice> m_records;                 /// Each other slice that changed
    QList<QFuture<ThreeDStrokeChanges>> m_compressing;  /// Each record's compression, on the pool threads
};
}

std::unique_ptr<SliceChangeRecorder> makeGenerationUndoRecorder(const QList<int> &selectedSlices, const QList<int> &segments)
{
    return std::make_unique<GenerationUndoRecorder>(selectedSlices, segments);
}

bool keepLargeUndo(qint64 estimate, const QString &title, const QString &question)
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
    const ProjectPtr project = requireProject();
    m_recording = guiState().openCommandSteps() == 0 && (!mergeRuns || guiState().active());
    if (guiState().openCommandSteps() == 0) m_window->commandSliceWork().label = description;
    guiState().setOpenCommandSteps(guiState().openCommandSteps() + 1);
    if (!m_recording) return;
    m_window->makeUndo(); //edits not yet stored are a step of their own
    m_curvesBefore = currentCurveRecords(*project);
    m_outputObjectsBefore = currentOutputObjectRecords(*project);
    m_settingsBefore = currentOutputSettings(*project);
    m_masksBefore = currentMaskProperties(*project);
    m_segmentsBefore = currentSegmentProperties(*project);
    m_generationBefore = currentGenerationSettings(*project);
}

CommandStep::~CommandStep()
{
    const ProjectPtr project = requireProject();
    guiState().setOpenCommandSteps(guiState().openCommandSteps() - 1);
    // The outermost step takes the pixel work done inside it (Generate over slices)
    MainWindow::CommandSliceWork sliceWork;
    if (guiState().openCommandSteps() == 0) sliceWork = std::exchange(m_window->commandSliceWork(), MainWindow::CommandSliceWork());
    // The run's answer, kept with the revision the history has once this step is done with
    auto rememberAnswer = qScopeGuard([&sliceWork, &project]()
    {
        if (!sliceWork.answered) return;
        GuiState::LargeUndoRunAnswer answer;
        answer.label = sliceWork.label;
        answer.revision = project->undoHistory().revision();
        answer.keep = sliceWork.keep;
        answer.valid = true;
        guiState().setLargeUndoRunAnswer(answer);
    });
    if (sliceWork.discardUndo)
    {
        m_window->clearUndoHistory(QStringLiteral("%1 without undo").arg(m_description)); //nothing recorded: undoing past it would restore only this slice
        return;
    }
    if (!m_recording) return;
    // Generate with nothing to change (the same settings again) stores no step, as other commands do
    const bool slicesChanged = !sliceWork.otherSlices.isEmpty() || (sliceWork.currentSliceChanged && !pixelChangesSinceBaseline(*project).isEmpty());
    // Curves added or deleted (the point comparison sees neither: a new curve is empty, a deleted one is gone)
    const QList<UndoCurveRecord> curvesNow = currentCurveRecords(*project);
    QSet<int> idsBefore;
    QSet<int> idsNow;
    for (const UndoCurveRecord &record : m_curvesBefore) idsBefore.insert(record.id);
    for (const UndoCurveRecord &record : curvesNow) idsNow.insert(record.id);
    QList<UndoCurveRecord> removed;
    QList<UndoCurveRecord> added;
    for (const UndoCurveRecord &record : m_curvesBefore) if (!idsNow.contains(record.id)) removed.append(record);
    for (const UndoCurveRecord &record : curvesNow) if (!idsBefore.contains(record.id)) added.append(record);
    const QList<UndoOutputObjectRecord> objectsNow = currentOutputObjectRecords(*project);
    const bool objectsChanged = objectsNow != m_outputObjectsBefore;
    const UndoOutputSettings settingsNow = currentOutputSettings(*project);
    const bool settingsChanged = settingsNow != m_settingsBefore;
    const UndoGenerationSettings generationNow = currentGenerationSettings(*project);
    const bool generationChanged = generationNow != m_generationBefore;
    const bool curvesChanged = !removed.isEmpty() || !added.isEmpty() || curvesDifferFromUndoBaseline(*project);
    // Masks and segments by Id: one there before and after whose settings differ
    QList<UndoMaskChange> maskChanges;
    for (const UndoMaskProperties &now : currentMaskProperties(*project))
    {
        for (const UndoMaskProperties &before : std::as_const(m_masksBefore))
        {
            if (before.id == now.id && before != now) maskChanges.append({now.id, before, now});
        }
    }
    QList<UndoSegmentChange> segmentChanges;
    for (const UndoSegmentProperties &now : currentSegmentProperties(*project))
    {
        for (const UndoSegmentProperties &before : std::as_const(m_segmentsBefore))
        {
            if (before.id == now.id && before != now) segmentChanges.append({now.id, before, now});
        }
    }
    const bool masksOrSegmentsChanged = !maskChanges.isEmpty() || !segmentChanges.isEmpty();
    if (!curvesChanged && !objectsChanged && !settingsChanged && !generationChanged && !masksOrSegmentsChanged && !slicesChanged) return; //the command changed nothing

    // A run of changes to one setting: extend the newest step if it is this setting's and nothing (no other step,
    // Undo or Redo: each changes the history's revision) came after it. With Generate auto on, the current
    // slice's grey changed too: the step's pixel changes take this change in as well
    ProjectUndoHistory &history = project->undoHistory();
    const bool onlySettings = (settingsChanged || generationChanged) && !curvesChanged && !objectsChanged && !masksOrSegmentsChanged;
    if (m_mergeRuns && onlySettings && history.redoSteps().isEmpty() && !history.undoSteps().isEmpty())
    {
        UndoEvent *newest = history.undoSteps().first().data();
        bool sameRun = newest->description == m_description && newest->mergeRevision == history.revision()
                       && newest->slice == project->currentFile()
                       && newest->storedOutputSettings == settingsChanged && newest->storedGenerationSettings == generationChanged
                       && (!settingsChanged || newest->outputSettingsAfter == m_settingsBefore)
                       && (!generationChanged || newest->generationSettingsAfter == m_generationBefore);
        // Generate auto over several slices: each slice's records combine with the step's (first, as it may fail)
        if (sameRun && !ThreeDStroke::mergeRecords(&newest->otherSlices, sliceWork.otherSlices)) sameRun = false;
        if (sameRun)
        {
            if (settingsChanged) newest->outputSettingsAfter = settingsNow;
            if (generationChanged) newest->generationSettingsAfter = generationNow;
            mergePixelChangesIntoStep(*project, newest);
            captureUndoBaseline(*project);
            history.noteNewestStepChanged(newest->dataSize());
            newest->mergeRevision = history.revision();
            return;
        }
    }

    project->setCurvesUndoDirty(true);
    m_window->makeUndo(m_description, [&](UndoEvent &event)
    {
        event.maskChanges = maskChanges;
        event.segmentChanges = segmentChanges;
        event.otherSlices = sliceWork.otherSlices;
        if (settingsChanged)
        {
            event.storedOutputSettings = true;
            event.outputSettingsBefore = m_settingsBefore;
            event.outputSettingsAfter = settingsNow;
        }
        if (generationChanged)
        {
            event.storedGenerationSettings = true;
            event.generationSettingsBefore = m_generationBefore;
            event.generationSettingsAfter = generationNow;
        }
        event.curvesRemoved = removed;
        event.curvesAdded = added;
        if (objectsChanged)
        {
            event.storedOutputObjects = true;
            event.outputObjectsBefore = m_outputObjectsBefore;
            event.outputObjectsAfter = objectsNow;
        }
    });
    if (m_mergeRuns && onlySettings && !history.undoSteps().isEmpty())
    {
        UndoEvent *stored = history.undoSteps().first().data();
        if ((stored->storedOutputSettings || stored->storedGenerationSettings) && stored->description == m_description)
        {
            stored->mergeRevision = history.revision(); //a run starts
        }
    }
}
