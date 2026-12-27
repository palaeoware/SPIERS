/**
 * @file
 * Source: Main Window: brush tools and undo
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

#include "gui/mainwindow/mainwindow.h"
#include "app/appsettings.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "gui/views/paintbrush.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "gui/views/slicescene.h"
#include "gui/dialogs/slowworkprogress.h"
#include "undo/threedstroke.h"
#include "undo/undo.h"
#include "gui/panels/undohistorypanel.h"

#include <QApplication>
#include <QMessageBox>
#include <QScopeGuard>
#include <QStringList>

/**
 *
 * Puts a 3D stroke's other slices as they were before it (Undo, @p after
 * false) or after it (Redo). Usually quick, but slices not in the cache are
 * read from disk: a progress dialog shows after a second.
 *
 **/
static void applyStrokeToOtherSlices(const QList<ThreeDStrokeSlice> &records, bool after)
{
    if (records.isEmpty())
    {
        return;
    }
    SlowWorkProgress progress(QStringLiteral("%1 the 3D stroke on %2 other slices...").arg(after ? QStringLiteral("Redoing") : QStringLiteral("Undoing")).arg(records.count()),
                              static_cast<int>(records.count()));
    ThreeDStroke::applyToSlices(records, after, [&progress](int done)
    {
        progress.setProgress(done);
    });
}

void MainWindow::MakeUndo(const QString &description, const std::function<void(UndoEvent &)> &addToStep)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    bool OK = false;
    if (guiState().active())
    {
        //anything dirty?
        if (requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty()) OK = true;
        else for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) OK = true;

        //if so, add a new undo event, and kill all the redo events
        ProjectUndoHistory &history = requireProject()->undoHistory();
        if (OK)
        {
            history.clearRedo();
            UndoEvent *event = new UndoEvent(-1, -1);
            if (!description.isEmpty()) event->Description = description;
            if (addToStep) addToStep(*event);
            StoreUndoEvent(event);
        }

        // Drop the oldest steps while the history is over the memory limit (worked out in 64 bits: the setting can exceed 2047 MB)
        history.trimToMemoryLimit(static_cast<qint64>(appSettings().undoMemoryMB()) * 1024 * 1024);

        if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
    }
    if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
    else actionRedo->setEnabled(false);
}

void MainWindow::MakeThreeDStrokeUndo(const QList<ThreeDStrokeSlice> &otherSlices)
{
    if (!guiState().active()) return;
    ProjectUndoHistory &history = requireProject()->undoHistory();
    // Stored even if the current slice did not change: the other slices did
    requireProject()->setMasksUndoDirty(true);
    history.clearRedo();
    UndoEvent *event = new UndoEvent(-1, -1);
    event->OtherSlices = otherSlices;
    event->Description = QStringLiteral("3D stroke (%1 other slices)").arg(otherSlices.count());
    StoreUndoEvent(event);
    history.trimToMemoryLimit(static_cast<qint64>(appSettings().undoMemoryMB()) * 1024 * 1024);
    actionUndo->setEnabled(history.undoSteps().count() > 1);
    actionRedo->setEnabled(false);
}

MainWindow::CommandSliceWork &MainWindow::commandSliceWork()
{
    return m_commandSliceWork;
}

void MainWindow::ClearUndoHistory(const QString &reason)
{
    if (!guiState().active()) return;
    requireProject()->undoHistory().clear();
    requireProject()->setMasksUndoDirty(true);
    UndoEvent *start = new UndoEvent(-1, -1);
    start->Description = QStringLiteral("Start (history cleared: %1)").arg(reason);
    StoreUndoEvent(start);
    actionUndo->setEnabled(false);
    actionRedo->setEnabled(false);
}

