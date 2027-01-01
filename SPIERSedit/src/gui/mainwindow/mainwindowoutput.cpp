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
#include "gui/mainwindow/livelink.h"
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
#include <QScopeGuard>
#include <QTextStream>
#include <QTime>
#include <QTimer>

void MainWindow::applyUndoOutputSettings(const UndoEvent &event, bool after)
{
    const ProjectPtr project = requireProject();
    if (!event.storedOutputSettings) return;
    const UndoOutputSettings &settings = after ? event.outputSettingsAfter : event.outputSettingsBefore;
    const UndoOutputSettings current = currentOutputSettings(*project);
    if (settings == current) return;
    project->setSlicePerMM(settings.slicePerMM);
    project->setPixPerMM(settings.pixPerMM);
    project->updateDisplaySettings([&settings](ProjectDisplaySettings &display)
    {
        display.skewDown = settings.skewDown;
        display.skewLeft = settings.skewLeft;
    });
    project->updateOutputSettings([&settings](ProjectOutputSettings &output)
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
        refreshSliceSelectorLabels();
    }
    if (settings.mirroring != current.mirroring || settings.xyDownsample != current.xyDownsample || settings.zDownsample != current.zDownsample
            || settings.pixelSensitivity != current.pixelSensitivity)
    {
        project->resetFilesDirty();
    }
}

void MainWindow::on_actionNewOutputObject_triggered()
{
    outputObjectsPanel->on_outputObjectNew_clicked();
}

void MainWindow::on_actionNewOutputObjectGroup_triggered()
{
    outputObjectsPanel->on_outputObjectGroup_clicked();
}

void MainWindow::on_actionDeleteOutputObject_triggered()
{
    outputObjectsPanel->on_outputObjectDelete_clicked();
}

void MainWindow::on_actionUngroup_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Ungroup output objects"));
    const QList<OutputObject *> outputObjects = project->outputObjects();
    const int outputObjectsCount = project->outputObjectsCount();
    //Ungroup command
    //For all selected objects:
    bool flag = true;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (outputObjectsPanel->item(i)->isSelected())
        {
            if (outputObjects[i]->parent != -1)
            {

                outputObjects[i]->parent = outputObjects[outputObjects[i]->parent]->parent;
                flag = false;
            }
        }
    }

    if (flag) showMessageBox ("No objects selected that can be removed from groups!");
    else
    {
        outputObjectsPanel->refresh();
        project->resetFilesDirty();
    }

}

void MainWindow::on_actionMoveItemToGroup_triggered()
{
    const ProjectPtr project = requireProject();
    const int outputObjectsCount = project->outputObjectsCount();
    int count = 0;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (outputObjectsPanel->item(i)->isSelected())
        {
            project->outputObjects()[i]->tempSelected = true;
            count++;
        }
        else  project->outputObjects()[i]->tempSelected = false;
        if (count != 0)
        {
            outputObjectsPanel->beginRegroupMode();
        }
    }
}

void MainWindow::cleanseOutputObjects()
{
    const ProjectPtr project = requireProject();
    //need to go through all the lists and remove anything that's -1

    for (int i = 0; i < project->outputObjectsCount(); i++)
    {
        if (!(project->outputObjects()[i]->isGroup))
        {
            QList <int> newList;

            newList.clear();
            foreach (int v, project->outputObjects()[i]->componentMasks)
            {
                if (v != -1) if (newList.indexOf(v) == -1) //if not already there
                        newList.append(v);
            }
            project->outputObjects()[i]->componentMasks = newList;

            newList.clear();
            foreach (int v, project->outputObjects()[i]->componentSegments)
            {
                if (v != -1) if (newList.indexOf(v) == -1) //if not already there
                        newList.append(v);
            }
            project->outputObjects()[i]->componentSegments = newList;

            newList.clear();
            foreach (int v, project->outputObjects()[i]->curveComponents)
            {
                if (v != -1) if (newList.indexOf(v) == -1) //if not already there
                        newList.append(v);
            }
            project->outputObjects()[i]->curveComponents = newList;

            if ((project->outputObjects()[i]->curveComponents.count() +  project->outputObjects()[i]->componentSegments.count() +  project->outputObjects()[i]->componentMasks.count())
                    == 0)
            {
                //item now empty
                delete project->takeOutputObjectAt(i);
                i--;
                project->adjustOutputObjectsCount(-1);
            }
            else
            {
                if (project->outputObjects()[i]->componentMasks.count() == 0 || project->outputObjects()[i]->componentSegments.count() == 0)
                {
                    if (project->outputObjects()[i]->curveComponents.count() == 0)
                    {
                        // if only one mask OR segment and no curves - can delete the whole object
                        delete project->takeOutputObjectAt(i);
                        i--;
                        project->adjustOutputObjectsCount(-1);
                    }
                    else     //there are curves - so delete the remaining seg/mask - just clear both lists - but leave object
                    {
                        project->outputObjects()[i]->componentMasks.clear();
                        project->outputObjects()[i]->componentSegments.clear();
                    }
                }
            }
        }
    }
    outputObjectsPanel->refresh();
}

