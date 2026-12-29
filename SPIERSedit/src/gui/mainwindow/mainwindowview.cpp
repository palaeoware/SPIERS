/**
 * @file
 * Source: Main Window: slice navigation, zoom and display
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
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "io/slices/slicefiles.h"
#include "app/guistate.h"
#include "project/segment.h"
#include "gui/views/slicescene.h"
#include "undo/undo.h"

void MainWindow::q_pressed()
{
    ZoomSlider->setValue(ZoomSlider->value() + 20);
}

void MainWindow::a_pressed()
{
    ZoomSlider->setValue(ZoomSlider->value() - 20);
}

void MainWindow::right_pressed()
{
    const ProjectPtr project = requireProject();
    SliderPos->setValue(project->currentFile() + 2);
}

void MainWindow::left_pressed()
{
    const ProjectPtr project = requireProject();
    SliderPos->setValue(project->currentFile());
}

void MainWindow:: MouseZoom(int delta)
{
    const ProjectPtr project = requireProject();
    if ( QGuiApplication::keyboardModifiers() == Qt::CTRL)
    {
        QList<QListWidgetItem *> selected = SliceSelectorList->selectedItems();
        int selectedRow = SliceSelectorList->row(selected[0]);
        int newRow = selectedRow - (delta / 10);
        if (newRow < 0) newRow = 0;
        if (newRow > SliceSelectorList->count() - 1) newRow = SliceSelectorList->count() - 1;
        SliceSelectorList->setCurrentRow(newRow, QItemSelectionModel::ClearAndSelect);
    }
    else if (QGuiApplication::keyboardModifiers() == Qt::SHIFT)
    {
        project->setCurrentFile(project->currentFile() + delta / 10);
        SliderPos->setValue(project->currentFile());
    }
    else ZoomSlider->setValue(ZoomSlider->value() + delta / 5);
}

void MainWindow::SetMasksFlag()
{
    const ProjectPtr project = requireProject();
    const bool show = actionShowMasks->isChecked();
    project->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showMasks = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::SetSegsFlag()
{
    const ProjectPtr project = requireProject();
    const bool show = actionShowSegs->isChecked();
    project->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showSegments = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::Zoom_Slider_Changed(int zoom)
//Zoom slider changed - convert to real zoom, set zoom box
{
    const ProjectPtr project = requireProject();
    if (DontRedoZoom) return;
    const double newZoom = (pow(10.0, (static_cast<double>(zoom)) / 500 + 1)) / 100;
    project->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
    {
        display.zoom = newZoom;
    });
    DontRedoZoom = true;
    ZoomSpinBox->setValue(static_cast<int>(newZoom * 100));
    DontRedoZoom = false;
    ShowImage(graphicsView);
}

void MainWindow::on_ZoomSpinBox_valueChanged(int zoom)
{
    const ProjectPtr project = requireProject();
    if (DontRedoZoom) return;
    //handle converting the slider to the value typed
    double t = log10(static_cast<double>(zoom));
    int slider = static_cast<int>((t - 1.00) * 500.00);
    const double newZoom = zoom / 100.0; //a percentage, not whole multiples
    project->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
    {
        display.zoom = newZoom;
    });
    DontRedoZoom = true;
    ZoomSpinBox->setValue(static_cast<int>(newZoom * 100.00));
    ZoomSlider->setValue(slider);
    DontRedoZoom = false;
    ShowImage(graphicsView);
}

void MainWindow::TransToggled()
{
    const ProjectPtr project = requireProject();
    // if it's not full - make it full, save last value. OTHERWISE - revert to last value
    project->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        if (display.transparency < 15)
        {
            display.lastTransparency = display.transparency;
            display.transparency = 15;
        }
        else display.transparency = display.lastTransparency;
    });
    mainToolboxPanel->TransSlider->setValue(project->displaySettings().transparency);
}

void MainWindow::ThresholdFlag()
{
    const ProjectPtr project = requireProject();
    const bool show = actionThreshold->isChecked();
    project->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showThreshold = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::on_actionThreshold_triggered()
{

}

void MainWindow::on_actionCycle_Bright_Segment_Mask_triggered()
{
    const ProjectPtr project = requireProject();
    if (actionBright->isChecked())
    {
        actionSegment->setChecked(true);
        project->setCurrentMode(EditMode::Segment);
        ShowImage(graphicsView);
        return;
    }
    if (actionSegment->isChecked())
    {
        actionMask->setChecked(true);
        project->setCurrentMode(EditMode::Mask);
        ShowImage(graphicsView);
        return;
    }

    if (actionMask->isChecked())
    {
        actionBright->setChecked(true);
        project->setCurrentMode(EditMode::Brighten);
        ShowImage(graphicsView);
        return;
    }

}

void MainWindow::on_action1_x_1_triggered()
{

}

QList<int> MainWindow::selectedSlices() const
{
    QList<int> selected;
    for (int i = 0; i < SliceSelectorList->count(); i++)
    {
        if (SliceSelectorList->item(i)->isSelected())
        {
            selected.append(i);
        }
    }
    return selected;
}

void MainWindow::RefreshSliceSelectorLabels()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    for (int i = 0; i < slices.fileCount; i++)
        SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}

QString MainWindow::TextForSliceSelectorBox(int i)
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    //qDebug()<<"in TTFSSB";
    int chars = 1;
    if (slices.files.count() > 9) chars = 2;
    if (slices.files.count() > 99) chars = 3;
    if (slices.files.count() > 999) chars = 4;
    if (slices.files.count() > 9999) chars = 5;
    if (slices.files.count() > 99999) chars = 6;


    //qDebug()<<"in TTFSSB1"<<i;
    QString Fname = slices.files.at(i);

    //qDebug()<<"TTFSSB-"<<Fname;
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path

    QString sfname = Fname.mid(lastsep + 1);

    QString s = QString ("%1").arg(i + 1, chars, 10, QChar('0'));

    QString pos = QString ("%1").arg(static_cast<double>(slices.stretches[i]) * (1. / project->slicePerMM()), 0, 'f', 3);

    if (project->displaySettings().showSlicePosition)  s += " - " + pos + "mm";
    else s += " (" + sfname + ")";


    //qDebug()<<"out TTFSSB";
    return s;
}

//Slice selector underlining
void MainWindow::on_SliceSelectorList_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    //do the underlining trick
    if (SliceSelectorList->count() == slices.fileCount) //if not it's just been cleared - avoids crash on reload!
        for (int i = 0; i < slices.fileCount; i++)
        {
            QListWidgetItem *t =    SliceSelectorList->item(i);
            QFont f = t->font();
            if (t->isSelected())    f.setUnderline(true);
            else  f.setUnderline(false);
            t->setFont(f);
        }
}

void MainWindow::on_PosSpinBox_valueChanged(int val)
{
    SliderPos->setValue(val);
}

void MainWindow::Moveimage(int imageno)
//scroll bar moved - change the current image
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    const ProjectSlices slices = project->slices();

    if (!guiState().active()) return;
    if (project->currentFile() == imageno - 1) return; //can happen if moved by direct call to Moved_Image

    // A 3D brush stroke belongs to the slice it was drawn on: apply it before leaving
    if (guiState().threeDStrokeActive() && guiState().scene()) guiState().scene()->finishThreeDStroke();

    PosSpinBox->setValue(imageno);
    saveChangedSliceData(*project, project->currentFile());  //store before we move
    UndoTimer(); //write if any changes

    const bool storeUndo = !project->undoHistory().storingSuppressed(); //is Undo or Redo moving the slice? if not..
    if (storeUndo)
        StoreUndoEvent(*project, new UndoEvent(*project, project->currentFile(), imageno - 1)); //add the move event to undo list - store move FROM not to!
    project->setCurrentFile(imageno - 1);
    loadSliceData(*project, -10000 + project->currentFile());
    CaptureUndoBaseline(*project); //the new slice as loaded: the undo steps made here keep their changes from it
    if (previewWidget3D->isShowingPositionIndicator())
        previewWidget3D->update();

    //set my 'blank' starting point for undo
    if (storeUndo)
    {
        project->setMasksUndoDirty(true);
        project->setLocksUndoDirty(true);
        project->setCurvesUndoDirty(true);
        for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;

        UndoEvent *arrived = new UndoEvent(*project, -1, -1);
        arrived->Description = QStringLiteral("Go to slice %1").arg(imageno);
        StoreUndoEvent(*project, arrived);
        project->undoHistory().clearRedo(); //wipe the redo
        if (project->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
        else actionRedo->setEnabled(false);
    }

    ShowImage(graphicsView);

    setWindowTitle("SPIERSEdit - " + project->settingsFileName() + " - " + slices.files[project->currentFile()]);
    SliceSelectorList->clearSelection();
    SliceSelectorList->item(project->currentFile())->setSelected(true);
    SliceSelectorList->scrollToItem(SliceSelectorList->item(project->currentFile())); //make sure selected is visible

    graphicsView->viewport()->repaint();

    if (this->actionGrey_out_curves_not_no_current_slice->isChecked()) curvesPanel->refresh();
}

void MainWindow::on_actionShow_position_slice_selector_toggled(bool tog)
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    Q_UNUSED(tog);
    const bool show = actionShow_position_slice_selector->isChecked();
    project->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showSlicePosition = show;
    });
    for (int i = 0; i < slices.fileCount; i++)
        SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}

/**
 * @brief MainWindow::wheelEvent
 * Handles mouse wheel events for zooming the image view.
 * Each wheel tick increments/decrements the zoom slider.
 * @param event  The wheel event
 */
void MainWindow::wheelEvent(QWheelEvent *event)
{
    ZoomSlider->setValue(ZoomSlider->value() + event->angleDelta().y() / 12);
    event->ignore();
}
