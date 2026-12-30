/**
 * @file
 * Header: Settings Dialog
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

#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>

#include "ui_settings.h"

class ThemeSelectorWidget;

/**
 * @brief The SettingsDialog class
 */
class SettingsDialog : public QDialog, public Ui::Settings
{
    Q_OBJECT
public:
    SettingsDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );
private slots:
    void on_recompressSourceFilesButton_pressed();
    void on_recompressFilesButton_pressed();
    void on_sliderFileCompression_valueChanged(int value);
    void on_sliderCacheCompression_valueChanged(int value);
    void on_buttonBox_accepted();
    void on_buttonBox_rejected();
    void on_pushButton_clicked();

private:
    ThemeSelectorWidget *m_themeSelector; /// Embedded shared theme selector
};

#endif // SETTINGSDIALOG_H
