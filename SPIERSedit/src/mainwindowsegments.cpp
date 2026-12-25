/**
 * @file
 * Source: Main Window: segments panel and segment actions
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
#include "display.h"
#include "fileio.h"
#include "guistate.h"
#include "progressdialog.h"
#include "rangehistogramscene.h"
#include "segment.h"
#include "undo.h"

#include <QApplication>
#include <QColorDialog>
#include <QInputDialog>
#include <QMutexLocker>
#include <QTextStream>
#include <QTime>

void MainWindow::on_SegmentsTreeWidget_pressed(QModelIndex index)
{
    Q_UNUSED(index);
    return; //not used
}

void MainWindow::on_SegmentsTreeWidget_doubleClicked(QModelIndex index)
{
    Q_UNUSED(index);
    return; //not used
}

void MainWindow::on_actionLock_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Lock segments"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr)
            if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Locked = true;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnlock_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Unlock segments"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Locked = false;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionActivate_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Activate segments"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Activated = true;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
    // As the double-click does: every slice shows the change, and so does the range histogram
    ResetFilesDirty();
    guiState().rangeScene()->Refresh();
    ShowImage(graphicsView);
    previewWidget3D->rebuildAll();
}

void MainWindow::on_actionDeactivate_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Deactivate segments"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Activated = false;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
    // As the double-click does: every slice shows the change, and so does the range histogram
    ResetFilesDirty();
    guiState().rangeScene()->Refresh();
    ShowImage(graphicsView);
    previewWidget3D->rebuildAll();
}

void MainWindow::on_SegmentMoveUp_pressed()
{
    CommandStep undoStep(this, QStringLiteral("Move segment up"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //Move selected segment up list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if ((segments[i]->widgetitem) != nullptr)
                if ((segments[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemAbove(segments[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if ((segments[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = segments[i]->widgetitem;
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                segments[i]->widgetitem = segments[j]->widgetitem;

                                segments[j]->ListOrder = temp;
                                segments[j]->widgetitem = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                segments[i]->widgetitem->setSelected(true);
                                segments[j]->widgetitem->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(segments[j]->widgetitem);
                                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                                RefreshOneSegmentItem(segments[j]->widgetitem, j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                RefreshSegmentsBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(false);
}

void MainWindow::on_SegmentMoveDown_pressed()
{
    CommandStep undoStep(this, QStringLiteral("Move segment down"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //Move selected segment down list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if ((segments[i]->widgetitem) != nullptr)
                if ((segments[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemBelow(segments[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if ((segments[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = segments[i]->widgetitem;
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                segments[i]->widgetitem = segments[j]->widgetitem;

                                segments[j]->ListOrder = temp;
                                segments[j]->widgetitem = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                segments[i]->widgetitem->setSelected(true);
                                segments[j]->widgetitem->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(segments[j]->widgetitem);
                                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                                RefreshOneSegmentItem(segments[j]->widgetitem, j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                RefreshSegmentsBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(false);
}

void MainWindow::on_actionCreate_new_segment_triggered()
{
    on_SegmentAdd_pressed();
}

void MainWindow::on_actionDelete_selected_segments_triggered()
{
    on_SegmentDelete_pressed();
}

/**
 * @brief MainWindow::RefreshOneSegmentItem
 * Refreshes the visual representation of a single segment item in the segments tree widget.
 * Updates the color swatch, activation state icon, and lock icon. Similar to RefreshOneMaskItem.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the segment in the Segments array
 */
void MainWindow::RefreshOneSegmentItem(QTreeWidgetItem *item, int i)
{
    const QList<Segment *> segments = requireProject()->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    /// Create color swatch for segment color
    QLabel *test = new ColourSwatchLabel(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));

    item->setText(0, " ");
    if (requireProject()->currentSegment() == i && requireProject()->currentRightSegment() != i) item->setText(0, "L");
    if (requireProject()->currentRightSegment() == i && requireProject()->currentSegment() != i) item->setText(0, "R");
    if (requireProject()->currentRightSegment() == i && requireProject()->currentSegment() == i) item->setText(0, "B");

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
 * @brief MainWindow::RefreshSegments
 * Completely refreshes the segments tree widget display. Rebuilds all segment items,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MainWindow::RefreshSegments()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    /// Guard against calls with no active dataset
    if (segmentCount <= 0 || segments.empty())
        return;

    QList <bool> selflags;
    m_rebuildingLists = true;

    /// Disable updates to prevent selection chaining event cascades
    SegmentsTreeWidget->setUpdatesEnabled(false);
    /// Record which items are currently selected
    for (int i = 0; i < segmentCount; i++)
    {
        bool sf = false;
        /// Skip if this segment entry is not initialized
        if (!segments[i])
            continue;
        if (segments[i]->widgetitem)
        {
            if ((segments[i]->widgetitem)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    SegmentsTreeWidget->clear();
    QTreeWidgetItem *item;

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


        item = new QTreeWidgetItem(strings);
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        SegmentsTreeWidget->addTopLevelItem(item);

        RefreshOneSegmentItem(item, i);
        //create colours, BG first



        segments[i]->widgetitem = item; //store pointer
        if (selflags[i])
        {
            item->setSelected(true);
        }

    }

    SegmentsTreeWidget->resizeColumnToContents(1);
    SegmentsTreeWidget->setUpdatesEnabled(true);

    m_rebuildingLists = false;
    on_SegmentsTreeWidget_itemSelectionChanged();

    guiState().rangeScene()->Refresh();
    return;
}

void MainWindow::RefreshSegmentsBoxes()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();

    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    SegBoxLeft->clear();
    SegBoxRight->clear();
    SegBoxRight->addItem("[Delete All]", -2);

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

        SegBoxLeft->addItem(segments[i]->Name, QVariant(i));
        SegBoxRight->addItem(segments[i]->Name, QVariant(i));
    }

    int found = SegBoxLeft->findData(requireProject()->currentSegment());
    if (found == -1) SegBoxLeft->setCurrentIndex(0);
    else SegBoxLeft->setCurrentIndex(found);

    found = SegBoxRight->findData(requireProject()->currentRightSegment());
    if (found == -1) SegBoxRight->setCurrentIndex(0);
    else SegBoxRight->setCurrentIndex(found);

    m_refillingBoxes = false;

}