bool MainWindow::RestoreUndoHistoryTo(const UndoEvent *target)
{
    if (!guiState().active() || !target) return false;
    ProjectUndoHistory &history = requireProject()->undoHistory();
    auto indexIn = [target](const QList<ProjectUndoHistory::Step> &steps)
    {
        for (int i = 0; i < steps.count(); i++) if (steps[i].data() == target) return i;
        return -1;
    };
    const bool targetWasRedo = indexIn(history.redoSteps()) >= 0;
    if (!targetWasRedo && indexIn(history.undoSteps()) < 0) return false;

    if (guiState().threeDStrokeActive() && guiState().scene()) guiState().scene()->finishThreeDStroke();
    const quint64 revisionBefore = history.revision();
    UndoTimer(); //edits not stored yet become a step first (Redo would ignore them)
    // Storing them clears the redo steps: the target is gone (and a new step may have its address)
    if (targetWasRedo && history.revision() != revisionBefore) return false;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Each step's Undo or Redo resumes the timers when it is done; between steps they stay paused,
    // since the progress dialog lets them fire while it is painted
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    auto restoreCursor = qScopeGuard([timersWerePaused]()
    {
        guiState().setTimersPaused(timersWerePaused);
        QApplication::restoreOverrideCursor();
    });
    const int undoIndex = indexIn(history.undoSteps());
    if (undoIndex == 0) return true;
    if (undoIndex > 0)
    {
        SlowWorkProgress progress(QStringLiteral("Restoring the undo history..."), undoIndex);
        while (history.undoSteps().count() > 1 && indexIn(history.undoSteps()) > 0)
        {
            const int undoCount = history.undoSteps().count();
            progress.setProgress(undoIndex - indexIn(history.undoSteps()));
            Undo();
            if (history.undoSteps().count() == undoCount) break; //no progress: stop rather than loop
        }
        return indexIn(history.undoSteps()) == 0;
    }
    const int redoIndex = indexIn(history.redoSteps());
    if (redoIndex < 0) return false; //no longer there (storing new edits above clears the redo steps)
    SlowWorkProgress progress(QStringLiteral("Restoring the undo history..."), redoIndex + 1);
    while (indexIn(history.undoSteps()) != 0 && !history.redoSteps().isEmpty())
    {
        const int redoCount = history.redoSteps().count();
        progress.setProgress(redoIndex + 1 - qMax(0, indexIn(history.redoSteps())));
        Redo();
        if (history.redoSteps().count() == redoCount) break;
    }
    return indexIn(history.undoSteps()) == 0;
}

UndoHistoryPanel *MainWindow::undoHistoryPanel() const
{
    return m_undoHistoryPanel;
}

QDockWidget *MainWindow::undoHistoryDock() const
{
    return m_undoHistoryDock;
}

void MainWindow::UndoTimer()
{
    //The Undo timer has fired. It waits while a 3D stroke is drawn, so the stroke is one step
    if (guiState().timersPaused() || guiState().threeDStrokeActive()) return;
    MakeUndo("");
}

