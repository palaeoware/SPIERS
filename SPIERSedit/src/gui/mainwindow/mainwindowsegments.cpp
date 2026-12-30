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
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Lock segments"));
    const QList<Segment *> segments = project->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->locked = true;
        segmentsPanel->refreshSegment(i);
    }
}

void MainWindow::on_actionUnlock_selected_segments_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Unlock segments"));
    const QList<Segment *> segments = project->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->locked = false;
        segmentsPanel->refreshSegment(i);
    }
}

void MainWindow::on_actionActivate_selected_segments_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Activate segments"));
    const QList<Segment *> segments = project->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->activated = true;
        segmentsPanel->refreshSegment(i);
    }
    // As the double-click does: every slice shows the change, and so does the range histogram
    project->resetFilesDirty();
    guiState().rangeScene()->refresh();
    showImage(graphicsView);
    previewWidget3D->rebuildAll();
}

void MainWindow::on_actionDeactivate_selected_segments_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Deactivate segments"));
    const QList<Segment *> segments = project->segments();
    for (int i : segmentsPanel->selectedSegments())
    {
        segments[i]->activated = false;
        segmentsPanel->refreshSegment(i);
    }
    // As the double-click does: every slice shows the change, and so does the range histogram
    project->resetFilesDirty();
    guiState().rangeScene()->refresh();
    showImage(graphicsView);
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

