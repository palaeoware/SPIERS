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

ContrastDialog::ContrastDialog(int maskNo, QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    maskNumber = maskNo;
    setupUi(this);

    contrastSlider->setValue(maskSettings[maskNo]->contrast);
    redrawColour();
}


void ContrastDialog::on_contrastSlider_valueChanged(int value)
{
    Q_UNUSED(value);
    redrawColour();
}

void ContrastDialog::redrawColour()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    QPicture picture;
    QPainter painter;
    int c = contrastSlider->value() + 1;
    if (c == 6) c = 20000; //big value, want 0's!
    painter.begin(&picture);           // paint in picture
    painter.setPen(QPen(Qt::NoPen));
    painter.setBrush(QBrush(QColor(maskSettings[maskNumber]->foreColour[0] / c, maskSettings[maskNumber]->foreColour[1] / c, maskSettings[maskNumber]->foreColour[2] / c)));
    painter.drawRect(0, 0, 120, 24);    // draw a rect
    painter.setBrush(QBrush(QColor(maskSettings[maskNumber]->foreColour[0], maskSettings[maskNumber]->foreColour[1], maskSettings[maskNumber]->foreColour[2])));
    painter.drawRect(30, 6, 60, 12);    // draw a rect
    painter.end();                     // painting done
    sampleLabel->setPicture(picture);
}

void ContrastDialog::on_buttonBox_accepted()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    int c = contrastSlider->value() + 1;
    if (c == 6) c = 20000; //big value, want 0's!
    maskSettings[maskNumber]->backColour[0] = maskSettings[maskNumber]->foreColour[0] / c;
    maskSettings[maskNumber]->backColour[1] = maskSettings[maskNumber]->foreColour[1] / c;
    maskSettings[maskNumber]->backColour[2] = maskSettings[maskNumber]->foreColour[2] / c;
    maskSettings[maskNumber]->contrast = contrastSlider->value();
    cancelled = false;
    close();
    // TODO
}

void ContrastDialog::on_buttonBox_rejected()
{
    cancelled = true;
    close();
}



