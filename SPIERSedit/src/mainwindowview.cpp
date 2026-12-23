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

#include "mainwindow.h"
#include "../../SPIERScommon/src/colourswatchlabel.h"
#include "../../SPIERScommon/src/crashdetector.h"
#include "../../SPIERScommon/src/customstyletheme.h"
#include "../../SPIERScommon/src/netmodule.h"
#include "aboutdialog.h"
#include "appsettings.h"
#include "beamhardening.h"
#include "contrastdialog.h"
#include "curveresizedialog.h"
#include "curves.h"
#include "deletemaskdialog.h"
#include "display.h"
#include "distributesegmentsdialog.h"
#include "exportdxf.h"
#include "exportspv.h"
#include "fileio.h"
#include "generatetestdata.h"
#include "globals.h"
#include "guistate.h"
#include "histogramview.h"
#include "keysafespinbox.h"
#include "mlfeaturepresets.h"
#include "mlinterface.h"
#include "moredialog.h"
#include "newprojectdialog.h"
#include "paintbrush.h"
#include "previewwidget.h"
#include "progressdialog.h"
#include "projectmanager.h"
#include "qactiongroup.h"
#include "rangehistogramscene.h"
#include "rangehistogramview.h"
#include "resampledialog.h"
#include "selectsegmentdialog.h"
#include "settingsdialog.h"
#include "slicespacingdialog.h"
#include "slicewriter.h"
#include "undo.h"

#include <math.h>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QMutexLocker>
#include <QPainter>
#include <QPaintEvent>
#include <QPicture>
#include <QShortcut>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTextStream>
#include <QTime>
#include <QTimer>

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
    SliderPos->setValue(requireProject()->currentFile() + 2);
}

void MainWindow::left_pressed()
{
    SliderPos->setValue(requireProject()->currentFile());
}

void MainWindow:: MouseZoom(int delta)
{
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
        requireProject()->setCurrentFile(requireProject()->currentFile() + delta / 10);
        SliderPos->setValue(requireProject()->currentFile());
    }
    else ZoomSlider->setValue(ZoomSlider->value() + delta / 5);
}

void MainWindow::SetMasksFlag()
{
    const bool show = actionShowMasks->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showMasks = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::SetSegsFlag()
{
    const bool show = actionShowSegs->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showSegments = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::Zoom_Slider_Changed(int zoom)
//Zoom slider changed - convert to real zoom, set zoom box
{
    if (DontRedoZoom) return;
    const double newZoom = (pow(10.0, (static_cast<double>(zoom)) / 500 + 1)) / 100;
    requireProject()->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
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
    if (DontRedoZoom) return;
    //handle converting the slider to the value typed
    double t = log10(static_cast<double>(zoom));
    int slider = static_cast<int>((t - 1.00) * 500.00);
    const double newZoom = zoom / 100.0; //a percentage, not whole multiples
    requireProject()->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
    {
        display.zoom = newZoom;
    });
    DontRedoZoom = true;
    ZoomSpinBox->setValue(static_cast<int>(newZoom * 100.00));
    ZoomSlider->setValue(slider);
    DontRedoZoom = false;
    ShowImage(graphicsView);
}

void MainWindow::Trans_Changed(int trans)
//Transparency setting changed - store it in the project
{
    requireProject()->updateDisplaySettings([trans](ProjectDisplaySettings &display)
    {
        display.transparency = trans;
    });
    ShowImage(graphicsView);
}

void MainWindow::Min_Changed(int val)
//Min/max slider handlers
{
    requireProject()->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMin = val;
    });
    if (MaxSlider->value() < (val))
    {
        MaxSlider->setValue(val);
        MaxSlider->update();
    }
    ShowImage(graphicsView);
}

void MainWindow::Max_Changed(int val)
//Min/max slider handlers
{
    requireProject()->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMax = val;
    });
    if (MinSlider->value() > val)
    {
        MinSlider->setValue(val);
        MinSlider->update();
    }
    ShowImage(graphicsView);
}

