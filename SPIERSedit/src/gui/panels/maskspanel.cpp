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
    masksTreeWidget->headerItem()->setText(0, "Btn.");
    masksTreeWidget->headerItem()->setText(1, "Mask Name");
    masksTreeWidget->headerItem()->setText(2, "Col A");
    masksTreeWidget->setColumnWidth(2, 20);
    masksTreeWidget->headerItem()->setText(3, "Col B");
    masksTreeWidget->setColumnWidth(3, 20);
    masksTreeWidget->headerItem()->setText(4, "Show");
    masksTreeWidget->headerItem()->setText(5, "Lock");
    masksTreeWidget->headerItem()->setText(6, "");
    masksTreeWidget->header()->setSectionsMovable(false);
    masksTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    masksTreeWidget->setColumnHidden(6, true); // an empty column that only took the spare width
    NameColumnFitter::install(masksTreeWidget, 1); // the names take the spare width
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
    return m_items.value(maskSettings[index]->id, nullptr);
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
    masksTreeWidget->setColumnWidth(0, 14);
    masksTreeWidget->setColumnWidth(2, 10);
    masksTreeWidget->setColumnWidth(3, 10);
    masksTreeWidget->setColumnWidth(4, 16);
    masksTreeWidget->setColumnWidth(5, 16);
    masksTreeWidget->setUniformRowHeights(true);
}

void MasksPanel::on_masksTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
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
            if (column == 4)  maskSettings[i]->show = !(maskSettings[i]->show);
            if (column == 5)  maskSettings[i]->lock = !(maskSettings[i]->lock);
            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, maskSettings[i]->name);

                if (temp != "") maskSettings[i]->name = temp;
                m_window->outputObjectsPanel->refresh();
            }

            if (column == 3)   //foreground
            {
                QColor newcol;

                newcol = QColorDialog::getColor(QColor(maskSettings[i]->foreColour[0], maskSettings[i]->foreColour[1], maskSettings[i]->foreColour[2]));
                if (newcol.isValid())
                {
                    maskSettings[i]->foreColour[0] = newcol.red();
                    maskSettings[i]->foreColour[1] = newcol.green();
                    maskSettings[i]->foreColour[2] = newcol.blue();

                    int c = maskSettings[i]->contrast + 1;
                    if (c == 6) c = 20000; //big value, want 0's!
                    maskSettings[i]->backColour[0] = maskSettings[i]->foreColour[0] / c;
                    maskSettings[i]->backColour[1] = maskSettings[i]->foreColour[1] / c;
                    maskSettings[i]->backColour[2] = maskSettings[i]->foreColour[2] / c;
                }
            }


            if (column == 2)   //background - custom dialog
            {
                ContrastDialog cdialog(i);
                cdialog.exec();
            }
            refreshMask(i);
            masksTreeWidget->resizeColumnToContents(1); //resize text column
            showImage(m_window->graphicsView);
        }
    guiState().listDoubleClickTimer().restart();
}

void MasksPanel::on_maskMoveUp_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move mask up"));
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Move selected mask up
    masksTreeWidget->setUpdatesEnabled(false);
    if ((masksTreeWidget->selectedItems()).count() != 1)
        showMessageBox("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = masksTreeWidget->itemAbove(item(i));
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->listOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                maskSettings[i]->listOrder = maskSettings[j]->listOrder;
                                m_items[maskSettings[i]->id] = item(j);

                                maskSettings[j]->listOrder = temp;
                                m_items[maskSettings[j]->id] = temp2;

                                masksTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                masksTreeWidget->scrollToItem(item(j));
                                refreshMask(i);
                                refreshMask(j);
                                masksTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshMaskBoxes();
                                return;

                            }
                }
        }
    }
    masksTreeWidget->setUpdatesEnabled(true);
}

void MasksPanel::on_maskMoveDown_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move mask down"));
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Move selected mask down
    masksTreeWidget->setUpdatesEnabled(false);

    if ((masksTreeWidget->selectedItems()).count() != 1)
        showMessageBox("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one below in list
                    QTreeWidgetItem *search = masksTreeWidget->itemBelow(item(i));
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->listOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                maskSettings[i]->listOrder = maskSettings[j]->listOrder;
                                m_items[maskSettings[i]->id] = item(j);

                                maskSettings[j]->listOrder = temp;
                                m_items[maskSettings[j]->id] = temp2;

                                masksTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                masksTreeWidget->scrollToItem(item(j));
                                refreshMask(i);
                                refreshMask(j);
                                masksTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshMaskBoxes();
                                return;
                            }
                }
        }
    }
    masksTreeWidget->setUpdatesEnabled(true);
}

