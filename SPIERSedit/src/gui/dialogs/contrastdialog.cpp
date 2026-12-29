/**
 * @file
 * Source: Contrast Dialog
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

#include "gui/dialogs/contrastdialog.h"
#include "app/globals.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include <QPainter>
#include <QPicture>

ContrastDialog::ContrastDialog(int MaskNo, QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    MaskNumber = MaskNo;
    setupUi(this);

    ContrastSlider->setValue(maskSettings[MaskNo]->Contrast);
    RedrawColour();
}


void ContrastDialog::on_ContrastSlider_valueChanged(int value)
{
    Q_UNUSED(value);
    RedrawColour();
}

void ContrastDialog::RedrawColour()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    QPicture picture;
    QPainter painter;
    int c = ContrastSlider->value() + 1;
    if (c == 6) c = 20000; //big value, want 0's!
    painter.begin(&picture);           // paint in picture
    painter.setPen(QPen(Qt::NoPen));
    painter.setBrush(QBrush(QColor(maskSettings[MaskNumber]->ForeColour[0] / c, maskSettings[MaskNumber]->ForeColour[1] / c, maskSettings[MaskNumber]->ForeColour[2] / c)));
    painter.drawRect(0, 0, 120, 24);    // draw a rect
    painter.setBrush(QBrush(QColor(maskSettings[MaskNumber]->ForeColour[0], maskSettings[MaskNumber]->ForeColour[1], maskSettings[MaskNumber]->ForeColour[2])));
    painter.drawRect(30, 6, 60, 12);    // draw a rect
    painter.end();                     // painting done
    SampleLabel->setPicture(picture);
}

void ContrastDialog::on_buttonBox_accepted()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    int c = ContrastSlider->value() + 1;
    if (c == 6) c = 20000; //big value, want 0's!
    maskSettings[MaskNumber]->BackColour[0] = maskSettings[MaskNumber]->ForeColour[0] / c;
    maskSettings[MaskNumber]->BackColour[1] = maskSettings[MaskNumber]->ForeColour[1] / c;
    maskSettings[MaskNumber]->BackColour[2] = maskSettings[MaskNumber]->ForeColour[2] / c;
    maskSettings[MaskNumber]->Contrast = ContrastSlider->value();
    Cancelled = false;
    close();
    // TODO
}

void ContrastDialog::on_buttonBox_rejected()
{
    Cancelled = true;
    close();
}



