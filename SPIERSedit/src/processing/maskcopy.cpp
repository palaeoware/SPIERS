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

bool copyMasksToSlices(WorkProgress &progress, int fromfile, const QList<int> &selectedSlices, const QList<int> &selectedMasks)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const ProjectSlices slices = requireProject()->slices();
    bool IsShow = false;
    int count = 0;
    if (selectedSlices.count() > 1) IsShow = true;

    if (selectedMasks.isEmpty())
    {
        Message("No masks selected to copy");
        return false;
    }
    else
    {
        if (IsShow)
        {
            progress.begin(QStringLiteral("Copying Masks..."), false);
            progress.setSteps(selectedSlices.count());
        }
        saveMasks(*requireProject(), requireProject()->currentFile());
        loadMasks(*requireProject(), fromfile);
        QByteArray FromMasks = maskBuffer;
        int fsize = maskBuffer.size();
        for (int k = 0; k < slices.files.count(); k++)
        {
            if (selectedSlices.contains(k) && k != fromfile)
            {
                if (IsShow)
                {
                    progress.setStep(++count);
                    progress.keepPainted();
                }

                bool dflag = false;
                loadMasks(*requireProject(), k); //get mask info in
                for (int j : selectedMasks)
                {
                    //OK, copy stored mask data to this mask array
                    for (int n = 0; n < fsize; n++)
                        if ((int)((quint8)FromMasks[n]) == j && maskSettings[(quint8)maskBuffer[n]]->Lock == false)
                        {
                            maskBuffer[n] = (uchar)j;
                            dflag = true;
                        }
                }
                if (dflag) saveMasks(*requireProject(), k);
            }
        }
        if (IsShow)
        {
            progress.end();
        }
        loadMasks(*requireProject(), requireProject()->currentFile());
    }
    return true;
}

bool copyMasksToCurrentSlice(int fromfile, const QList<int> &selectedMasks) //this is copy from selected TO currentfile
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    if (selectedMasks.isEmpty())
    {
        Message("No masks selected to copy");
        return false;
    }
    else
    {
        saveMasks(*requireProject(), requireProject()->currentFile());
        QByteArray ToMasks = maskBuffer; //store current masks
        int fsize = maskBuffer.size();

        loadMasks(*requireProject(), fromfile); //get mask info in
        for (int j : selectedMasks)
        {
            //OK, copy stored mask data to this mask array
            for (int n = 0; n < fsize; n++)
                if ((int)((quint8)maskBuffer[n]) == j && maskSettings[(quint8)ToMasks[n]]->Lock == false) ToMasks[n] = (uchar)j;
        }
        maskBuffer = ToMasks;
        saveMasks(*requireProject(), requireProject()->currentFile());
    }
    return true;
}

bool masksFromCurves(WorkProgress &progress, const QList<int> &selectedSlices, const QList<int> &selectedCurves) //create a mask from a curve
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    if (selectedCurves.isEmpty())
    {
        Message("No curves selected!");
        return false;
    }
    bool IsShow = false;
    int count = 0;
    QString slicestring;
    if (selectedSlices.count() > 1)
    {
        slicestring = "all selected slices";
        IsShow = true;
    }
    else slicestring = "the selected slice";
    if (progress.ask(QStringLiteral("Mask from Curve"), "This will add all pixels in the selected curves to the mask '"
            + maskSettings[requireProject()->selectedMask()]->Name + "' for " + slicestring + ". Are you sure?", WorkQuestion::OkCancel))
    {

        QList <bool> UseMasks;
        for (int i = 0; i <= maxUsedMask; i++) UseMasks.append(true); //include all masks

        if (IsShow)
        {
            progress.begin(QStringLiteral("Modifying Masks..."), false);
            progress.setSteps(selectedSlices.count());
        }

        saveMasks(*requireProject(), requireProject()->currentFile());
        const int selectedMask = requireProject()->selectedMask(); // read once, not per pixel
        for (int i = 0; i < slices.fileCount; i++)
            if (selectedSlices.contains(i))
            {
                if (IsShow)
                {
                    progress.setStep(++count);
                    progress.keepPainted();
                }

                //draw all the curves
                QByteArray array(geometry.fwidth * geometry.fheight, 0); //initialise

                for (int sn = 0; sn < curveCount; sn++)
                {
                    if (selectedCurves.contains(sn))
                        DrawCurveOutput(sn, i, (uchar *) array.data(), &UseMasks, false, maskBuffer);
                }

                loadMasks(*requireProject(), i);
                for (int j = 0; j < geometry.fheight; j++)
                    for (int k = 0; k < geometry.fwidth; k++)
                        if (array[(geometry.fheight - 1 - j) * geometry.fwidth + k]) if (maskSettings[(quint8)maskBuffer[j * geometry.fwidth + k]]->Lock == false) maskBuffer[j * geometry.fwidth + k] = selectedMask;
                saveMasks(*requireProject(), i);
            }
        loadMasks(*requireProject(), requireProject()->currentFile());
        if (IsShow)
        {
            progress.end();
        }
        return true;
    }
    return false;
}
