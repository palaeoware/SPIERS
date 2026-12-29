/**
 * @file
 * Source: Main Window: mask commands (the Masks panel is MasksPanel)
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
#include "gui/mainwindow/commandstep.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "gui/dialogs/contrastdialog.h"
#include "gui/dialogs/deletemaskdialog.h"
#include "processing/display.h"
#include "processing/maskcopy.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "gui/panels/maskspanel.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "undo/undo.h"
#include "ml/mlinterface.h"

#include <QApplication>
#include <QColorDialog>
#include <QInputDialog>
#include <QTextStream>
#include <QTime>

bool MainWindow::ApplyMaskFloodFill(int x, int y, int maskId)
{
    const ProjectPtr project = requireProject();
    if (m_mlInterface == nullptr)
    {
        showMessageBox(QStringLiteral("Mask flood fill is unavailable"));
        return false;
    }

    MakeUndo(QString());

    QString errorMessage;
    const bool changed = m_mlInterface->FloodFillMask(
                             x,
                             y,
                             maskId,
                             project->brushSettings().size,
                             maskFloodFillSegmentationInfluenceSpinBox->value(),
                             maskFloodFillGrabCutIterationsSpinBox->value(),
                             maskFloodFillFillHolesCheckBox->isChecked(),
                             &errorMessage);
    if (!changed && !errorMessage.isEmpty())
    {
        showMessageBox(errorMessage);
    }
    return changed;
}

bool MainWindow::MaskFloodFillForAllClicks() const
{
    return maskFloodFillAllClicksAction != nullptr
           && maskFloodFillAllClicksAction->isChecked();
}

void MainWindow::on_actionLock_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Lock masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Lock = true;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionUnlock_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Unlock masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Lock = false;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionShow_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Show masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Show = true;
        masksPanel->refreshMask(i);
    }
    showImage(graphicsView);
}

void MainWindow::on_actionUnShow_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Hide masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Show = false;
        masksPanel->refreshMask(i);
    }
    showImage(graphicsView);
}

void MainWindow::on_actionWrite_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Allow writing to masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Write = true;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionUnWrite_Selected_Masks_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Stop writing to masks"));
    const QList<Mask *> maskSettings = project->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Write = false;
        masksPanel->refreshMask(i);
    }
}

//These are menu equivs to my buttons in mask/seg toolboxes - passthrough slots
void MainWindow::on_actionNew_mask_triggered()
{
    masksPanel->on_MaskAdd_pressed();
}

void MainWindow::on_actionDelete_selected_mask_s_triggered()
{
    masksPanel->on_MaskDelete_pressed();
}

void MainWindow::ApplyUndoMaskSegmentChanges(const UndoEvent &event, bool after)
{
    const ProjectPtr project = requireProject();
    if (event.MaskChanges.isEmpty() && event.SegmentChanges.isEmpty()) return;
    const QList<Mask *> masks = project->maskSettings();
    for (const UndoMaskChange &change : event.MaskChanges)
    {
        Mask *mask = nullptr;
        for (Mask *candidate : masks) if (candidate->Id == change.Id) mask = candidate;
        if (mask == nullptr) continue; //no longer there
        const UndoMaskProperties &properties = after ? change.After : change.Before;
        mask->Name = properties.Name;
        for (int c = 0; c < 3; c++)
        {
            mask->ForeColour[c] = properties.ForeColour[c];
            mask->BackColour[c] = properties.BackColour[c];
        }
        mask->Show = properties.Show;
        mask->Write = properties.Write;
        mask->Contrast = properties.Contrast;
        mask->Lock = properties.Lock;
        mask->ListOrder = properties.ListOrder;
    }
    const QList<Segment *> segments = project->segments();
    bool activationChanged = false;
    bool previewChanged = false;
    for (const UndoSegmentChange &change : event.SegmentChanges)
    {
        Segment *segment = nullptr;
        for (Segment *candidate : segments) if (candidate->Id == change.Id) segment = candidate;
        if (segment == nullptr) continue; //no longer there
        const UndoSegmentProperties &properties = after ? change.After : change.Before;
        if (segment->Activated != properties.Activated) activationChanged = true;
        if (segment->Activated != properties.Activated || segment->Colour[0] != properties.Colour[0] || segment->Colour[1] != properties.Colour[1]
                || segment->Colour[2] != properties.Colour[2])
        {
            previewChanged = true;
        }
        segment->Name = properties.Name;
        for (int c = 0; c < 3; c++) segment->Colour[c] = properties.Colour[c];
        segment->Locked = properties.Locked;
        segment->Activated = properties.Activated;
        segment->ListOrder = properties.ListOrder;
    }
    // What the panels' own commands do
    if (!event.MaskChanges.isEmpty())
    {
        masksPanel->refresh();
        mainToolboxPanel->refreshMaskBoxes();
    }
    if (!event.SegmentChanges.isEmpty())
    {
        segmentsPanel->refresh();
        mainToolboxPanel->refreshSegmentBoxes();
        curvesPanel->refresh(); //curve rows name their segment
    }
    if (activationChanged)
    {
        project->resetFilesDirty();
        guiState().rangeScene()->Refresh();
    }
    outputObjectsPanel->refresh(); //output object names come from masks and segments
    showImage(graphicsView);
    if (previewChanged) previewWidget3D->rebuildAll();
}

/*Now mask copying stuff*/

