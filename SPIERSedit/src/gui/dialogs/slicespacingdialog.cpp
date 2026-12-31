/**
 * @file
 * Source: Slice Spacing Dialog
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

#include "gui/dialogs/slicespacingdialog.h"
#include "app/globals.h"
#include "project/projectmanager.h"

SliceSpacingDialog::SliceSpacingDialog( QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectPtr project = requireProject();
    setupUi(this);

    absoluteSpinBox->setValue(1.0 / project->slicePerMM());
}

void SliceSpacingDialog::on_relativeSpinBox_valueChanged(double )
{
    const ProjectPtr project = requireProject();
    if (!m_updatingBoxes)
    {
        m_updatingBoxes = true;
        absoluteSpinBox->setValue((relativeSpinBox->value() / 100) / project->slicePerMM());
        m_updatingBoxes = false;
    }
}

void SliceSpacingDialog::on_absoluteSpinBox_valueChanged(double )
{
    const ProjectPtr project = requireProject();
    if (!m_updatingBoxes)
    {
        m_updatingBoxes = true;
        relativeSpinBox->setValue(100 * (absoluteSpinBox->value()*project->slicePerMM()));
        m_updatingBoxes = false;
    }
}

void SliceSpacingDialog::on_buttonBox_accepted()
{
    relative = relativeSpinBox->value() / 100;
    close();
}

void SliceSpacingDialog::on_buttonBox_rejected()
{
    relative = -1;
    close();
}

