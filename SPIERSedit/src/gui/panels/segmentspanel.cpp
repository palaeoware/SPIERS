/**
 * @file
 * Source: The Segments panel: the list of segments and its buttons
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

#include "gui/panels/segmentspanel.h"
#include "gui/mainwindow/commandstep.h"
#include "gui/widgets/namecolumnfitter.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "io/fileio.h"
#include "io/slices/slicefiles.h"
#include "io/segmentfiles.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "ml/mlinterface.h"
#include "gui/dialogs/progressdialog.h"
#include "project/projectmanager.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "undo/undo.h"

#include <QApplication>
#include <QColorDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QMutexLocker>
#include <QTextStream>

SegmentsPanel::SegmentsPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);

    SegmentsTreeWidget->headerItem()->setText(0, "");
    SegmentsTreeWidget->headerItem()->setText(1, "Segment Name");
    SegmentsTreeWidget->headerItem()->setText(2, "Col");
    SegmentsTreeWidget->headerItem()->setText(3, "");
    SegmentsTreeWidget->headerItem()->setText(4, "");
    SegmentsTreeWidget->header()->setSectionsMovable(false);
    SegmentsTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    SegmentsTreeWidget->setColumnHidden(5, true); // an empty column that only took the spare width
    NameColumnFitter::install(SegmentsTreeWidget, 1); // the names take the spare width
}

void SegmentsPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

QTreeWidgetItem *SegmentsPanel::item(int index) const
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    if (index < 0 || index >= segments.count()) return nullptr;
    return m_items.value(segments[index]->Id, nullptr);
}

QList<int> SegmentsPanel::selectedSegments() const
{
    const ProjectPtr project = requireProject();
    QList<int> selected;
    const int segmentCount = project->segmentCount();
    for (int i = 0; i < segmentCount; i++)
    {
        QTreeWidgetItem *row = item(i);
        if (row != nullptr && row->isSelected()) selected.append(i);
    }
    return selected;
}

void SegmentsPanel::forgetRows()
{
    m_items.clear();
}

void SegmentsPanel::refreshSegment(int index)
{
    refreshItem(item(index), index);
}

void SegmentsPanel::applyColumnWidths()
{
    SegmentsTreeWidget->setColumnWidth(0, 14);
    SegmentsTreeWidget->setColumnWidth(2, 28);
    SegmentsTreeWidget->setColumnWidth(3, 20);
    SegmentsTreeWidget->setColumnWidth(4, 20);
    SegmentsTreeWidget->setUniformRowHeights(true);
}

void SegmentsPanel::on_SegmentMoveUp_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move segment up"));
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    //Move selected segment up list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        showMessageBox("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemAbove(item(i));
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                m_items[segments[i]->Id] = item(j);

                                segments[j]->ListOrder = temp;
                                m_items[segments[j]->Id] = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(item(j));
                                refreshSegment(i);
                                refreshSegment(j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshSegmentBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(true);
}

void SegmentsPanel::on_SegmentMoveDown_pressed()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move segment down"));
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    //Move selected segment down list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        showMessageBox("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemBelow(item(i));
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                m_items[segments[i]->Id] = item(j);

                                segments[j]->ListOrder = temp;
                                m_items[segments[j]->Id] = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(item(j));
                                refreshSegment(i);
                                refreshSegment(j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                m_window->mainToolboxPanel->refreshSegmentBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(true);
}

/**
 * @brief SegmentsPanel::refreshItem
 * Refreshes the visual representation of a single segment item in the segments tree widget.
 * Updates the color swatch, activation state icon, and lock icon. Similar to RefreshOneMaskItem.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the segment in the Segments array
 */
void SegmentsPanel::refreshItem(QTreeWidgetItem *item, int i)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    /// Create color swatch for segment color
    QLabel *test = new ColourSwatchLabel(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));

    item->setText(0, " ");
    if (project->currentSegment() == i && project->currentRightSegment() != i) item->setText(0, "L");
    if (project->currentRightSegment() == i && project->currentSegment() != i) item->setText(0, "R");
    if (project->currentRightSegment() == i && project->currentSegment() == i) item->setText(0, "B");

    SegmentsTreeWidget->setItemWidget (item, 2, test);

    item->setText(1, segments[i]->Name);

    //now my write, show, lock widgets
    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *write = new QLabel();
    if (segments[i]->Activated)
        write->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        write->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    SegmentsTreeWidget->setItemWidget (item, 3, write);

    QLabel *lock = new QLabel();
    if (segments[i]->Locked)
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_closed.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    else
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_open.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    SegmentsTreeWidget->setItemWidget (item, 4, lock);
}

