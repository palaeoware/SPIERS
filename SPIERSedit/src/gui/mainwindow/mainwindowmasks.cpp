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
    if (m_mlInterface == nullptr)
    {
        Message(QStringLiteral("Mask flood fill is unavailable"));
        return false;
    }

    MakeUndo(QString());

    QString errorMessage;
    const bool changed = m_mlInterface->FloodFillMask(
                             x,
                             y,
                             maskId,
                             requireProject()->brushSettings().size,
                             maskFloodFillSegmentationInfluenceSpinBox->value(),
                             maskFloodFillGrabCutIterationsSpinBox->value(),
                             maskFloodFillFillHolesCheckBox->isChecked(),
                             &errorMessage);
    if (!changed && !errorMessage.isEmpty())
    {
        Message(errorMessage);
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
    CommandStep undoStep(this, QStringLiteral("Lock masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Lock = true;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionUnlock_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Unlock masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Lock = false;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionShow_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Show masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Show = true;
        masksPanel->refreshMask(i);
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionUnShow_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Hide masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Show = false;
        masksPanel->refreshMask(i);
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionWrite_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Allow writing to masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    for (int i : masksPanel->selectedMasks())
    {
        maskSettings[i]->Write = true;
        masksPanel->refreshMask(i);
    }
}

void MainWindow::on_actionUnWrite_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Stop writing to masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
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
    if (event.MaskChanges.isEmpty() && event.SegmentChanges.isEmpty()) return;
    const QList<Mask *> masks = requireProject()->maskSettings();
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
    const QList<Segment *> segments = requireProject()->segments();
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
        RefreshMasksBoxes();
    }
    if (!event.SegmentChanges.isEmpty())
    {
        segmentsPanel->refresh();
        RefreshSegmentsBoxes();
        curvesPanel->refresh(); //curve rows name their segment
    }
    if (activationChanged)
    {
        ResetFilesDirty();
        guiState().rangeScene()->Refresh();
    }
    outputObjectsPanel->refresh(); //output object names come from masks and segments
    ShowImage(graphicsView);
    if (previewChanged) previewWidget3D->rebuildAll();
}

void MainWindow::RefreshMasksBoxes()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    MaskBoxLeft->clear();
    MaskBoxRight->clear();
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            if (maskSettings[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        MaskBoxLeft->addItem(maskSettings[i]->Name, QVariant(i));
        MaskBoxRight->addItem(maskSettings[i]->Name, QVariant(i));
    }


    int found = MaskBoxLeft->findData(requireProject()->selectedMask());
    if (found == -1) MaskBoxLeft->setCurrentIndex(0);
    else MaskBoxLeft->setCurrentIndex(found);

    found = MaskBoxLeft->findData(requireProject()->selectedRightMask());
    if (found == -1) MaskBoxRight->setCurrentIndex(0);
    else MaskBoxRight->setCurrentIndex(found);
    m_refillingBoxes = false;
}

/*Now mask copying stuff*/

void MainWindow::on_actionMaskCopy_selected_from_Previous_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    ProgressDialog cop;
    if (requireProject()->currentFile() == 0) Message("This is the first slice image in the dataset");
    else
    {
        if (copyMasksToSlices(cop, requireProject()->currentFile() - 1, selectedSlices(), masksPanel->selectedMasks())) ShowImage(graphicsView);
        ResetUndo();
        //do advance/back
        if (requireProject()->editingOptions().masksMoveForward)
        {
            if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
            else SliderPos->setValue(requireProject()->currentFile() + 2);
        }
        else if (requireProject()->editingOptions().masksMoveBack)
        {
            if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
            else SliderPos->setValue(requireProject()->currentFile());
        }
    }
}

void MainWindow::on_actionMaskCopy_all_from_previous_triggered() //from current actually
{
    const ProjectSlices slices = requireProject()->slices();
    ProgressDialog cop;
    if (copyMasksToSlices(cop, requireProject()->currentFile(), selectedSlices(), masksPanel->selectedMasks())) ShowImage(graphicsView);
    ResetUndo();
    //do advance/back
    if (requireProject()->editingOptions().masksMoveForward)
    {
        if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
        else SliderPos->setValue(requireProject()->currentFile() + 2);
    }
    else if (requireProject()->editingOptions().masksMoveBack)
    {
        if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
        else SliderPos->setValue(requireProject()->currentFile());
    }
}

void MainWindow::on_actionMaskCopy_selected_from_next_triggered() //from next actually
{
    const ProjectSlices slices = requireProject()->slices();
    ProgressDialog cop;
    if (requireProject()->currentFile() == slices.fileCount - 1) Message("This is the last slice image in the dataset");
    else
    {
        if (copyMasksToSlices(cop, requireProject()->currentFile() + 1, selectedSlices(), masksPanel->selectedMasks())) ShowImage(graphicsView);

        //do advance/back
        if (requireProject()->editingOptions().masksMoveForward)
        {
            if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
            else SliderPos->setValue(requireProject()->currentFile() + 2);
        }
        else if (requireProject()->editingOptions().masksMoveBack)
        {
            if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
            else SliderPos->setValue(requireProject()->currentFile());
        }

        ResetUndo();
    }
}

void MainWindow::on_actionMaskCopy_all_from_next_triggered() //actually copy from selected to current
{
    const ProjectSlices slices = requireProject()->slices();
    if (SliceSelectorList->selectedItems().count() == 0 || SliceSelectorList->selectedItems().count() > 1 || (SliceSelectorList->selectedItems().count() == 1
                                                                                                              && SliceSelectorList->item(requireProject()->currentFile())->isSelected()))
        Message("Select ONE other slice to copy from");
    else
        for (int i = 0; i < slices.fileCount; i++)
            if (SliceSelectorList->item(i)->isSelected())
            {
                if (copyMasksToCurrentSlice(i, masksPanel->selectedMasks())) ShowImage(graphicsView);

                //do advance/back
                if (requireProject()->editingOptions().masksMoveForward)
                {
                    if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
                    else SliderPos->setValue(requireProject()->currentFile() + 2);
                }
                else if (requireProject()->editingOptions().masksMoveBack)
                {
                    if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
                    else SliderPos->setValue(requireProject()->currentFile());
                }
                ResetUndo();
            }
}

void MainWindow::on_actionMask_Advance_slice_after_copy_operation_toggled(bool )
{
    if (actionMask_Advance_slice_after_copy_operation->isChecked() )
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
            options.masksMoveForward = true;
        });
        actionMaskGo_back_one_slice_after_copy->setChecked(false);
    }
    else
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
        });
    }
}

void MainWindow::on_actionMaskGo_back_one_slice_after_copy_toggled(bool )
{
    if (actionMaskGo_back_one_slice_after_copy->isChecked() )
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
            options.masksMoveBack = true;
        });
        actionMask_Advance_slice_after_copy_operation->setChecked(false);
    }
    else
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
        });
    }
}

void MainWindow::on_actionCreate_mask_from_curve_triggered()
{
    ProgressDialog cop;
    if (masksFromCurves(cop, selectedSlices(), curvesPanel->selectedCurves())) ShowImage(graphicsView);
}
