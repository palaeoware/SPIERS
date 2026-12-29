/**
 * @file
 * Source: The Masks panel: the list of masks and its buttons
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

#include "gui/panels/maskspanel.h"
#include "gui/mainwindow/commandstep.h"
#include "gui/widgets/namecolumnfitter.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "gui/dialogs/contrastdialog.h"
#include "gui/dialogs/deletemaskdialog.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include "undo/undo.h"

#include <QApplication>
#include <QColorDialog>
#include <QInputDialog>
#include <QTextStream>
#include <QTime>

MasksPanel::MasksPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);

    //sort out mask headings issue
    MasksTreeWidget->headerItem()->setText(0, "Btn.");
    MasksTreeWidget->headerItem()->setText(1, "Mask Name");
    MasksTreeWidget->headerItem()->setText(2, "Col A");
    MasksTreeWidget->setColumnWidth(2, 20);
    MasksTreeWidget->headerItem()->setText(3, "Col B");
    MasksTreeWidget->setColumnWidth(3, 20);
    MasksTreeWidget->headerItem()->setText(4, "Show");
    MasksTreeWidget->headerItem()->setText(5, "Lock");
    MasksTreeWidget->headerItem()->setText(6, "");
    MasksTreeWidget->header()->setSectionsMovable(false);
    MasksTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    MasksTreeWidget->setColumnHidden(6, true); // an empty column that only took the spare width
    NameColumnFitter::install(MasksTreeWidget, 1); // the names take the spare width
}

void MasksPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

QTreeWidgetItem *MasksPanel::item(int index) const
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    if (index < 0 || index >= maskSettings.count()) return nullptr;
    return m_items.value(maskSettings[index]->Id, nullptr);
}

QList<int> MasksPanel::selectedMasks() const
{
    const ProjectPtr project = requireProject();
    QList<int> selected;
    const int maxUsedMask = project->maxUsedMask();
    for (int i = 0; i <= maxUsedMask; i++)
    {
        QTreeWidgetItem *row = item(i);
        if (row != nullptr && row->isSelected()) selected.append(i);
    }
    return selected;
}

void MasksPanel::forgetRows()
{
    m_items.clear();
}

void MasksPanel::refreshMask(int index)
{
    refreshItem(item(index), index);
}

void MasksPanel::applyColumnWidths()
{
//  MasksTreeWidget->resizeColumnToContents(0); //do once only - user on their own after that
//  MasksTreeWidget->resizeColumnToContents(1); //do once only - user on their own after that
    MasksTreeWidget->setColumnWidth(0, 14);
    MasksTreeWidget->setColumnWidth(2, 10);
    MasksTreeWidget->setColumnWidth(3, 10);
    MasksTreeWidget->setColumnWidth(4, 16);
    MasksTreeWidget->setColumnWidth(5, 16);
    //MasksTreeWidget->resizeColumnToContents(4);
    //MasksTreeWidget->resizeColumnToContents(5);
    //MasksTreeWidget->resizeColumnToContents(6);
    MasksTreeWidget->setUniformRowHeights(true);
    //MasksTreeWidget->setUniformItemSizes(true);
}

void MasksPanel::on_MasksTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    if (guiState().listDoubleClickTimer().elapsed() < 100) return; //avoid double calls
    //invert a yes/no
    for (int i = 0; i <= maxUsedMask; i++)
        if (item == this->item(i))   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Change mask"), QStringLiteral("Rename mask"), QStringLiteral("Set mask contrast"),
                                                    QStringLiteral("Recolour mask"), QStringLiteral("Show or hide mask"), QStringLiteral("Lock or unlock mask")
                                                   };
            CommandStep undoStep(m_window, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change mask"));
            //if (column==4)    MasksSettings[i]->Write=!(MasksSettings[i]->Write);
            if (column == 4)  maskSettings[i]->Show = !(maskSettings[i]->Show);
            if (column == 5)  maskSettings[i]->Lock = !(maskSettings[i]->Lock);
            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, maskSettings[i]->Name);

                if (temp != "") maskSettings[i]->Name = temp;
                m_window->outputObjectsPanel->refresh();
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
            refreshMask(i);
            MasksTreeWidget->resizeColumnToContents(1); //resize text column
            ShowImage(m_window->graphicsView);
        }
    guiState().listDoubleClickTimer().restart();
}

void MasksPanel::on_MaskMoveUp_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move mask up"));
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Move selected mask up
    MasksTreeWidget->setUpdatesEnabled(false);
    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemAbove(item(i));
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                m_items[maskSettings[i]->Id] = item(j);

                                maskSettings[j]->ListOrder = temp;
                                m_items[maskSettings[j]->Id] = temp2;

                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                MasksTreeWidget->scrollToItem(item(j));
                                refreshMask(i);
                                refreshMask(j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshMaskBoxes();
                                return;

                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MasksPanel::on_MaskMoveDown_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move mask down"));
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Move selected mask down
    MasksTreeWidget->setUpdatesEnabled(false);

    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one below in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemBelow(item(i));
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                m_items[maskSettings[i]->Id] = item(j);

                                maskSettings[j]->ListOrder = temp;
                                m_items[maskSettings[j]->Id] = temp2;

                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                MasksTreeWidget->scrollToItem(item(j));
                                refreshMask(i);
                                refreshMask(j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshMaskBoxes();
                                return;
                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MasksPanel::on_MaskAdd_pressed()
{
    const ProjectPtr project = requireProject();
    QString s;
    QTextStream(&s) << "Mask " << project->maxUsedMask() + 1;
    Mask *m = new Mask(*project, s);
    project->addMaskSetting(m);

    QStringList strings;
    strings.append("");
    strings.append(project->maskSettings()[project->maxUsedMask() + 1]->Name);
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled);
    MasksTreeWidget->addTopLevelItem(item);

    m_items[m->Id] = item; //store pointer
    refreshItem(item, project->maxUsedMask() + 1);
    project->adjustMaxUsedMask(1);
    m_window->mainToolboxPanel->refreshMaskBoxes();
}

void MasksPanel::on_MaskDelete_pressed()
{
    const ProjectPtr project = requireProject();
    const int maxUsedMask = project->maxUsedMask();
    if (maxUsedMask == 0)
    {
        Message("Can't delete the last mask!");
        return;
    }
    const QList<int> list = selectedMasks();
    if (list.count() > 0)
    {
        DeleteMaskDialog dialog(list);
        dialog.exec();

        m_window->CleanseOutputObjects();
        ShowImage(m_window->graphicsView);
        refresh();
        m_window->mainToolboxPanel->refreshMaskBoxes();
        m_window->ResetUndo();
    }
}

/**
 * Refreshes the visual representation of a single mask item in the masks tree widget.
 * Updates the color swatches, visibility and lock icons, and mask name display.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the mask in the MasksSettings array
 */
