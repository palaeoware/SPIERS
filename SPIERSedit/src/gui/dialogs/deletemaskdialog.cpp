/**
 * @file
 * Source: Delete Mask Dialog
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

#include "app/globals.h"
#include "io/slices/maskfiles.h"
#include "gui/dialogs/deletemaskdialog.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"

DeleteMaskDialog::DeleteMaskDialog(QList <int> MasksToDelete, QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    setupUi(this);

    //Populate masks list
    maskToDeleteIndex = MasksToDelete[0];
    masksToDeleteList = MasksToDelete;
    if (MasksToDelete.count() == 1) this->setWindowTitle("Delete Mask '" + maskSettings[maskToDeleteIndex]->name + "'");
    else
        this->setWindowTitle("Delete Multiple Masks");
    //first find lowest listorder...
    bool flag = false;
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            if (maskSettings[j]->listOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->listOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        if (MasksToDelete.indexOf(i) < 0) //can't merge with self
        {
            QListWidgetItem *item = new QListWidgetItem;
            item->setText(maskSettings[i]->name);
            item->setData(Qt::UserRole, i);
            listTargetMasks->addItem(item);
            if (flag == false) item->setSelected(true); //do the first one
            flag = true;
        }

    }
    tflag = false;
    if (flag == false) //big fat timer bodge to close window if needbe
    {
        showMessageBox("At least one mask must be left undeleted!");
        tflag = true;
        QTimer *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &DeleteMaskDialog::closeIfNothingToDelete);
        timer->start(50);
    }
}

void DeleteMaskDialog::closeIfNothingToDelete()
{
    if (tflag) close();
}
//

void DeleteMaskDialog::on_buttonBox_accepted()
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QByteArray &maskBuffer = project->masks();
    const QList<OutputObject *> outputObjects = project->outputObjects();
    const int outputObjectsCount = project->outputObjectsCount();
    const ProjectSlices slices = project->slices();
    //This may get hairy!
    int TargetMask = (listTargetMasks->currentItem()->data(Qt::UserRole)).toInt();


    //First - work out a mask conversion table.
    int ToMasks[MAX_MASKS];
    int ToMaskPos = 0;

    //get conversion table for normal masks (not being deleted)
    for (int i = 0; i <= project->maxUsedMask(); i++)
    {
        if (masksToDeleteList.indexOf(i) < 0) //this is NOT one of the deleting ones
            ToMasks[i] = ToMaskPos++;
    }

    //repoint ones being deleted to correct target mask AFTER conversion
    for (int i = 0; i < masksToDeleteList.count(); i++) ToMasks[masksToDeleteList[i]] = ToMasks[TargetMask];


    //OK, should now have correct conversion list - first handle selections

    project->setSelectedMask(ToMasks[project->selectedMask()]);

    project->setSelectedRightMask(ToMasks[project->selectedRightMask()]);

    //now do main loop - apply to ALL mask bytes in all files

    progressBar->setMaximum(slices.files.count() + 1);

    saveMasks(*project, project->currentFile());
    for (int i = 0; i < slices.files.count(); i++)
    {
        loadMasks(*project, i);
        for (int j = 0; j < maskBuffer.size(); j++) maskBuffer[j] = ToMasks[static_cast<quint8>(maskBuffer[j])]; // new mask from table
        saveMasks(*project, i);
        progressBar->setValue(i + 1);
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
    }
    loadMasks(*project, project->currentFile());

    //Now hack apart the actual masksdetails list - move pointers as above

    //Shuffle the list back and drop the dead ones in one step, then delete them
    //(outside the Project lock, once no list holds them)
    const int oldMaxUsedMask = project->maxUsedMask();
    const QList<int> masksToDelete = masksToDeleteList;
    QList<Mask *> deadMasks;
    project->withMaskSettings([&masksToDelete, &deadMasks, oldMaxUsedMask](QList<Mask *> &maskSettings)
    {
        for (int i = 0; i < masksToDelete.count(); i++) deadMasks.append(maskSettings[masksToDelete[i]]);

        int toMaskPos = 0;
        for (int i = 0; i <= oldMaxUsedMask; i++)
        {
            if (masksToDelete.indexOf(i) < 0) //this is NOT one of the deleting ones
                maskSettings[toMaskPos++] = maskSettings[i];
        }
        //Finally can now remove the last  (n) entries
        for (int i = 0; i < masksToDelete.count(); i++) maskSettings.removeLast();
    });
    qDeleteAll(deadMasks);
    project->adjustMaxUsedMask(-masksToDeleteList.count());

    cancelled = false;

    for (int i = 0; i < outputObjectsCount; i++)
        for (int j = 0; j < outputObjects[i]->componentMasks.count(); j++)
            outputObjects[i]->componentMasks[j] = ToMasks[outputObjects[i]->componentMasks[j]];

    close();
}

void DeleteMaskDialog::on_buttonBox_rejected()
{
    cancelled = true;
    close();
}


void DeleteMaskDialog::on_listTargetMasks_itemSelectionChanged()
{
    //By definition there must now be a selected item
    //no longer used

}
