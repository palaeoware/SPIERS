/**
 * @file
 * Header: Slice Spacing Dialog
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

#ifndef SLICESPACINGDIALOG_H
#define SLICESPACINGDIALOG_H

#include <QDialog>

#include "ui_slicespacing.h"

/**
 * @brief The SliceSpacingDialog class
 */
class SliceSpacingDialog : public QDialog, public Ui::slicespacingdialog
{
    Q_OBJECT
public:
    SliceSpacingDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    double relative;
private slots:
    void on_relativeSpinBox_valueChanged(double );
    void on_absoluteSpinBox_valueChanged(double );
    void on_buttonBox_accepted();
    void on_buttonBox_rejected();
private:
    bool m_updatingBoxes = false; /// True while one spacing box sets the other, so the other's change handler does nothing
};

#endif // SLICESPACINGDIALOG_H
