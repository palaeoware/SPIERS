/**
 * @file
 * Source: Copying masks between slices, and masks from curves
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "app/globals.h"
#include "app/workprogress.h"
#include "io/slices/maskfiles.h"
#include "processing/curves.h"
#include "processing/maskcopy.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/projectmanager.h"

#include <QByteArray>

bool copyMasksToSlices(Project &project, WorkProgress &progress, int fromfile, const QList<int> &selectedSlices, const QList<int> &selectedMasks)
{
    PixelBuffersLocker pixelsLocker(project);
    QByteArray &maskBuffer = project.masks();
    const QList<Mask *> maskSettings = project.maskSettings();
    const ProjectSlices slices = project.slices();
    bool isShow = false;
    int count = 0;
    if (selectedSlices.count() > 1) isShow = true;

    if (selectedMasks.isEmpty())
    {
        showMessageBox("No masks selected to copy");
        return false;
    }
    else
    {
        if (isShow)
        {
            progress.begin(QStringLiteral("Copying Masks..."), false);
            progress.setSteps(selectedSlices.count());
        }
        saveMasks(project, project.currentFile());
        loadMasks(project, fromfile);
        QByteArray fromMasks = maskBuffer;
        int fsize = maskBuffer.size();
        for (int k = 0; k < slices.files.count(); k++)
        {
            if (selectedSlices.contains(k) && k != fromfile)
            {
                if (isShow)
                {
                    progress.setStep(++count);
                    progress.keepPainted();
                }

                bool dflag = false;
                loadMasks(project, k); //get mask info in
                for (int j : selectedMasks)
                {
                    //OK, copy stored mask data to this mask array
                    for (int n = 0; n < fsize; n++)
                        if (static_cast<int>(static_cast<quint8>(fromMasks[n])) == j && maskSettings[static_cast<quint8>(maskBuffer[n])]->lock == false)
                        {
                            maskBuffer[n] = static_cast<uchar>(j);
                            dflag = true;
                        }
                }
                if (dflag) saveMasks(project, k);
            }
        }
        if (isShow)
        {
            progress.end();
        }
        loadMasks(project, project.currentFile());
    }
    return true;
}

bool copyMasksToCurrentSlice(Project &project, int fromfile, const QList<int> &selectedMasks) //this is copy from selected TO currentfile
{
    PixelBuffersLocker pixelsLocker(project);
    QByteArray &maskBuffer = project.masks();
    const QList<Mask *> maskSettings = project.maskSettings();
    if (selectedMasks.isEmpty())
    {
        showMessageBox("No masks selected to copy");
        return false;
    }
    else
    {
        saveMasks(project, project.currentFile());
        QByteArray toMasks = maskBuffer; //store current masks
        int fsize = maskBuffer.size();

        loadMasks(project, fromfile); //get mask info in
        for (int j : selectedMasks)
        {
            //OK, copy stored mask data to this mask array
            for (int n = 0; n < fsize; n++)
                if (static_cast<int>(static_cast<quint8>(maskBuffer[n])) == j && maskSettings[static_cast<quint8>(toMasks[n])]->lock == false) toMasks[n] = static_cast<uchar>(j);
        }
        maskBuffer = toMasks;
        saveMasks(project, project.currentFile());
    }
    return true;
}

bool masksFromCurves(Project &project, WorkProgress &progress, const QList<int> &selectedSlices, const QList<int> &selectedCurves) //create a mask from a curve
{
    PixelBuffersLocker pixelsLocker(project);
    QByteArray &maskBuffer = project.masks();
    const QList<Curve *> curves = project.curves();
    const QList<Mask *> maskSettings = project.maskSettings();
    const int maxUsedMask = project.maxUsedMask();
    const int curveCount = project.curveCount();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    if (selectedCurves.isEmpty())
    {
        showMessageBox("No curves selected!");
        return false;
    }
    bool isShow = false;
    int count = 0;
    QString slicestring;
    if (selectedSlices.count() > 1)
    {
        slicestring = "all selected slices";
        isShow = true;
    }
    else slicestring = "the selected slice";
    if (progress.ask(QStringLiteral("Mask from Curve"), "This will add all pixels in the selected curves to the mask '"
                     + maskSettings[project.selectedMask()]->name + "' for " + slicestring + ". Are you sure?", WorkQuestion::OkCancel))
    {

        QList <bool> useMasks;
        for (int i = 0; i <= maxUsedMask; i++) useMasks.append(true); //include all masks

        if (isShow)
        {
            progress.begin(QStringLiteral("Modifying Masks..."), false);
            progress.setSteps(selectedSlices.count());
        }

        saveMasks(project, project.currentFile());
        const int selectedMask = project.selectedMask(); // read once, not per pixel
        for (int i = 0; i < slices.fileCount; i++)
            if (selectedSlices.contains(i))
            {
                if (isShow)
                {
                    progress.setStep(++count);
                    progress.keepPainted();
                }

                //draw all the curves
                QByteArray array(geometry.fwidth * geometry.fheight, 0); //initialise

                for (int sn = 0; sn < curveCount; sn++)
                {
                    if (selectedCurves.contains(sn))
                        drawCurveOutput(project, sn, i, reinterpret_cast<uchar *>(array.data()), &useMasks, false, maskBuffer);
                }

                loadMasks(project, i);
                for (int j = 0; j < geometry.fheight; j++)
                    for (int k = 0; k < geometry.fwidth; k++)
                        if (array[(geometry.fheight - 1 - j) * geometry.fwidth + k]) if (maskSettings[static_cast<quint8>(maskBuffer[j * geometry.fwidth + k])]->lock == false) maskBuffer[j * geometry.fwidth + k] =
                                    selectedMask;
                saveMasks(project, i);
            }
        loadMasks(project, project.currentFile());
        if (isShow)
        {
            progress.end();
        }
        return true;
    }
    return false;
}