void MainWindow::Undo()
{
    // A slice change step moves back (or on) through the slider, as the user would
    const auto goToSliceWithSlider = [this](int slice)
    {
        SliderPos->setValue(slice + 1);
    };
    outputObjectsPanel->endRegroupMode(); //the objects it waits to move may change
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    bool OK = false;
    if (guiState().active())
    {
        //Back to last or one before? Depends if any changes since last...
        if (requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty()) OK = true;
        else for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) OK = true;

        ProjectUndoHistory &history = requireProject()->undoHistory();
        if (OK) //Store changes as an undo event; like any edit, they end the steps that could be redone
        {
            history.clearRedo();
            StoreUndoEvent(new UndoEvent(-1, -1));
        }

        // Undo restores the second newest step. Check only after unsaved changes have been
        // stored above: with one event plus edits there is something to undo. If
        // there is still nothing, do nothing (this used to call Error(), which quits).
        if (history.undoSteps().count() < 2)
        {
            actionUndo->setEnabled(false);
            if (history.redoSteps().count() > 0) actionRedo->setEnabled(true);
            else actionRedo->setEnabled(false);
            return;
        }

        // Keep the steps alive while they restore (restoring can move the slice)
        const ProjectUndoHistory::Step restoring = history.undoSteps()[1];
        // The step being undone; a 3D stroke's step also puts back the other slices it changed
        const ProjectUndoHistory::Step undone = history.undoSteps()[0];
        if (restoring->FileNumber < 0 && ResetToUndoBaseline()) //the step under it is on this slice: take back the undone step's changes
        {
            ApplyUndoPixelChanges(*undone);
        }
        restoring->Undo(goToSliceWithSlider); //its flags, or the slice change
        ApplyUndoCurveListChanges(*undone, false); //curves it added or deleted, and the output objects
        ApplyUndoOutputSettings(*undone, false);
        ApplyUndoMaskSegmentChanges(*undone, false);
        ApplyUndoGenerationSettings(*undone, false);
        if (ApplyUndoCurveChanges(*undone, false)) //curves on any slice, as they were before the undone step
        {
            curvesPanel->refresh(); //a curve's name, colour, shape or place changed
            outputObjectsPanel->refresh();
        }
        applyStrokeToOtherSlices(undone->OtherSlices, false);
        CaptureUndoBaseline();
        CaptureCurveUndoBaseline();

        history.moveNewestUndoToRedo(); //remove first from list - put it on redo list
        if (history.undoSteps()[0]->FileNumber >= 0) history.moveNewestUndoToRedo(); //remove first from list - put it on redo list

        ShowImage(graphicsView);
        if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
        else actionUndo->setEnabled(false);
    }
    if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
    else actionRedo->setEnabled(false);
}

void MainWindow::Redo()
{
    // A slice change step moves back (or on) through the slider, as the user would
    const auto goToSliceWithSlider = [this](int slice)
    {
        SliderPos->setValue(slice + 1);
    };
    outputObjectsPanel->endRegroupMode(); //the objects it waits to move may change
    if (guiState().active())
    {
        ProjectUndoHistory &history = requireProject()->undoHistory();

        // Edits not yet stored are stored first, as Undo does: like any edit, they end the
        // steps that could be redone, so there is then nothing to redo and the edits stay.
        // (Redo used to drop them; across a slice change, the move's undo timer stored them
        // and emptied the redo list while Redo was still taking steps from it.)
        const QList<Segment *> segments = requireProject()->segments();
        const int segmentCount = requireProject()->segmentCount();
        bool unstored = requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty();
        for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) unstored = true;
        if (unstored) MakeUndo("");

        if (history.redoSteps().count() < 1)
        {
            // Nothing to redo: do nothing (this used to call Error(), which quits).
            actionRedo->setEnabled(false);
            if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
            return;
        }

        // Keep each step alive while it restores (restoring can move the slice)
        ProjectUndoHistory::Step restoring = history.redoSteps()[0];
        if (restoring->FileNumber < 0 && ResetToUndoBaseline()) //a step on this slice: apply its changes (dropping edits not stored, as before)
        {
            ApplyUndoPixelChanges(*restoring);
        }
        restoring->Redo(goToSliceWithSlider);
        ApplyUndoCurveListChanges(*restoring, true); //curves it added or deleted, and the output objects
        ApplyUndoOutputSettings(*restoring, true);
        ApplyUndoMaskSegmentChanges(*restoring, true);
        ApplyUndoGenerationSettings(*restoring, true);
        bool curvePropertiesChanged = ApplyUndoCurveChanges(*restoring, true); //curves on any slice, as the step left them
        applyStrokeToOtherSlices(restoring->OtherSlices, true); //a 3D stroke's other slices
        history.moveNewestRedoToUndo(); //remove first from list - put it on undo list
        if (history.undoSteps()[0]->FileNumber >= 0 && history.redoSteps().count() > 0 ) // we just did a move event - redo next too
            //second condition is just a sanity check
        {
            restoring = history.redoSteps()[0];
            if (!restoring->PixelChanges.isEmpty() && ResetToUndoBaseline()) ApplyUndoPixelChanges(*restoring); //the step after a slice change: normally none
            restoring->Redo(goToSliceWithSlider);
            ApplyUndoCurveListChanges(*restoring, true);
            ApplyUndoOutputSettings(*restoring, true);
            ApplyUndoMaskSegmentChanges(*restoring, true);
            ApplyUndoGenerationSettings(*restoring, true);
            if (ApplyUndoCurveChanges(*restoring, true)) curvePropertiesChanged = true;
            history.moveNewestRedoToUndo(); //remove first from list - put it on undo list
        }
        if (curvePropertiesChanged)
        {
            curvesPanel->refresh(); //a curve's name, colour, shape or place changed
            outputObjectsPanel->refresh();
        }
        CaptureUndoBaseline();
        CaptureCurveUndoBaseline();

        ShowImage(graphicsView);
        if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
        else actionUndo->setEnabled(false);
        if (history.redoSteps().count() > 0) actionRedo->setEnabled(true);
        else actionRedo->setEnabled(false);
    }
}