void MasksPanel::on_maskAdd_pressed()
{
    const ProjectPtr project = requireProject();
    if (project->maxUsedMask() + 1 >= MAX_MASKS)
    {
        showMessageBox(QStringLiteral("A project can have at most %1 masks.").arg(MAX_MASKS));
        return;
    }
    QString s;
    QTextStream(&s) << "Mask " << project->maxUsedMask() + 1;
    Mask *m = new Mask(*project, s);
    project->addMaskSetting(m);

    QStringList strings;
    strings.append("");
    strings.append(project->maskSettings()[project->maxUsedMask() + 1]->name);
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled);
    masksTreeWidget->addTopLevelItem(item);

    m_items[m->id] = item; //store pointer
    refreshItem(item, project->maxUsedMask() + 1);
    project->adjustMaxUsedMask(1);
    m_window->mainToolboxPanel->refreshMaskBoxes();
}

void MasksPanel::on_maskDelete_pressed()
{
    const ProjectPtr project = requireProject();
    const int maxUsedMask = project->maxUsedMask();
    if (maxUsedMask == 0)
    {
        showMessageBox("Can't delete the last mask!");
        return;
    }
    const QList<int> list = selectedMasks();
    if (list.count() > 0)
    {
        DeleteMaskDialog dialog(list);
        dialog.exec();

        m_window->cleanseOutputObjects();
        showImage(m_window->graphicsView);
        refresh();
        m_window->mainToolboxPanel->refreshMaskBoxes();
        m_window->resetUndo();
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
    QLabel *test = new ColourSwatchLabel(QColor(maskSettings[i]->backColour[0], maskSettings[i]->backColour[1], maskSettings[i]->backColour[2]));

    /// Create color swatch for foreground color
    QLabel *test2 = new ColourSwatchLabel(QColor(maskSettings[i]->foreColour[0], maskSettings[i]->foreColour[1], maskSettings[i]->foreColour[2]));

    item->setText(0, " ");
    if (project->selectedMask() == i && project->selectedRightMask() != i) item->setText(0, "L");
    if (project->selectedRightMask() == i && project->selectedMask() != i) item->setText(0, "R");
    if (project->selectedRightMask() == i && project->selectedMask() == i) item->setText(0, "B");

    masksTreeWidget->setItemWidget (item, 2, test);
    masksTreeWidget->setItemWidget (item, 3, test2);

    item->setText(1, maskSettings[i]->name);

    //now my write, show, lock widgets
    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (maskSettings[i]->show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    masksTreeWidget->setItemWidget (item, 4, show);

    QLabel *lock = new QLabel();
    if (maskSettings[i]->lock)
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_closed.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    else
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_open.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    masksTreeWidget->setItemWidget (item, 5, lock);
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
    masksTreeWidget->setUpdatesEnabled(false);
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

    masksTreeWidget->clear();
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
            if (maskSettings[j]->listOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->listOrder;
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
        masksTreeWidget->addTopLevelItem(row);

        refreshItem(row, i);
        //create colours, BG first


        if (selflags[i]) row->setSelected(true);
        m_items[maskSettings[i]->id] = row; //store pointer
    }
    masksTreeWidget->resizeColumnToContents(1); //resize text column
    masksTreeWidget->setUpdatesEnabled(true);
    guiState().setRebuildingLists(false);
    on_masksTreeWidget_itemSelectionChanged();

}

void MasksPanel::on_masksTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_masksTreeWidget_itemDoubleClicked(item, column);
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

void MasksPanel::on_masksTreeWidget_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    if (guiState().rebuildingLists()) return;


    //do the underlining trick
    for (int i = 0; i < masksTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    masksTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(1, f);
    }

    if (masksTreeWidget->selectedItems().count() == 1 && guiState().noSelectionUpdate() == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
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