void MainWindow::on_actionOutputSPIERSview_triggered()
{
    const ProjectPtr project = requireProject();
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    if (actionUseOldExportingCode->isChecked()) exp.runLegacy(*project, 0);
    else exp.run(*project, 0);
}

void MainWindow::on_actionExportSPIERSviewAndLaunch_triggered()
{
    const ProjectPtr project = requireProject();
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    if (actionUseOldExportingCode->isChecked()) exp.runLegacy(*project, 1);
    else exp.run(*project, 1);
}

void MainWindow::on_actionViewInSPIERSview_triggered()
{
    if (actionUseOldExportingCode->isChecked())
    {
        ExportSPVDialog dialog;
        ExportSPV exp(dialog);
        exp.runLegacy(*requireProject(), 2);
        return;
    }
    m_liveLink->view();
}

LiveLink *MainWindow::liveLink() const
{
    return m_liveLink;
}

void MainWindow::on_actionExportDXF_triggered()
{
    const ProjectPtr project = requireProject();
    // Reads the whole stack: queued writes first
    project->sliceWriter().flush();
    ExportDXFDialog dialog(this);
    dialog.exec();
}

void MainWindow::on_actionMeasureVolumes_triggered()
{
    const ProjectPtr project = requireProject();
    ExportSPVDialog dialog;
    ExportSPV exp(dialog);
    exp.measureVols(*project);
}

void MainWindow::on_actionOutputVisibleImageSet_triggered()
{
    const ProjectPtr project = requireProject();
    // Reads the whole stack: queued writes first
    project->sliceWriter().flush();
    const ProjectSlices slices = project->slices();
    project->setCurrentFile(sliderPos->value());
    int saveCurrentFile = project->currentFile();
    if (exportingImages == true)
    {
        exportingImages = false;
        return;
    }

    if (slices.fullFiles.length() == 0) return;
    //Get current dir
    int lastsep = qMax(slices.fullFiles.at(0).lastIndexOf("\\"), slices.fullFiles.at(0).lastIndexOf("/")); //this is last separator in path
    QString workingdir = slices.fullFiles.at(0).left(lastsep);

    QString targetdir = QFileDialog::getExistingDirectory(nullptr, "Select output directory", workingdir);

    //loop through all files

    exportingImages = true;
    // The window stays usable (choosing this again cancels), but replacing the project would leave this loop on the old one
    blockProjectReplacement(true);
    auto unblock = qScopeGuard([this]()
    {
        blockProjectReplacement(false);
    });
    for (int i = 0; i < slices.fileCount; i++)
    {
        moveImage(i + 1);
        int percentcomplete = (i * 100) / slices.fileCount;

        statusBar()->showMessage(QString("Exporting images... %1%. Select menu item again to abort.").arg(percentcomplete));
        qApp->processEvents();

        QString outstring;
        QTextStream out(&outstring);

        QString formattedi = QString::asprintf("%05i", i);
        out << targetdir << "/" << formattedi << ".png";
        saveMainImage(outstring);

        if (exportingImages == false) break;

    }
    sliderPos->setValue(saveCurrentFile);
    statusBar()->showMessage("Done.");
}