void MainWindow::LeftMaskChanged(int index)
{
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->selectedMask();
        requireProject()->setSelectedMask((MaskBoxLeft->itemData(index)).toInt());

        masksPanel->refreshMask(old);
        masksPanel->refreshMask(requireProject()->selectedMask());
    }
    return;
}

void MainWindow::RightMaskChanged(int index)
{
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->selectedRightMask();
        requireProject()->setSelectedRightMask((MaskBoxRight->itemData(index)).toInt());
        masksPanel->refreshMask(old);
        masksPanel->refreshMask(requireProject()->selectedRightMask());
        return;
    }
}

void MainWindow::LeftSegChanged(int index)
{
    const QList<Segment *> segments = requireProject()->segments();
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->currentSegment();
        requireProject()->setCurrentSegment((SegBoxLeft->itemData(index)).toInt());
        if (old >= 0) segmentsPanel->refreshSegment(old);
        if (requireProject()->currentSegment() >= 0) segmentsPanel->refreshSegment(requireProject()->currentSegment());
        SetUpGenerationToolbox(requireProject()->currentSegment());
        ShowImage(graphicsView); //might update if grey mode
        guiState().rangeScene()->Refresh();
    }
}

void MainWindow::RightSegChanged(int index)
{
    const QList<Segment *> segments = requireProject()->segments();

    if (m_refillingBoxes == false)
    {
        int old = requireProject()->currentRightSegment();
        requireProject()->setCurrentRightSegment((SegBoxRight->itemData(index)).toInt());
        if (old >= 0) segmentsPanel->refreshSegment(old);
        if (requireProject()->currentRightSegment() >= 0) segmentsPanel->refreshSegment(requireProject()->currentRightSegment());
        ShowImage(graphicsView); //might update if grey mode
    }
}

void MainWindow::BrightUpChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = trans;
    });
}

void MainWindow::BrightDownChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = trans;
    });
}

void MainWindow::SoftChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenSoft = trans;
    });
}

void MainWindow::BrushChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = trans;
    });
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    guiState().brush().resize(brushSettings.size, PaintBrush::shapeFor(brushSettings.square, brushSettings.threeD), 0);
    if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
}

void MainWindow::Mode_Changed(QAction *temp2)
{
    Q_UNUSED(temp2);
    if (actionBright->isChecked()) requireProject()->setCurrentMode(EditMode::Brighten);
    if (actionMask->isChecked()) requireProject()->setCurrentMode(EditMode::Mask);
    if (actionCurve->isChecked()) requireProject()->setCurrentMode(EditMode::Curve);
    if (actionLock->isChecked()) requireProject()->setCurrentMode(EditMode::Lock);
    if (actionSegment->isChecked()) requireProject()->setCurrentMode(EditMode::Segment);
    if (actionRecalc->isChecked()) requireProject()->setCurrentMode(EditMode::Recalc);
    //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
    ShowImage(graphicsView);
}

