/**
 * @file
 * Source: The Output panel's Settings tab: scale, edges, output slices and downsampling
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

#include "gui/panels/outputsettingspanel.h"
#include "gui/mainwindow/commandstep.h"
#include "app/globals.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/projectmanager.h"
#include "undo/undo.h"

#include <QSignalBlocker>

OutputSettingsPanel::OutputSettingsPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);
}

void OutputSettingsPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

void OutputSettingsPanel::showProjectSettings()
{
    const ProjectPtr project = requireProject();
    slicesPerMM->setValue(project->slicePerMM());
    pixelsPerMM->setValue(project->pixPerMM());
    edgeDownMM->setValue(project->displaySettings().skewDown);
    edgeLeftMM->setValue(project->displaySettings().skewLeft);
    const int fileCount = project->slices().fileCount;
    firstFile->setMaximum(fileCount);
    lastFile->setMaximum(fileCount);
    // Setting a spin box can change the settings (its slot), so each value is read just before
    firstFile->setValue(project->outputSettings().firstOutputFile + 1);
    lastFile->setValue(project->outputSettings().lastOutputFile + 1);
    pixelSensitivity->setValue(project->outputSettings().pixelSensitivity);
    downsampleZ->setValue(project->outputSettings().zDownsample);
    downsampleXY->setValue(project->outputSettings().xyDownsample);
    checkMirror->setChecked(project->outputSettings().mirroring);
}

void OutputSettingsPanel::showSettings(const UndoOutputSettings &settings)
{
    const QSignalBlocker slicesBlocker(slicesPerMM);
    const QSignalBlocker pixelsBlocker(pixelsPerMM);
    const QSignalBlocker downBlocker(edgeDownMM);
    const QSignalBlocker leftBlocker(edgeLeftMM);
    const QSignalBlocker mirrorBlocker(checkMirror);
    const QSignalBlocker firstBlocker(firstFile);
    const QSignalBlocker lastBlocker(lastFile);
    const QSignalBlocker xyBlocker(downsampleXY);
    const QSignalBlocker zBlocker(downsampleZ);
    const QSignalBlocker sensitivityBlocker(pixelSensitivity);
    slicesPerMM->setValue(settings.slicePerMM);
    pixelsPerMM->setValue(settings.pixPerMM);
    edgeDownMM->setValue(settings.skewDown);
    edgeLeftMM->setValue(settings.skewLeft);
    checkMirror->setChecked(settings.mirroring);
    firstFile->setValue(settings.firstOutputFile + 1);
    lastFile->setValue(settings.lastOutputFile + 1);
    downsampleXY->setValue(settings.xyDownsample);
    downsampleZ->setValue(settings.zDownsample);
    pixelSensitivity->setValue(settings.pixelSensitivity);
}

void OutputSettingsPanel::on_slicesPerMM_valueChanged(double value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set slices per mm"), true);
    project->setSlicePerMM(value);
    if (guiState().active()) m_window->refreshSliceSelectorLabels();
}

void OutputSettingsPanel::on_pixelsPerMM_valueChanged(double value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set pixels per mm"), true);
    project->setPixPerMM(value);
}

void OutputSettingsPanel::on_edgeDownMM_valueChanged(double value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set edge down"), true);
    project->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewDown = value;
    });
}

void OutputSettingsPanel::on_edgeLeftMM_valueChanged(double value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set edge left"), true);
    project->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewLeft = value;
    });
}

void OutputSettingsPanel::on_checkMirror_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Mirror output"));
    project->resetFilesDirty();
    project->updateOutputSettings([checked](ProjectOutputSettings &output)
    {
        output.mirroring = checked;
    });
}

void OutputSettingsPanel::on_firstFile_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set first output slice"), true);
    project->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.firstOutputFile = value - 1;
    });
    const ProjectOutputSettings output = project->outputSettings();
    if (output.firstOutputFile > output.lastOutputFile) lastFile->setValue(output.firstOutputFile + 1);
}

void OutputSettingsPanel::on_lastFile_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set last output slice"), true);
    project->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.lastOutputFile = value - 1;
    });
    const ProjectOutputSettings output = project->outputSettings();
    if (output.lastOutputFile < output.firstOutputFile) firstFile->setValue(output.lastOutputFile + 1);
}

void OutputSettingsPanel::on_downsampleXY_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set XY downsampling"), true);
    project->resetFilesDirty();
    project->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.xyDownsample = value;
    });
}

void OutputSettingsPanel::on_downsampleZ_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set Z downsampling"), true);
    project->resetFilesDirty();
    project->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.zDownsample = value;
    });
}

void OutputSettingsPanel::on_pixelSensitivity_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set pixel sensitivity"), true);
    project->resetFilesDirty();
    project->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = value;
    });
}
