/**
 * @file
 * Header: Contrast Dialog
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

#ifndef CONTRASTDIALOG_H
#define CONTRASTDIALOG_H

#include <QDialog>
#include "ui_contrast.h"

/**
 * @brief The ContrastDialog class
 */
class ContrastDialog : public QDialog, public Ui::ContrastDialog
{
    Q_OBJECT
public:
    ContrastDialog( int maskNo, QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    bool cancelled;
private slots:
    void on_contrastSlider_valueChanged(int value);
    void on_buttonBox_accepted();
    void on_buttonBox_rejected();
    void redrawColour();

private:
    int maskNumber;
};

#endif // CONTRASTDIALOG_H
