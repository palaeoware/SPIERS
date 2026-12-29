/**
 * @file
 * Source: Distribute Segments Dialog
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

#include "gui/dialogs/distributesegmentsdialog.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/segment.h"

DistributeSegmentsDialog::DistributeSegmentsDialog( QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);

}


void DistributeSegmentsDialog::on_SpinBoxFrom_valueChanged(int v)
{
    SpinBoxTo->setMinimum(v + 1);
}

void DistributeSegmentsDialog::on_SpinBoxTo_valueChanged(int v)
{
    SpinBoxFrom->setMaximum(v - 1);
}

void DistributeSegmentsDialog::on_buttonBox_accepted()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    double range = static_cast<double>(SpinBoxTo->value() - SpinBoxFrom->value());

    int count = 0;
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->Activated && g_mainWindow->segmentsPanel->item(i) != nullptr)
            if (g_mainWindow->segmentsPanel->item(i)->isSelected()) count++;
    }

    range /= static_cast<double>(count);
    double pos = static_cast<double>(SpinBoxFrom->value());
    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false && segments[j]->Activated && g_mainWindow->segmentsPanel->item(j)->isSelected())
            {
                lowestval = segments[j]->ListOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) //didn't find any- get out
        {
            close();
            return;
        }
        int i = lowestindex;
        usedflags[i] = true;

        //i is now next in list order
        segments[i]->RangeBase = static_cast<int>(pos + .5);
        segments[i]->RangeTop = static_cast<int>(pos + range + .5);
        pos += range;
    }
    close();
}

void DistributeSegmentsDialog::on_buttonBox_rejected()
{
    close();
}

