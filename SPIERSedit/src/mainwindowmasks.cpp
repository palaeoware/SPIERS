/**
 * @file
 * Source: Main Window: masks panel and mask actions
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

#include "mainwindow.h"
#include "../../SPIERScommon/src/colourswatchlabel.h"
#include "../../SPIERScommon/src/customstyletheme.h"
#include "contrastdialog.h"
#include "deletemaskdialog.h"
#include "display.h"
#include "guistate.h"
#include "mask.h"
#include "progressdialog.h"
#include "rangehistogramscene.h"
#include "segment.h"
#include "undo.h"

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

void MainWindow::on_MasksTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    //invert a yes/no
    for (int i = 0; i <= maxUsedMask; i++)
        if (item == maskSettings[i]->widgetitem)   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Change mask"), QStringLiteral("Rename mask"), QStringLiteral("Set mask contrast"),
                                                    QStringLiteral("Recolour mask"), QStringLiteral("Show or hide mask"), QStringLiteral("Lock or unlock mask")
                                                   };
            CommandStep undoStep(this, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change mask"));
            //if (column==4)    MasksSettings[i]->Write=!(MasksSettings[i]->Write);
            if (column == 4)  maskSettings[i]->Show = !(maskSettings[i]->Show);
            if (column == 5)  maskSettings[i]->Lock = !(maskSettings[i]->Lock);
            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, maskSettings[i]->Name);

                if (temp != "") maskSettings[i]->Name = temp;
                RefreshOutputObjects();
            }

            if (column == 3)   //foreground
            {
                QColor newcol;

                newcol = QColorDialog::getColor(QColor(maskSettings[i]->ForeColour[0], maskSettings[i]->ForeColour[1], maskSettings[i]->ForeColour[2]));
                if (newcol.isValid())
                {
                    maskSettings[i]->ForeColour[0] = newcol.red();
                    maskSettings[i]->ForeColour[1] = newcol.green();
                    maskSettings[i]->ForeColour[2] = newcol.blue();

                    int c = maskSettings[i]->Contrast + 1;
                    if (c == 6) c = 20000; //big value, want 0's!
                    maskSettings[i]->BackColour[0] = maskSettings[i]->ForeColour[0] / c;
                    maskSettings[i]->BackColour[1] = maskSettings[i]->ForeColour[1] / c;
                    maskSettings[i]->BackColour[2] = maskSettings[i]->ForeColour[2] / c;
                }
            }


            if (column == 2)   //background - custom dialog
            {
                ContrastDialog cdialog(i);
                cdialog.exec();
            }
            RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            MasksTreeWidget->resizeColumnToContents(1); //resize text column
            ShowImage(graphicsView);
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_MasksTreeWidget_itemChanged(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(item);
    Q_UNUSED(column);
    return;
}

void MainWindow::on_actionLock_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Lock masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Lock = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnlock_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Unlock masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Lock = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionShow_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Show masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Show = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionUnShow_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Hide masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Show = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionWrite_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Allow writing to masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Write = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnWrite_Selected_Masks_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Stop writing to masks"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Write = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_MaskMoveUp_pressed()
{
    CommandStep undoStep(this, QStringLiteral("Move mask up"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Move selected mask up
    MasksTreeWidget->setUpdatesEnabled(false);
    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if ((maskSettings[i]->widgetitem) != nullptr)
                if ((maskSettings[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemAbove(maskSettings[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if ((maskSettings[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = maskSettings[i]->widgetitem;
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                maskSettings[i]->widgetitem = maskSettings[j]->widgetitem;

                                maskSettings[j]->ListOrder = temp;
                                maskSettings[j]->widgetitem = temp2;

                                /*                  int index=MasksTreeWidget->indexOfTopLevelItem(maskSettings[i]->widgetitem);
                                                    QTreeWidgetItem *temp1=MasksTreeWidget->takeTopLevelItem(index);
                                                    MasksTreeWidget->insertTopLevelItem(index-1,temp1);
                                */

                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                maskSettings[i]->widgetitem->setSelected(true);
                                maskSettings[j]->widgetitem->setSelected(false);
                                MasksTreeWidget->scrollToItem(maskSettings[j]->widgetitem);
                                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                                RefreshOneMaskItem(maskSettings[j]->widgetitem, j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                RefreshMasksBoxes();
                                return;

                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MainWindow::on_MaskMoveDown_pressed()
{
    CommandStep undoStep(this, QStringLiteral("Move mask down"));
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Move selected mask down
//  QTime t;
//  t.start();
    MasksTreeWidget->setUpdatesEnabled(false);

    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if ((maskSettings[i]->widgetitem) != nullptr)
                if ((maskSettings[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemBelow(maskSettings[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if ((maskSettings[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = maskSettings[i]->widgetitem;
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                maskSettings[i]->widgetitem = maskSettings[j]->widgetitem;

                                maskSettings[j]->ListOrder = temp;
                                maskSettings[j]->widgetitem = temp2;

                                //now do it in the widget
                                //find index
                                //int index=MasksTreeWidget->indexOfTopLevelItem(MasksSettings[i]->widgetitem);
                                //QTreeWidgetItem *temp1=MasksTreeWidget->takeTopLevelItem(index);
                                //MasksTreeWidget->insertTopLevelItem(index+1,temp1);
                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                maskSettings[i]->widgetitem->setSelected(true);
                                maskSettings[j]->widgetitem->setSelected(false);
                                MasksTreeWidget->scrollToItem(maskSettings[j]->widgetitem);
                                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                                RefreshOneMaskItem(maskSettings[j]->widgetitem, j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                RefreshMasksBoxes();
                                return;
                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MainWindow::on_MaskAdd_pressed()
{
    QString s;
    QTextStream(&s) << "Mask " << requireProject()->maxUsedMask() + 1;
    Mask *m = new Mask(s);
    requireProject()->addMaskSetting(m);

    QStringList strings;
    strings.append("");
    strings.append(requireProject()->maskSettings()[requireProject()->maxUsedMask() + 1]->Name);
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled);
    MasksTreeWidget->addTopLevelItem(item);

    requireProject()->maskSettings()[requireProject()->maxUsedMask() + 1]->widgetitem = item; //store pointer
    RefreshOneMaskItem(item, requireProject()->maxUsedMask() + 1);
    requireProject()->adjustMaxUsedMask(1);
    RefreshMasksBoxes();

    //create colours, BG first

}

void MainWindow::on_MaskDelete_pressed()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (maxUsedMask == 0)
    {
        Message("Can't delete the last mask!");
        return;
    }
    QList <int> list;
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                list.append(i);
            }
    }
    if (list.count() > 0)
    {
        DeleteMaskDialog dialog(list);
        dialog.exec();

        CleanseOutputObjects();
        ShowImage(graphicsView);
        RefreshMasks();
        RefreshMasksBoxes();
        ResetUndo();
    }
}

//These are menu equivs to my buttons in mask/seg toolboxes - passthrough slots
void MainWindow::on_actionNew_mask_triggered()
{
    on_MaskAdd_pressed();
}

void MainWindow::on_actionDelete_selected_mask_s_triggered()
{
    on_MaskDelete_pressed();
}

/**
 * @brief MainWindow::RefreshOneMaskItem
 * Refreshes the visual representation of a single mask item in the masks tree widget.
 * Updates the color swatches, visibility and lock icons, and mask name display.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the mask in the MasksSettings array
 */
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
        RefreshMasks();
        RefreshMasksBoxes();
    }
    if (!event.SegmentChanges.isEmpty())
    {
        RefreshSegments();
        RefreshSegmentsBoxes();
        RefreshCurves(); //curve rows name their segment
    }
    if (activationChanged)
    {
        ResetFilesDirty();
        guiState().rangeScene()->Refresh();
    }
    RefreshOutputObjects(); //output object names come from masks and segments
    ShowImage(graphicsView);
    if (previewChanged) previewWidget3D->rebuildAll();
}

void MainWindow::RefreshOneMaskItem(QTreeWidgetItem *item, int i)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    /// Create color swatch for background color
    QLabel *test = new ColourSwatchLabel(QColor(maskSettings[i]->BackColour[0], maskSettings[i]->BackColour[1], maskSettings[i]->BackColour[2]));

    /// Create color swatch for foreground color
    QLabel *test2 = new ColourSwatchLabel(QColor(maskSettings[i]->ForeColour[0], maskSettings[i]->ForeColour[1], maskSettings[i]->ForeColour[2]));

    item->setText(0, " ");
    if (requireProject()->selectedMask() == i && requireProject()->selectedRightMask() != i) item->setText(0, "L");
    if (requireProject()->selectedRightMask() == i && requireProject()->selectedMask() != i) item->setText(0, "R");
    if (requireProject()->selectedRightMask() == i && requireProject()->selectedMask() == i) item->setText(0, "B");

    MasksTreeWidget->setItemWidget (item, 2, test);
    MasksTreeWidget->setItemWidget (item, 3, test2);

    item->setText(1, maskSettings[i]->Name);

    //now my write, show, lock widgets
    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (maskSettings[i]->Show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    MasksTreeWidget->setItemWidget (item, 4, show);

    QLabel *lock = new QLabel();
    if (maskSettings[i]->Lock)
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_closed.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    else
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_open.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    MasksTreeWidget->setItemWidget (item, 5, lock);
}

/**
 * @brief MainWindow::RefreshMasks
 * Completely refreshes the masks tree widget display. Rebuilds all mask items in the tree,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MainWindow::RefreshMasks()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    // Guard against calls with no active dataset
    if (maxUsedMask < 0 || maskSettings.isEmpty())
        return;

    m_rebuildingLists = true;
    QElapsedTimer t;
    t.start();

    QList <bool> selflags;

    /// Save current selection state before clearing tree
    MasksTreeWidget->setUpdatesEnabled(false);
    /// Record which items are currently selected
    for (int i = 0; i <= maxUsedMask; i++)
    {
        bool sf = false;
        /// Skip if this mask entry is not initialized
        if (!maskSettings[i])
            continue;
        if (maskSettings[i]->widgetitem)
        {
            if ((maskSettings[i]->widgetitem)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    MasksTreeWidget->clear();
    QTreeWidgetItem *item;

    /// Find lowest listorder...
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        /// Find the mask with the lowest list order that hasn't been processed yet
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            /// Skip null entries
            if (!maskSettings[j])
                continue;
            if (maskSettings[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        QStringList strings;
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        QString m;
        strings.append(m);
        item = new QTreeWidgetItem(strings);
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        MasksTreeWidget->addTopLevelItem(item);

        RefreshOneMaskItem(item, i);
        //create colours, BG first


        if (selflags[i]) item->setSelected(true);
        maskSettings[i]->widgetitem = item; //store pointer
    }
    MasksTreeWidget->resizeColumnToContents(1); //resize text column
    MasksTreeWidget->setUpdatesEnabled(true);
    m_rebuildingLists = false;
    on_MasksTreeWidget_itemSelectionChanged();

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

void MainWindow::on_MasksTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_MasksTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

    if (column > 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if ((maskSettings[i]->widgetitem) == item)
                {

                    int o = requireProject()->selectedRightMask();
                    requireProject()->setSelectedRightMask(i);
                    RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                    RefreshOneMaskItem(item, i);
                    RefreshMasksBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if ((maskSettings[i]->widgetitem) == item)
                {
                    int o = requireProject()->selectedMask();
                    requireProject()->setSelectedMask(i);
                    RefreshOneMaskItem(item, i);
                    RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                    RefreshMasksBoxes();
                }
            }
        }
    }
}

void MainWindow::on_MasksTreeWidget_itemSelectionChanged()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (m_rebuildingLists) return;


    //do the underlining trick
    for (int i = 0; i < MasksTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    MasksTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(1, f);
    }

    if (MasksTreeWidget->selectedItems().count() == 1 && m_noSelectionUpdate == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (maskSettings[i]->widgetitem->isSelected())
            {
                int o = requireProject()->selectedMask();
                requireProject()->setSelectedMask(i);
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                RefreshMasksBoxes();
            }
        }
    }
}

/*Now mask copying stuff*/

void MainWindow::on_actionMaskCopy_selected_from_Previous_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    ProgressDialog cop;
    if (requireProject()->currentFile() == 0) Message("This is the first slice image in the dataset");
    else
    {
        cop.MaskCopy(requireProject()->currentFile() - 1, this);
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
    cop.MaskCopy(requireProject()->currentFile(), this);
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
        cop.MaskCopy(requireProject()->currentFile() + 1, this);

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
    ProgressDialog cop;
    if (SliceSelectorList->selectedItems().count() == 0 || SliceSelectorList->selectedItems().count() > 1 || (SliceSelectorList->selectedItems().count() == 1
                                                                                                              && SliceSelectorList->item(requireProject()->currentFile())->isSelected()))
        Message("Select ONE other slice to copy from");
    else
        for (int i = 0; i < slices.fileCount; i++)
            if (SliceSelectorList->item(i)->isSelected())
            {
                cop.MaskCopy2(i, this);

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
    cop.CurvesToMasks(this);
}