void MainWindow::Preset1()
{
    BrushSize->setValue(1);
}

void MainWindow::Preset2()
{
    BrushSize->setValue(2);
}

void MainWindow::Preset3()
{
    BrushSize->setValue(3);
}

void MainWindow::Preset4()
{
    BrushSize->setValue(4);
}

void MainWindow::Preset5()
{
    BrushSize->setValue(5);
}

void MainWindow::Preset6()
{
    BrushSize->setValue(8);
}

void MainWindow::Preset7()
{
    BrushSize->setValue(15);
}

void MainWindow::Preset8()
{
    BrushSize->setValue(30);
}

void MainWindow::Preset9()
{
    BrushSize->setValue(50);
}

void MainWindow::Preset0()
{
    BrushSize->setValue(200);
}

void MainWindow::SquareToggled()
{
    const bool square = actionSquare->isChecked();
    requireProject()->updateBrushSettings([square](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = square;
    });

    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    guiState().brush().resize(brushSettings.size, PaintBrush::shapeFor(brushSettings.square, brushSettings.threeD), 0);
    if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
}

void MainWindow::on_actionSegment_brush_applies_masks_triggered()
{
    const bool applies = actionSegment_brush_applies_masks->isChecked();
    requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = applies;
    });
}

void MainWindow::on_actionIncrease_Size_triggered()
{
    BrushSize->setValue(BrushSize->value() + 1);
}

void MainWindow::on_actionDecrease_Size_triggered()
{
    BrushSize->setValue(BrushSize->value() - 1);
}

void MainWindow::on_actionSegment_brush_applies_locks_triggered()
{
    const bool applies = actionSegment_brush_applies_locks->isChecked();
    requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesLocks = applies;
    });
}

void MainWindow::ResetUndo()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //clear the undo buffer - done something that invalidates it!

    requireProject()->undoHistory().clear();

    //make a 'start' event
    requireProject()->setMasksUndoDirty(true);
    requireProject()->setLocksUndoDirty(true);
    requireProject()->setCurvesUndoDirty(true);
    for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;
    UndoEvent *start = new UndoEvent(-1, -1);
    start->Description = QStringLiteral("Start");
    StoreUndoEvent(start);

    actionRedo->setEnabled(false);
    actionUndo->setEnabled(false);

    return;
}

/**
 * @brief MainWindow::on_action3D_Brush_toggled
 * Slot called when the 3D brush mode toggle is changed.
 * Updates brush mode and redraws the brush preview.
 * @param mode  True to enable 3D brush mode, false for 2D mode
 */
void MainWindow::on_action3D_Brush_toggled(bool mode)
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = mode;
    });
    SetUpBrushEnabling();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    guiState().brush().resize(brushSettings.size, PaintBrush::shapeFor(brushSettings.square, brushSettings.threeD), 0);
    if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
}

/**
 * @brief MainWindow::SetUpBrushEnabling
 * Configures the enabled/disabled state of brush-related controls based on the current mode.
 * Currently placeholder for future brush mode-specific UI state management.
 */
void MainWindow::SetUpBrushEnabling()
{
    if (requireProject()->brushSettings().threeD)
    {
        //BrushSizeY->setEnabled(true);
        //BrushSizeZ->setEnabled(true);
        //Yaw->setEnabled(true);
        //etPitch->setEnabled(true);
        //Roll->setEnabled(true);
    }
    else
    {
//      BrushSizeY->setEnabled(false);
//      BrushSizeZ->setEnabled(false);
//      Yaw->setEnabled(false);
//      Pitch->setEnabled(false);
//      Roll->setEnabled(false);
    }
}
