/**
 * @file
 * Source: Main Window: output objects panel, output settings and export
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

#include "project/curve.h"
#include "gui/mainwindow/mainwindow.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "processing/display.h"
#include "io/exportdxf.h"
#include "io/exportspv.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "undo/undo.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QSignalBlocker>
#include <QTextStream>
#include <QTime>
#include <QTimer>

void MainWindow::on_Slices_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set slices per mm"), true);
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setSlicePerMM(value);
    if (guiState().active())
        for (int i = 0; i < slices.fileCount; i++)
            SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}

void MainWindow::on_Pixels_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set pixels per mm"), true);
    requireProject()->setPixPerMM(value);
}

void MainWindow::on_Edge_Down_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set edge down"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewDown = value;
    });
}

void MainWindow::on_Edge_Left_MM_valueChanged(double value )
{
    CommandStep undoStep(this, QStringLiteral("Set edge left"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewLeft = value;
    });
}

void MainWindow::on_CheckMirror_toggled(bool checked)
{
    CommandStep undoStep(this, QStringLiteral("Mirror output"));
    ResetFilesDirty();
    requireProject()->updateOutputSettings([checked](ProjectOutputSettings &output)
    {
        output.mirroring = checked;
    });
}

void MainWindow::on_FirstFile_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set first output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.firstOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.firstOutputFile > output.lastOutputFile) LastFile->setValue(output.firstOutputFile + 1);
}

void MainWindow::on_LastFile_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set last output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.lastOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.lastOutputFile < output.firstOutputFile) FirstFile->setValue(output.lastOutputFile + 1);
}

void MainWindow::on_DownsampleXY_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set XY downsampling"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.xyDownsample = value;
    });
}

void MainWindow::on_DownsampleZ_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set Z downsampling"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.zDownsample = value;
    });
}

void MainWindow::on_PixelSensitivity_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set pixel sensitivity"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = value;
    });
}

void MainWindow::ApplyUndoOutputSettings(const UndoEvent &event, bool after)
{
    if (!event.StoredOutputSettings) return;
    const UndoOutputSettings &settings = after ? event.OutputSettingsAfter : event.OutputSettingsBefore;
    const UndoOutputSettings current = CurrentOutputSettings();
    if (settings == current) return;
    requireProject()->setSlicePerMM(settings.slicePerMM);
    requireProject()->setPixPerMM(settings.pixPerMM);
    requireProject()->updateDisplaySettings([&settings](ProjectDisplaySettings &display)
    {
        display.skewDown = settings.skewDown;
        display.skewLeft = settings.skewLeft;
    });
    requireProject()->updateOutputSettings([&settings](ProjectOutputSettings &output)
    {
        output.mirroring = settings.mirroring;
        output.firstOutputFile = settings.firstOutputFile;
        output.lastOutputFile = settings.lastOutputFile;
        output.xyDownsample = settings.xyDownsample;
        output.zDownsample = settings.zDownsample;
        output.pixelSensitivity = settings.pixelSensitivity;
    });
    {
        // The controls show the values; blocked, so they make no step and change nothing more
        const QSignalBlocker slicesBlocker(Slices_Per_MM);
        const QSignalBlocker pixelsBlocker(Pixels_Per_MM);
        const QSignalBlocker downBlocker(Edge_Down_MM);
        const QSignalBlocker leftBlocker(Edge_Left_MM);
        const QSignalBlocker mirrorBlocker(CheckMirror);
        const QSignalBlocker firstBlocker(FirstFile);
        const QSignalBlocker lastBlocker(LastFile);
        const QSignalBlocker xyBlocker(DownsampleXY);
        const QSignalBlocker zBlocker(DownsampleZ);
        const QSignalBlocker sensitivityBlocker(PixelSensitivity);
        Slices_Per_MM->setValue(settings.slicePerMM);
        Pixels_Per_MM->setValue(settings.pixPerMM);
        Edge_Down_MM->setValue(settings.skewDown);
        Edge_Left_MM->setValue(settings.skewLeft);
        CheckMirror->setChecked(settings.mirroring);
        FirstFile->setValue(settings.firstOutputFile + 1);
        LastFile->setValue(settings.lastOutputFile + 1);
        DownsampleXY->setValue(settings.xyDownsample);
        DownsampleZ->setValue(settings.zDownsample);
        PixelSensitivity->setValue(settings.pixelSensitivity);
    }
    // What the controls' own handlers do
    if (settings.slicePerMM != current.slicePerMM && guiState().active())
    {
        const ProjectSlices slices = requireProject()->slices();
        for (int i = 0; i < slices.fileCount; i++) SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
    }
    if (settings.mirroring != current.mirroring || settings.xyDownsample != current.xyDownsample || settings.zDownsample != current.zDownsample
            || settings.pixelSensitivity != current.pixelSensitivity)
    {
        ResetFilesDirty();
    }
}

void MainWindow::on_actionNew_Output_Object_triggered()
{
    outputObjectsPanel->on_OutputObjectNew_clicked();
}

void MainWindow::on_actionNew_Output_Object_Group_triggered()
{
    outputObjectsPanel->on_OutputObjectGroup_clicked();
}

void MainWindow::on_actionDelete_Output_Object_triggered()
{
    outputObjectsPanel->on_OutputObjectDelete_clicked();
}

void MainWindow::on_actionUngroup_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Ungroup output objects"));
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    //Ungroup command
    //For all selected objects:
    //QMessageBox::information(this,"","About to try ungrouping");
    bool flag = true;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (outputObjectsPanel->item(i)->isSelected())
        {
            if (outputObjects[i]->Parent != -1)
            {
                //QMessageBox::information(this,"","About to reparent");

                outputObjects[i]->Parent = outputObjects[outputObjects[i]->Parent]->Parent;
                //QMessageBox::information(this,"","reparented");
                flag = false;
            }
        }
    }
    //if (flag) QMessageBox::information(this,"","Flag is true"); else   QMessageBox::information(this,"","Flag is false");

    if (flag) Message ("No objects selected that can be removed from groups!");
    else
    {
        outputObjectsPanel->refresh();
        ResetFilesDirty();
    }
    //QMessageBox::information(this,"","returning");

}

void MainWindow::on_actionMove_item_to_Group_triggered()
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    int count = 0;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (outputObjectsPanel->item(i)->isSelected())
        {
            requireProject()->outputObjects()[i]->TempSelected = true;
            count++;
        }
        else  requireProject()->outputObjects()[i]->TempSelected = false;
        if (count != 0)
        {
            outputObjectsPanel->beginRegroupMode();
        }
    }
}

void MainWindow::CleanseOutputObjects()
{
    //need to go through all the lists and remove anything that's -1

    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (!(requireProject()->outputObjects()[i]->IsGroup))
        {
            QList <int> NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->ComponentMasks)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->ComponentMasks = NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->ComponentSegments)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->ComponentSegments = NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->CurveComponents)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->CurveComponents = NewList;

            if ((requireProject()->outputObjects()[i]->CurveComponents.count() +  requireProject()->outputObjects()[i]->ComponentSegments.count() +  requireProject()->outputObjects()[i]->ComponentMasks.count())
                    == 0)
            {
                //item now empty
                delete requireProject()->takeOutputObjectAt(i);
                i--;
                requireProject()->adjustOutputObjectsCount(-1);
            }
            else
            {
                if (requireProject()->outputObjects()[i]->ComponentMasks.count() == 0 || requireProject()->outputObjects()[i]->ComponentSegments.count() == 0)
                {
                    if (requireProject()->outputObjects()[i]->CurveComponents.count() == 0)
                    {
                        // if only one mask OR segment and no curves - can delete the whole object
                        delete requireProject()->takeOutputObjectAt(i);
                        i--;
                        requireProject()->adjustOutputObjectsCount(-1);
                    }
                    else     //there are curves - so delete the remaining seg/mask - just clear both lists - but leave object
                    {
                        requireProject()->outputObjects()[i]->ComponentMasks.clear();
                        requireProject()->outputObjects()[i]->ComponentSegments.clear();
                    }
                }
            }
        }
    }
    outputObjectsPanel->refresh();
}

void MainWindow::on_actionOutput_SPIERSview_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(0);
    else exp.Run(0);
}

void MainWindow::on_actionExport_SPIERSview_and_Launch_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(1);
    else exp.Run(1);
}

void MainWindow::on_actionView_in_SPIERSview_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(2);
    else exp.Run(2);
}

void MainWindow::on_actionExport_DXF_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    ExportDXF dialog(this);
    dialog.exec();
}

void MainWindow::on_actionMeasure_Volumes_triggered()
{
    ExportSPV exp;
    exp.MeasureVols();
}

void MainWindow::on_actionOutput_visible_image_set_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setCurrentFile(SliderPos->value());
    int SaveCurrentFile = requireProject()->currentFile();
    if (ExportingImages == true)
    {
        ExportingImages = false;
        return;
    }

    if (slices.fullFiles.length() == 0) return;
    //Get current dir
    int lastsep = qMax(slices.fullFiles.at(0).lastIndexOf("\\"), slices.fullFiles.at(0).lastIndexOf("/")); //this is last separator in path
    QString workingdir = slices.fullFiles.at(0).left(lastsep);

    QString targetdir = QFileDialog::getExistingDirectory(nullptr, "Select output directory", workingdir);

    //loop through all files

    ExportingImages = true;
    for (int i = 0; i < slices.fileCount; i++)
    {
        Moveimage(i + 1);
        int percentcomplete = (i * 100) / slices.fileCount;

        statusBar()->showMessage(QString("Exporting images... %1%. Select menu item again to abort.").arg(percentcomplete));
        qApp->processEvents();

        QString outstring;
        QTextStream out(&outstring);

        QString formattedi = QString::asprintf("%05i", i);
        out << targetdir << "/" << formattedi << ".png";
        SaveMainImage(outstring);

        if (ExportingImages == false) break;

    }
    SliderPos->setValue(SaveCurrentFile);
    statusBar()->showMessage("Done.");
}
