/**
 * @file
 * Header: The Main Toolbox: brightness brush settings, the mask and segment boxes, contrast and transparency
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

#ifndef MAINTOOLBOXPANEL_H
#define MAINTOOLBOXPANEL_H

#include "ui_maintoolboxpanel.h"

#include <QWidget>

class MainWindow;

/**
 *
 * The Main Toolbox dock's contents (promoted in mainwindow.ui as
 * window->mainToolboxPanel): the brighten brush's up, down and soft settings
 * (each a slider and a spin box that follow each other), the left and right
 * mask and segment boxes, the contrast minimum and maximum, and the
 * transparency. Its slots write the project's brush and display settings and
 * the masks and segments in use. MainWindow fills the brightness, contrast and
 * transparency controls when a project opens (setUpGUIFromSettings()).
 *
 **/
class MainToolboxPanel : public QWidget, public Ui::MainToolboxPanel
{
    Q_OBJECT

public:
    explicit MainToolboxPanel(QWidget *parent = nullptr);

    /// The main window, for redrawing and the other panels; set once after its setupUi()
    void setMainWindow(MainWindow *window);
    /// Refills the mask boxes from the project's masks (in list order) and shows the masks in use
    void refreshMaskBoxes();
    /// Refills the segment boxes from the project's segments (in list order; the right one first offers "[Delete All]")
    void refreshSegmentBoxes();

private slots:
    void on_transSlider_valueChanged(int trans);
    void on_minSlider_valueChanged(int val);
    void on_maxSlider_valueChanged(int val);
    void on_spinUp_valueChanged(int trans);
    void on_spinDown_valueChanged(int trans);
    void on_spinSoft_valueChanged(int trans);
    void on_maskBoxLeft_currentIndexChanged(int index);
    void on_maskBoxRight_currentIndexChanged(int index);
    void on_segBoxLeft_currentIndexChanged(int index);
    void on_segBoxRight_currentIndexChanged(int index);

private:
    MainWindow *m_window = nullptr; /// The main window (not owned)
    bool m_refillingBoxes = false;  /// True while the mask and segment boxes are refilled: their change handlers do nothing
};

#endif // MAINTOOLBOXPANEL_H
