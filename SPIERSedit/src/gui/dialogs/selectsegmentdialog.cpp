/**
 * @file
 * Source: Select Segment Dialog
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

#include "project/segment.h"
#include "gui/dialogs/selectsegmentdialog.h"
#include "app/globals.h"
#include "project/projectmanager.h"

SelectSegmentDialog::SelectSegmentDialog( int seg, QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    setupUi(this);

    comboBox->addItem("[None]", 0);

    //add segments - but in correct order

    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        comboBox->addItem(segments[i]->Name, i + 1);
    }

    comboBox->setCurrentIndex (comboBox->findData(seg));

}
//



void SelectSegmentDialog::on_buttonBox_accepted()
{
    Cancelled = false;
    RetValue = comboBox->itemData(comboBox->currentIndex()).toInt();
    close();
}

void SelectSegmentDialog::on_buttonBox_rejected()
{
    Cancelled = true;
    close();
}

