/**
 * @file
 * Header: The Output panel's Settings tab: scale, edges, output slices and downsampling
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

#ifndef OUTPUTSETTINGSPANEL_H
#define OUTPUTSETTINGSPANEL_H

#include "ui_outputsettingspanel.h"

#include <QWidget>

class MainWindow;
struct UndoOutputSettings;

/**
 *
 * The Settings tab of the Output panel: slices and pixels per mm, the left
 * and down edges, mirroring, the first and last output slice, XY and Z
 * downsampling and the pixel sensitivity. Each slot writes its control's
 * value to the project as an undo step (runs of one control merge).
 * showProjectSettings() fills the controls from a newly opened project;
 * showSettings() shows an undo step's values without making a step.
 *
 **/
class OutputSettingsPanel : public QWidget, public Ui::OutputSettingsPanel
{
    Q_OBJECT

public:
    explicit OutputSettingsPanel(QWidget *parent = nullptr);

    /// The main window, for undo steps and the slice list; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// Fills the controls from the open project; their slots run, as for a change by the user
    void showProjectSettings();
    /// Shows @p settings in the controls with their signals blocked: no step, nothing else changes
    void showSettings(const UndoOutputSettings &settings);

private slots:
    void on_Slices_Per_MM_valueChanged(double value);
    void on_Pixels_Per_MM_valueChanged(double value);
    void on_Edge_Down_MM_valueChanged(double value);
    void on_Edge_Left_MM_valueChanged(double value);
    void on_CheckMirror_toggled(bool checked);
    void on_FirstFile_valueChanged(int value);
    void on_LastFile_valueChanged(int value);
    void on_DownsampleXY_valueChanged(int value);
    void on_DownsampleZ_valueChanged(int value);
    void on_PixelSensitivity_valueChanged(int value);

private:
    MainWindow *m_window = nullptr;  /// The main window (not owned)
};

#endif // OUTPUTSETTINGSPANEL_H
