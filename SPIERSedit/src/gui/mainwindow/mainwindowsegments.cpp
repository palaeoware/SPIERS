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

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/commandstep.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "io/fileio.h"
#include "app/guistate.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "gui/panels/segmentspanel.h"
#include "undo/undo.h"

#include <QApplication>
#include <QColorDialog>
#include <QInputDialog>
#include <QMutexLocker>
#include <QTextStream>
#include <QTime>

void MainWindow::on_actionLock_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Lock segments"));
    const QList<Segment *> segments = requireProject()->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->Locked = true;
        segmentsPanel->refreshSegment(i);
    }
}

void MainWindow::on_actionUnlock_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Unlock segments"));
    const QList<Segment *> segments = requireProject()->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->Locked = false;
        segmentsPanel->refreshSegment(i);
    }
}

void MainWindow::on_actionActivate_selected_segments_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Activate segments"));
    const QList<Segment *> segments = requireProject()->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->Activated = true;
        segmentsPanel->refreshSegment(i);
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
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->Activated = false;
        segmentsPanel->refreshSegment(i);
    }
    // As the double-click does: every slice shows the change, and so does the range histogram
    ResetFilesDirty();
    guiState().rangeScene()->Refresh();
    ShowImage(graphicsView);
    previewWidget3D->rebuildAll();
}

void MainWindow::on_actionCreate_new_segment_triggered()
{
    segmentsPanel->on_SegmentAdd_pressed();
}

void MainWindow::on_actionDelete_selected_segments_triggered()
{
    segmentsPanel->on_SegmentDelete_pressed();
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

