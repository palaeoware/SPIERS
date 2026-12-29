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
#include "gui/mainwindow/commandstep.h"
#include "gui/mainwindow/mainwindow.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "gui/dialogs/exportdxfdialog.h"
#include "gui/dialogs/exportspvdialog.h"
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
#include <QTextStream>
#include <QTime>
#include <QTimer>

void MainWindow::ApplyUndoOutputSettings(const UndoEvent &event, bool after)
{
    if (!event.StoredOutputSettings) return;
    const UndoOutputSettings &settings = after ? event.OutputSettingsAfter : event.OutputSettingsBefore;
    const UndoOutputSettings current = CurrentOutputSettings(*requireProject());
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
    outputSettingsPanel->showSettings(settings); // blocked: no step, nothing more changes
    // What the controls' own handlers do
    if (settings.slicePerMM != current.slicePerMM && guiState().active())
    {
        RefreshSliceSelectorLabels();
    }
    if (settings.mirroring != current.mirroring || settings.xyDownsample != current.xyDownsample || settings.zDownsample != current.zDownsample
            || settings.pixelSensitivity != current.pixelSensitivity)
    {
        ResetFilesDirty(*requireProject());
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
        ResetFilesDirty(*requireProject());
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
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(*requireProject(), 0);
    else exp.Run(*requireProject(), 0);
}

void MainWindow::on_actionExport_SPIERSview_and_Launch_triggered()
{
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(*requireProject(), 1);
    else exp.Run(*requireProject(), 1);
}

void MainWindow::on_actionView_in_SPIERSview_triggered()
{
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(*requireProject(), 2);
    else exp.Run(*requireProject(), 2);
}

void MainWindow::on_actionExport_DXF_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    ExportDXFDialog dialog(this);
    dialog.exec();
}

void MainWindow::on_actionMeasure_Volumes_triggered()
{
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    exp.MeasureVols(*requireProject());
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
