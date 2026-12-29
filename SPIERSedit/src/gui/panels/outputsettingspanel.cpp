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
    Slices_Per_MM->setValue(requireProject()->slicePerMM());
    Pixels_Per_MM->setValue(requireProject()->pixPerMM());
    Edge_Down_MM->setValue(requireProject()->displaySettings().skewDown);
    Edge_Left_MM->setValue(requireProject()->displaySettings().skewLeft);
    const int fileCount = requireProject()->slices().fileCount;
    FirstFile->setMaximum(fileCount);
    LastFile->setMaximum(fileCount);
    // Setting a spin box can change the settings (its slot), so each value is read just before
    FirstFile->setValue(requireProject()->outputSettings().firstOutputFile + 1);
    LastFile->setValue(requireProject()->outputSettings().lastOutputFile + 1);
    PixelSensitivity->setValue(requireProject()->outputSettings().pixelSensitivity);
    DownsampleZ->setValue(requireProject()->outputSettings().zDownsample);
    DownsampleXY->setValue(requireProject()->outputSettings().xyDownsample);
    CheckMirror->setChecked(requireProject()->outputSettings().mirroring);
}

void OutputSettingsPanel::showSettings(const UndoOutputSettings &settings)
{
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

void OutputSettingsPanel::on_Slices_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set slices per mm"), true);
    requireProject()->setSlicePerMM(value);
    if (guiState().active()) m_window->RefreshSliceSelectorLabels();
}

void OutputSettingsPanel::on_Pixels_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set pixels per mm"), true);
    requireProject()->setPixPerMM(value);
}

void OutputSettingsPanel::on_Edge_Down_MM_valueChanged(double value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set edge down"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewDown = value;
    });
}

void OutputSettingsPanel::on_Edge_Left_MM_valueChanged(double value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set edge left"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewLeft = value;
    });
}

void OutputSettingsPanel::on_CheckMirror_toggled(bool checked)
{
    CommandStep undoStep(m_window, QStringLiteral("Mirror output"));
    ResetFilesDirty(*requireProject());
    requireProject()->updateOutputSettings([checked](ProjectOutputSettings &output)
    {
        output.mirroring = checked;
    });
}

void OutputSettingsPanel::on_FirstFile_valueChanged(int value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set first output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.firstOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.firstOutputFile > output.lastOutputFile) LastFile->setValue(output.firstOutputFile + 1);
}

void OutputSettingsPanel::on_LastFile_valueChanged(int value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set last output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.lastOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.lastOutputFile < output.firstOutputFile) FirstFile->setValue(output.lastOutputFile + 1);
}

void OutputSettingsPanel::on_DownsampleXY_valueChanged(int value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set XY downsampling"), true);
    ResetFilesDirty(*requireProject());
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.xyDownsample = value;
    });
}

void OutputSettingsPanel::on_DownsampleZ_valueChanged(int value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set Z downsampling"), true);
    ResetFilesDirty(*requireProject());
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.zDownsample = value;
    });
}

void OutputSettingsPanel::on_PixelSensitivity_valueChanged(int value)
{
    CommandStep undoStep(m_window, QStringLiteral("Set pixel sensitivity"), true);
    ResetFilesDirty(*requireProject());
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = value;
    });
}