/**
 * @brief SegmentsPanel::refresh
 * Completely refreshes the segments tree widget display. Rebuilds all segment items,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void SegmentsPanel::refresh()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    /// Guard against calls with no active dataset
    if (segmentCount <= 0 || segments.empty())
        return;

    QList <bool> selflags;
    guiState().setRebuildingLists(true);

    /// Disable updates to prevent selection chaining event cascades
    SegmentsTreeWidget->setUpdatesEnabled(false);
    /// Record which items are currently selected
    for (int i = 0; i < segmentCount; i++)
    {
        bool sf = false;
        /// Skip if this segment entry is not initialized
        if (!segments[i])
            continue;
        if (item(i))
        {
            if (item(i)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    SegmentsTreeWidget->clear();
    m_items.clear(); //the rows are gone; a fresh project reuses the Ids
    QTreeWidgetItem *row;

    //first find lowest listorder...


    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->ListOrder;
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
        QString m;
        strings.append(m);


        row = new QTreeWidgetItem(strings);
        row->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        SegmentsTreeWidget->addTopLevelItem(row);

        refreshItem(row, i);
        //create colours, BG first



        m_items[segments[i]->Id] = row; //store pointer
        if (selflags[i])
        {
            row->setSelected(true);
        }

    }

    SegmentsTreeWidget->resizeColumnToContents(1);
    SegmentsTreeWidget->setUpdatesEnabled(true);

    guiState().setRebuildingLists(false);
    on_SegmentsTreeWidget_itemSelectionChanged();

    guiState().rangeScene()->Refresh();
    return;
}

void SegmentsPanel::on_SegmentAdd_pressed()
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QList<QImage *> &greyArrays = project->greyArrays();
    //New Segment
    //Creates a new segment and adds it to the list
    //Will need to (a) Create segment structure and add it to segments
    //(b) redraw boxes and docker
    // (c) create files with appropriate indices - all with 0's for now
    if (QMessageBox::question(this, "Create Segments", "This will create a new segments and associated files - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
            != QMessageBox::Ok) return;

    // The cache is emptied and the slice reloaded from disk below: save this
    // slice's unsaved painting first, as segment delete does.
    saveChangedSliceData(*project, project->currentFile());

    // The files first (Escape stops their writing): the segment is added only once all exist
    {
        ProgressDialog cop;
        if (!makeNewSegmentFiles(*project, cop, project->segmentCount())) return;
    }

    QString s;
    QTextStream(&s) << "Segment " << project->segmentCount() + 1;
    Segment *m = new Segment(*project, s);
    project->addSegment(m);
    QStringList strings;
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable |  Qt::ItemIsEnabled);
    SegmentsTreeWidget->addTopLevelItem(item);

    greyArrays.append(nullptr);

    // Hold the slice cache's lock while the cache is emptied and the segment
    // count grows: the 3D preview build reads the cache under it.
    QRecursiveMutex &cacheMutex = project->sliceCache().mutex();
    cacheMutex.lock();
    clearSliceCache(*project);
    project->adjustSegmentCount(1);
    loadSliceData(*project, project->currentFile());

    m_items[m->Id] = item; //store pointer
    refreshItem(item, project->segmentCount() - 1);
    refresh();
    m_window->mainToolboxPanel->refreshSegmentBoxes();
    showImage(m_window->graphicsView);
    cacheMutex.unlock();
    //no need to do a showimage - am creating these files empty
    project->resetFilesDirty();
    m_window->mlInterface()->ResetRFAndSample();
}

void SegmentsPanel::on_SegmentDelete_pressed()
{
    const ProjectPtr project = requireProject();
    const int segmentCount = project->segmentCount();
    const ProjectSlices slices = project->slices();
    saveChangedSliceData(*project, project->currentFile());
    const QList<int> list = selectedSegments();
    if (list.count() == segmentCount)
    {
        showMessageBox("Can't delete the last segment");
        return;
    }
    if (list.count() > 0)
    {
        QString mess = "";
        if (slices.zsparsity > 1) mess = ", even where excluded from the current dataset by your Z sparsity setting";
        if (QMessageBox::question(this, "Delete Segments", "This will remove these segments and delete all their associated files" + mess + " - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Ok)
        {
            // Hold the slice cache's lock while the segment files are deleted and
            // renamed: the 3D preview build reads the cache, and the files, under it.
            QMutexLocker<QRecursiveMutex> locker(&project->sliceCache().mutex());
            clearSliceCache(*project);
            ProgressDialog dialog;
            deleteSegments(*project, dialog, list);

            m_window->cleanseOutputObjects();
            refresh();
            m_window->curvesPanel->refresh();
            m_window->mainToolboxPanel->refreshSegmentBoxes();
            forgetCachedSegmentImages(*project);
            loadSliceData(*project, project->currentFile());
            showImage(m_window->graphicsView);
            m_window->resetUndo();
            m_window->mlInterface()->ResetRFAndSample();
        }
    }
    project->resetFilesDirty();
}

void SegmentsPanel::on_SegmentsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const int segmentCount = project->segmentCount();

    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_SegmentsTreeWidget_itemDoubleClicked(item, column);
        return;
    }

    if (column != 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if (this->item(i) == item)
                {
                    int o = project->currentRightSegment();
                    project->setCurrentRightSegment(i);
                    if (o >= 0) refreshSegment(o); //not if delete all!
                    refreshItem(item, i);
                    m_window->mainToolboxPanel->refreshSegmentBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if (this->item(i) == item)
                {
                    int o = project->currentSegment();
                    project->setCurrentSegment(i);
                    refreshItem(item, i);
                    refreshSegment(o);
                    m_window->mainToolboxPanel->refreshSegmentBoxes();
                    m_window->setUpGenerationToolbox(project->currentSegment());
                    showImage(m_window->graphicsView);
                }
            }
        }
    }
}

void SegmentsPanel::on_SegmentsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    if (guiState().listDoubleClickTimer().elapsed() < 100) return; //avoid double calls
    //invert a yes/no etc - code largely from masks version
    for (int i = 0; i < segmentCount; i++)
        if (item == this->item(i))   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Change segment"), QStringLiteral("Rename segment"), QStringLiteral("Recolour segment"),
                                                    QStringLiteral("Activate or deactivate segment"), QStringLiteral("Lock or unlock segment")
                                                   };
            CommandStep undoStep(m_window, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change segment"));
            if (column == 4)  segments[i]->Locked = !(segments[i]->Locked);
            if (column == 3)
            {
                segments[i]->Activated = !(segments[i]->Activated);
                project->resetFilesDirty();
                guiState().rangeScene()->Refresh();
            }

            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, segments[i]->Name);

                if (temp != "") segments[i]->Name = temp;
                m_window->outputObjectsPanel->refresh();
                m_window->curvesPanel->refresh();
            }

            if (column == 2)   //colour
            {
                QColor newcol = QColorDialog::getColor(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));
                if (newcol.isValid())
                {
                    segments[i]->Colour[0] = newcol.red();
                    segments[i]->Colour[1] = newcol.green();
                    segments[i]->Colour[2] = newcol.blue();
                }
            }

            refreshSegment(i);
            SegmentsTreeWidget->resizeColumnToContents(1);

            showImage(m_window->graphicsView);
            m_window->previewWidget3D->rebuildAll(); // colour is baked into texture
        }
    guiState().listDoubleClickTimer().restart();
}

void SegmentsPanel::on_SegmentsTreeWidget_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    if (guiState().rebuildingLists()) return; //do the underlining trick
    for (int i = 0; i < SegmentsTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t = SegmentsTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected()) f.setUnderline(true);
        else     f.setUnderline(false);
        t->setFont(1, f);
    }

    //if only one item selected, change the primary selection!

    if (SegmentsTreeWidget->selectedItems().count() == 1 && guiState().noSelectionUpdate() == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if (item(i)->isSelected())
            {
                int o = project->currentSegment();
                project->setCurrentSegment(i);
                refreshSegment(i);
                refreshSegment(o);
                m_window->mainToolboxPanel->refreshSegmentBoxes();
                m_window->setUpGenerationToolbox(project->currentSegment());
                showImage(m_window->graphicsView);
                guiState().rangeScene()->Refresh();
            }
        }
    }
}
