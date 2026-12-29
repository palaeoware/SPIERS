/**
 * @file
 * Source: Beamhardening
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
#include "processing/beamhardening.h"
#include "io/slices/lockfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/sourceimagefiles.h"
#include "project/projectmanager.h"
#include <QList>
#include <QtMath>
#include <QCoreApplication>
#include <QEventLoop>

BeamHardening::BeamHardening()
{
    sampleBufferSize = -1;  //this is an internal code for 'no data'
}

void BeamHardening::SetParams(int x, int y, int radius, int adjust)
{
    cx = x;
    cy = y;
    rad = radius;
    adj = adjust;
}

//Get the sample, and compute the correction buffer
void BeamHardening::Measure(const QList<int> &selectedSlices, int cX, int cY, const std::function<void(const QString &)> &showText, int radius)
{
    const ProjectGeometry geometry = requireProject()->geometry();

    saveChangedSliceData(*requireProject(), requireProject()->currentFile());

    long pixelCount = 0;
    const int fileCount = static_cast<int>(selectedSlices.count());
    if (sampleBufferSize != -1)
    {
        free(sampleBuffer); //kill old ones - unless first time
        free(sampleCountBuffer);
        sampleBufferSize = -1; //no data until this measurement gives some
    }

    if (fileCount == 0)
    {
        showText("No files with locked (selected) pixels are selected. No measurements made.");
        return;
    }

    sampleBufferSize = qMax(geometry.cwidth, geometry.cheight); //really only needs root2 x max, but this will be safer
    sampleBuffer = (int *)malloc(sampleBufferSize * sizeof(int));
    sampleCountBuffer = (int *)malloc(sampleBufferSize * sizeof(int));

    for (int i = 0; i < sampleBufferSize; i++)
    {
        sampleBuffer[i] = 0;
        sampleCountBuffer[i] = 0;
    }

    int thisFcount = 0;
    for (int i : selectedSlices)
    {
        //for each file
        showText(QString("Measuring file %1 of %2").arg(++thisFcount).arg(fileCount));
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
        pixelCount += Sample(i, cX, cY);
    }

    if (pixelCount == 0)
    {
        showText("No files with locked (selected) pixels are selected. No measurements made.");
        free(sampleBuffer); //free the memory
        free(sampleCountBuffer);
        sampleBufferSize = -1; //and reset to 'no data'
        loadSliceData(*requireProject(), requireProject()->currentFile()); //Sample() loaded other slices: the current one back
        return;
    }

    //divide totals by counts
    for (int i = 0; i < sampleBufferSize; i++)
    {
        if (sampleCountBuffer[i] != 0)
        {
            sampleBuffer[i] /= sampleCountBuffer[i];
        }
    }

    showText(QString("Measurement completed. %1 pixels sampled over %2 slices").arg(pixelCount).arg(fileCount));

    //work out mean value in middle region
    long total = 0;
    long totalDivisor = 0;
    for (int i = 1; i <= radius; i++) //ignore 1
    {
        total += sampleBuffer[i] * sampleCountBuffer[i]; //for better mean
        totalDivisor += sampleCountBuffer[i];
    }
    if (totalDivisor == 0)
    {
        showText("No data selected. No measurements made.");
        free(sampleBuffer); //free the memory
        free(sampleCountBuffer);
        sampleBufferSize = -1; //and reset to 'no data'
        loadSliceData(*requireProject(), requireProject()->currentFile()); //Sample() loaded other slices: the current one back
        return;
    }

    int targetLevel = (int)(total / totalDivisor);  //no, this can't be a divide by zero

    //and adjust the values throughout - yes, even inside radius in case radius is changed after sampling
    for (int i = 0; i < sampleBufferSize; i++)
    {
        if (sampleCountBuffer[i] > 0)
            sampleBuffer[i] = targetLevel - sampleBuffer[i];  //compute correction
        else
            sampleBuffer[i] = 0;
    }

    //Done - sample buffer is now how much we should increase by at that distance

    //restore setup
    loadSliceData(*requireProject(), requireProject()->currentFile());

}

bool BeamHardening::HasSample()
{
    if (sampleBufferSize == -1)
        return false;
    else
        return true;
}

int BeamHardening::GetCorrectionAtWorkingImageCoordinates(int x, int y, const ProjectGeometry &geometry)
{
    x *= geometry.colMonoScale;
    y *= geometry.colMonoScale;

    int dx = cx - x;
    int dy = cy - y;
    int dist = (int)qSqrt(dx * dx + dy * dy);

    if (dist < rad) //inside
        return adj;

    if (sampleCountBuffer[dist] == 0) //no data
        return adj;

    return sampleBuffer[dist] + adj;
}


long BeamHardening::Sample(int slice, int centerX, int centerY)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QImage &colourBuffer = requireProject()->colourArray();
    long count = 0;
    loadSourceImage(*requireProject(), slice);
    loadLocks(*requireProject(), slice);
    const ProjectGeometry geometry = requireProject()->geometry();
    const QByteArray &lockBuffer = requireProject()->locks();

    for (int x = 0; x < geometry.cwidth; x++)
        for (int y = 0; y < geometry.cheight; y++)
        {
            if (IsLocked(x, y, geometry, lockBuffer))
            {
                //work out distance
                int dx = x - centerX;
                int dx2 = dx * dx;
                int dy = y - centerY;
                int dy2 = dy * dy;
                qreal dist = qSqrt(dx2 + dy2);
                int iDist = (int)dist;

                sampleBuffer[iDist] += colourBuffer.pixelColor(x, y).red(); //use red value as proxy for greyscale value
                sampleCountBuffer[iDist]++;

                count++;
            }
        }
    return count;
}

//check for pixel lock
//Called per pixel: the caller passes its geometry copy and the lock buffer
bool BeamHardening::IsLocked(int x, int y, const ProjectGeometry &geometry, const QByteArray &lockBuffer)
{
    int xWk = x / geometry.colMonoScale;
    int yWk = y / geometry.colMonoScale;
    const uchar *data = reinterpret_cast<const uchar *>(lockBuffer.constData());

    int pos = ((geometry.fheight - yWk - 1) * geometry.fwidth + xWk) * 2; //magic formula copied from elsewhere. Why *2? Who knows!
    return (data[pos] == 255);
}