void MainWindow::on_actionMaskCopy_selected_from_Previous_triggered()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    ProgressDialog cop;
    if (project->currentFile() == 0) showMessageBox("This is the first slice image in the dataset");
    else
    {
        if (copyMasksToSlices(*project, cop, project->currentFile() - 1, selectedSlices(), masksPanel->selectedMasks())) showImage(graphicsView);
        ResetUndo();
        //do advance/back
        if (project->editingOptions().masksMoveForward)
        {
            if (project->currentFile() == slices.fileCount - 1) showMessageBox ("This is the last file - can't move forward!");
            else SliderPos->setValue(project->currentFile() + 2);
        }
        else if (project->editingOptions().masksMoveBack)
        {
            if (project->currentFile() == 0) showMessageBox ("This is the first file - can't move back!");
            else SliderPos->setValue(project->currentFile());
        }
    }
}

void MainWindow::on_actionMaskCopy_all_from_previous_triggered() //from current actually
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    ProgressDialog cop;
    if (copyMasksToSlices(*project, cop, project->currentFile(), selectedSlices(), masksPanel->selectedMasks())) showImage(graphicsView);
    ResetUndo();
    //do advance/back
    if (project->editingOptions().masksMoveForward)
    {
        if (project->currentFile() == slices.fileCount - 1) showMessageBox ("This is the last file - can't move forward!");
        else SliderPos->setValue(project->currentFile() + 2);
    }
    else if (project->editingOptions().masksMoveBack)
    {
        if (project->currentFile() == 0) showMessageBox ("This is the first file - can't move back!");
        else SliderPos->setValue(project->currentFile());
    }
}

void MainWindow::on_actionMaskCopy_selected_from_next_triggered() //from next actually
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    ProgressDialog cop;
    if (project->currentFile() == slices.fileCount - 1) showMessageBox("This is the last slice image in the dataset");
    else
    {
        if (copyMasksToSlices(*project, cop, project->currentFile() + 1, selectedSlices(), masksPanel->selectedMasks())) showImage(graphicsView);

        //do advance/back
        if (project->editingOptions().masksMoveForward)
        {
            if (project->currentFile() == slices.fileCount - 1) showMessageBox ("This is the last file - can't move forward!");
            else SliderPos->setValue(project->currentFile() + 2);
        }
        else if (project->editingOptions().masksMoveBack)
        {
            if (project->currentFile() == 0) showMessageBox ("This is the first file - can't move back!");
            else SliderPos->setValue(project->currentFile());
        }

        ResetUndo();
    }
}

void MainWindow::on_actionMaskCopy_all_from_next_triggered() //actually copy from selected to current
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    if (SliceSelectorList->selectedItems().count() == 0 || SliceSelectorList->selectedItems().count() > 1 || (SliceSelectorList->selectedItems().count() == 1
                                                                                                              && SliceSelectorList->item(project->currentFile())->isSelected()))
        showMessageBox("Select ONE other slice to copy from");
    else
        for (int i = 0; i < slices.fileCount; i++)
            if (SliceSelectorList->item(i)->isSelected())
            {
                if (copyMasksToCurrentSlice(*project, i, masksPanel->selectedMasks())) showImage(graphicsView);

                //do advance/back
                if (project->editingOptions().masksMoveForward)
                {
                    if (project->currentFile() == slices.fileCount - 1) showMessageBox ("This is the last file - can't move forward!");
                    else SliderPos->setValue(project->currentFile() + 2);
                }
                else if (project->editingOptions().masksMoveBack)
                {
                    if (project->currentFile() == 0) showMessageBox ("This is the first file - can't move back!");
                    else SliderPos->setValue(project->currentFile());
                }
                ResetUndo();
            }
}

void MainWindow::on_actionMask_Advance_slice_after_copy_operation_toggled(bool )
{
    const ProjectPtr project = requireProject();
    if (actionMask_Advance_slice_after_copy_operation->isChecked() )
    {
        project->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
            options.masksMoveForward = true;
        });
        actionMaskGo_back_one_slice_after_copy->setChecked(false);
    }
    else
    {
        project->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
        });
    }
}

void MainWindow::on_actionMaskGo_back_one_slice_after_copy_toggled(bool )
{
    const ProjectPtr project = requireProject();
    if (actionMaskGo_back_one_slice_after_copy->isChecked() )
    {
        project->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
            options.masksMoveBack = true;
        });
        actionMask_Advance_slice_after_copy_operation->setChecked(false);
    }
    else
    {
        project->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
        });
    }
}

void MainWindow::on_actionCreate_mask_from_curve_triggered()
{
    const ProjectPtr project = requireProject();
    ProgressDialog cop;
    if (masksFromCurves(*project, cop, selectedSlices(), curvesPanel->selectedCurves())) showImage(graphicsView);
}
