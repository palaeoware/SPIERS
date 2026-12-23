/**
 * @file
 * Source: SlicePacingDialogImpl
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

#include "slicespacingdialogimpl.h"
#include "globals.h"
#include "projectmanager.h"

slicespacingdialogImpl::slicespacingdialogImpl( QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);
    setWindowIcon(QIcon(":/icons/ProgramIcon.bmp"));

    Absolute->setValue(1.0 / requireProject()->slicePerMM());
}

void slicespacingdialogImpl::on_Relative_valueChanged(double )
{
    if (!m_updatingBoxes)
    {
        m_updatingBoxes = true;
        Absolute->setValue((Relative->value() / 100) / requireProject()->slicePerMM());
        m_updatingBoxes = false;
    }
}

void slicespacingdialogImpl::on_Absolute_valueChanged(double )
{
    if (!m_updatingBoxes)
    {
        m_updatingBoxes = true;
        Relative->setValue(100 * (Absolute->value()*requireProject()->slicePerMM()));
        m_updatingBoxes = false;
    }
}

void slicespacingdialogImpl::on_buttonBox_accepted()
{
    relative = Relative->value() / 100;
    close();
}

void slicespacingdialogImpl::on_buttonBox_rejected()
{
    relative = -1;
    close();
}