void MainWindow::TransToggled()
{
    // if it's not full - make it full, save last value. OTHERWISE - revert to last value
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        if (display.transparency < 15)
        {
            display.lastTransparency = display.transparency;
            display.transparency = 15;
        }
        else display.transparency = display.lastTransparency;
    });
    TransSlider->setValue(requireProject()->displaySettings().transparency);
}

void MainWindow::ThresholdFlag()
{
    const bool show = actionThreshold->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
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
    if (actionBright->isChecked())
    {
        actionSegment->setChecked(true);
        requireProject()->setCurrentMode(4);
        ShowImage(graphicsView);
        return;
    }
    if (actionSegment->isChecked())
    {
        actionMask->setChecked(true);
        requireProject()->setCurrentMode(1);
        ShowImage(graphicsView);
        return;
    }

    if (actionMask->isChecked())
    {
        actionBright->setChecked(true);
        requireProject()->setCurrentMode(0);
        ShowImage(graphicsView);
        return;
    }

}

void MainWindow::on_action1_x_1_triggered()
{

}

QString MainWindow::TextForSliceSelectorBox(int i)
{
    const ProjectSlices slices = requireProject()->slices();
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

    QString pos = QString ("%1").arg(static_cast<double>(slices.stretches[i]) * (1. / requireProject()->slicePerMM()), 0, 'f', 3);

    if (requireProject()->displaySettings().showSlicePosition)  s += " - " + pos + "mm";
    else s += " (" + sfname + ")";


    //qDebug()<<"out TTFSSB";
    return s;
}

//Slice selector underlining
void MainWindow::on_SliceSelectorList_itemSelectionChanged()
{
    const ProjectSlices slices = requireProject()->slices();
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
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();

    if (!guiState().active()) return;
    if (requireProject()->currentFile() == imageno - 1) return; //can happen if moved by direct call to Moved_Image

    PosSpinBox->setValue(imageno);
    WriteAllData(requireProject()->currentFile());  //store before we move
    UndoTimer(); //write if any changes

    const bool storeUndo = !requireProject()->undoHistory().storingSuppressed(); //is Undo or Redo moving the slice? if not..
    if (storeUndo)
        StoreUndoEvent(new UndoEvent(requireProject()->currentFile(), imageno - 1)); //add the move event to undo list - store move FROM not to!
    requireProject()->setCurrentFile(imageno - 1);
    LoadAllData(-10000 + requireProject()->currentFile());
    if (previewWidget3D->isShowingPositionIndicator())
        previewWidget3D->update();

    //set my 'blank' starting point for undo
    if (storeUndo)
    {
        requireProject()->setMasksUndoDirty(true);
        requireProject()->setLocksUndoDirty(true);
        requireProject()->setCurvesUndoDirty(true);
        for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;

        StoreUndoEvent(new UndoEvent(-1, -1));
        requireProject()->undoHistory().clearRedo(); //wipe the redo
        if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
        else actionRedo->setEnabled(false);
    }

    ShowImage(graphicsView);

    setWindowTitle("SPIERSEdit - " + requireProject()->settingsFileName() + " - " + slices.files[requireProject()->currentFile()]);
    SliceSelectorList->clearSelection();
    SliceSelectorList->item(requireProject()->currentFile())->setSelected(true);
    SliceSelectorList->scrollToItem(SliceSelectorList->item(requireProject()->currentFile())); //make sure selected is visible

    graphicsView->viewport()->repaint();

    if (this->actionGrey_out_curves_not_no_current_slice->isChecked()) RefreshCurves();
}

void MainWindow::on_actionShow_position_slice_selector_toggled(bool tog)
{
    const ProjectSlices slices = requireProject()->slices();
    Q_UNUSED(tog);
    const bool show = actionShow_position_slice_selector->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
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