void MainWindow::on_SegmentAdd_pressed()
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    //New Segment
    //Creates a new segment and adds it to the list
    //Will need to (a) Create segment structure and add it to segments
    //(b) redraw boxes and docker
    // (c) create files with appropriate indices - all with 0's for now
    if (QMessageBox::question(this, "Create Segments", "This will create a new segments and associated files - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
            != QMessageBox::Ok) return;

    // The cache is emptied and the slice reloaded from disk below: save this
    // slice's unsaved painting first, as segment delete does.
    WriteAllData(requireProject()->currentFile());

    // The files first (Escape stops their writing): the segment is added only once all exist
    {
        ProgressDialog cop;
        if (!cop.MakeNewSegFiles(requireProject()->segmentCount())) return;
    }

    QString s;
    QTextStream(&s) << "Segment " << requireProject()->segmentCount() + 1;
    Segment *m = new Segment(s);
    requireProject()->addSegment(m);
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
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    ClearCache();
    requireProject()->adjustSegmentCount(1);
    LoadAllData(requireProject()->currentFile());

    requireProject()->segments()[requireProject()->segmentCount() - 1]->widgetitem = item; //store pointer
    RefreshOneSegmentItem(item, requireProject()->segmentCount() - 1);
    RefreshSegments();
    RefreshSegmentsBoxes();
    ShowImage(graphicsView);
    cacheMutex.unlock();
    //no need to do a showimage - am creating these files empty
    //DumpSettings();
    ResetFilesDirty();
    m_mlInterface->ResetRFAndSample();
}

void MainWindow::on_SegmentDelete_pressed()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    WriteAllData(requireProject()->currentFile());
    QList <int> list;
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr)
            if ((segments[i]->widgetitem)->isSelected())
            {
                list.append(i);
            }
    }
    if (list.count() == segmentCount)
    {
        Message("Can't delete the last segment");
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
            QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
            ClearCache();
            ProgressDialog dialog;
            dialog.DeleteSegments(list);

            CleanseOutputObjects();
            RefreshSegments();
            RefreshCurves();
            RefreshSegmentsBoxes();
            InvalidateAllGreyCaches();
            LoadAllData(requireProject()->currentFile());
            ShowImage(graphicsView);
            ResetUndo();
            m_mlInterface->ResetRFAndSample();
        }
    }
    ResetFilesDirty();
}

void MainWindow::on_SegmentsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();

    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_SegmentsTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

    if (column != 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if ((segments[i]->widgetitem) == item)
                {
                    int o = requireProject()->currentRightSegment();
                    requireProject()->setCurrentRightSegment(i);
                    if (o >= 0) RefreshOneSegmentItem(segments[o]->widgetitem, o); //not if delete all!
                    RefreshOneSegmentItem(item, i);
                    RefreshSegmentsBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if ((segments[i]->widgetitem) == item)
                {
                    int o = requireProject()->currentSegment();
                    requireProject()->setCurrentSegment(i);
                    RefreshOneSegmentItem(item, i);
                    RefreshOneSegmentItem(segments[o]->widgetitem, o);
                    RefreshSegmentsBoxes();
                    SetUpGenerationToolbox(requireProject()->currentSegment());
                    ShowImage(graphicsView);
                }
            }
        }
    }
}

void MainWindow::on_SegmentsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    //invert a yes/no etc - code largely from masks version
    for (int i = 0; i < segmentCount; i++)
        if (item == segments[i]->widgetitem)   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Change segment"), QStringLiteral("Rename segment"), QStringLiteral("Recolour segment"),
                                                    QStringLiteral("Activate or deactivate segment"), QStringLiteral("Lock or unlock segment")
                                                   };
            CommandStep undoStep(this, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change segment"));
            if (column == 4)  segments[i]->Locked = !(segments[i]->Locked);
            if (column == 3)
            {
                segments[i]->Activated = !(segments[i]->Activated);
                ResetFilesDirty();
                guiState().rangeScene()->Refresh();
            }

            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, segments[i]->Name);

                if (temp != "") segments[i]->Name = temp;
                RefreshOutputObjects();
                RefreshCurves();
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

            RefreshOneSegmentItem(segments[i]->widgetitem, i);
            SegmentsTreeWidget->resizeColumnToContents(1);

            ShowImage(graphicsView);
            previewWidget3D->rebuildAll(); // colour is baked into texture
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_SegmentsTreeWidget_itemSelectionChanged()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    if (m_rebuildingLists) return; //do the underlining trick
    for (int i = 0; i < SegmentsTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t = SegmentsTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected()) f.setUnderline(true);
        else     f.setUnderline(false);
        t->setFont(1, f);
    }

    //if only one item selected, change the primary selection!

    if (SegmentsTreeWidget->selectedItems().count() == 1 && m_noSelectionUpdate == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if (segments[i]->widgetitem->isSelected())
            {
                int o = requireProject()->currentSegment();
                requireProject()->setCurrentSegment(i);
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                RefreshOneSegmentItem(segments[o]->widgetitem, o);
                RefreshSegmentsBoxes();
                SetUpGenerationToolbox(requireProject()->currentSegment());
                ShowImage(graphicsView);
                guiState().rangeScene()->Refresh();
            }
        }
    }
}