void MasksPanel::refreshItem(QTreeWidgetItem *item, int i)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    /// Create color swatch for background color
    QLabel *test = new ColourSwatchLabel(QColor(maskSettings[i]->BackColour[0], maskSettings[i]->BackColour[1], maskSettings[i]->BackColour[2]));

    /// Create color swatch for foreground color
    QLabel *test2 = new ColourSwatchLabel(QColor(maskSettings[i]->ForeColour[0], maskSettings[i]->ForeColour[1], maskSettings[i]->ForeColour[2]));

    item->setText(0, " ");
    if (project->selectedMask() == i && project->selectedRightMask() != i) item->setText(0, "L");
    if (project->selectedRightMask() == i && project->selectedMask() != i) item->setText(0, "R");
    if (project->selectedRightMask() == i && project->selectedMask() == i) item->setText(0, "B");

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
 * Completely refreshes the masks tree widget display. Rebuilds all mask items in the tree,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MasksPanel::refresh()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    // Guard against calls with no active dataset
    if (maxUsedMask < 0 || maskSettings.isEmpty())
        return;

    guiState().setRebuildingLists(true);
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
        if (item(i))
        {
            if (item(i)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    MasksTreeWidget->clear();
    m_items.clear(); //the rows are gone; a fresh project reuses the Ids
    QTreeWidgetItem *row;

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
        row = new QTreeWidgetItem(strings);
        row->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        MasksTreeWidget->addTopLevelItem(row);

        refreshItem(row, i);
        //create colours, BG first


        if (selflags[i]) row->setSelected(true);
        m_items[maskSettings[i]->Id] = row; //store pointer
    }
    MasksTreeWidget->resizeColumnToContents(1); //resize text column
    MasksTreeWidget->setUpdatesEnabled(true);
    guiState().setRebuildingLists(false);
    on_MasksTreeWidget_itemSelectionChanged();

}

void MasksPanel::on_MasksTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_MasksTreeWidget_itemDoubleClicked(item, column);
        return;
    }

    if (column > 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if (this->item(i) == item)
                {

                    int o = project->selectedRightMask();
                    project->setSelectedRightMask(i);
                    refreshMask(o);
                    refreshItem(item, i);
                    m_window->mainToolboxPanel->refreshMaskBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if (this->item(i) == item)
                {
                    int o = project->selectedMask();
                    project->setSelectedMask(i);
                    refreshItem(item, i);
                    refreshMask(o);
                    m_window->mainToolboxPanel->refreshMaskBoxes();
                }
            }
        }
    }
}

void MasksPanel::on_MasksTreeWidget_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    if (guiState().rebuildingLists()) return;


    //do the underlining trick
    for (int i = 0; i < MasksTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    MasksTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(1, f);
    }

    if (MasksTreeWidget->selectedItems().count() == 1 && guiState().noSelectionUpdate() == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (item(i)->isSelected())
            {
                int o = project->selectedMask();
                project->setSelectedMask(i);
                refreshMask(i);
                refreshMask(o);
                m_window->mainToolboxPanel->refreshMaskBoxes();
            }
        }
    }
}
