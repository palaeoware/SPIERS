/**
 * @file
 * Source: Output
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

#include "project/curve.h"
#include "io/output.h"
#include "io/exportprogress.h"
#include "app/globals.h"
#include "processing/curves.h"
#include "io/slices/greyfiles.h"
#include "io/slices/maskfiles.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "project/projectmanager.h"

#include <QCoreApplication>
#include <QEventLoop>

uchar resampleForLoRes(int x, int y, QByteArray *a, const ProjectGeometry &geometry, const ProjectOutputSettings &output)
{
    int n, m, o, c = 0, max;

    int lrx = x + output.xyDownsample;
    int lry = y + output.xyDownsample;
    int zr = output.zDownsample;

    max = geometry.fheight * geometry.fwidth;

    for (n = x; n < lrx; n++)
        for (m = y; m < lry; m++)
            for (o = 0; o < zr; o++)
                if (a->at(o * max + m * geometry.fwidth + n))
                    if (++c >= output.pixelSensitivity) return static_cast<uchar>(255);

    return static_cast<uchar>(0);
}

bool freached(int f, int to, int from)
{
    if (to == from)
    {
        if (f == to) return true;
        else return false;
    }
    if (to >= from)
    {
        if (f <= to) return true;
        else return false;
    }
    else
    {
        if (f >= to) return true;
        else return false;
    }
}


void populateOutputArray(Project &project, int *fullOutArrayCount, QByteArray *fullOutArray, int *count, int firstOutputFile, int lastOutputFile, int object, int awidth, int aheight,
                         ExportProgress *progress)
{
    PixelBuffersLocker pixelsLocker(project);
    const ProjectOutputSettings output = project.outputSettings();
    QList<QImage *> &greyArrays = project.greyArrays();
    QByteArray &maskBuffer = project.masks();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const QList<Curve *> curves = project.curves();
    const QList<Segment *> segments = project.segments();
    const int maxUsedMask = project.maxUsedMask();
    const int curveCount = project.curveCount();
    const int segmentCount = project.segmentCount();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    int f, bigpos, n, m, max, temp;
    Q_UNUSED(max);
    int seg, i, bigposfirst;
    Q_UNUSED(bigposfirst);
    int mi, loopfrom, loopto, loopstep, edgestart, fmax, tpos = 0;
    QByteArray temparray; //used for pre-resampling
    QByteArray outputArray; //my actual target array
    outputArray.resize(awidth * aheight);
    max = (awidth * aheight) - 1; //downsampled

    fmax = geometry.fwidth * geometry.fheight - 1;   //not downsampled



    //do mirroring by setting loop parameters
    if (output.mirroring)
    {
        loopto = firstOutputFile;
        loopfrom = loopto;
        loopstep = 0 - output.zDownsample;
        while ((loopfrom - loopstep) <= (lastOutputFile + loopstep + 1))
        {
            loopfrom -= loopstep;
        }
    }
    else
    {
        loopfrom = firstOutputFile;
        loopto = lastOutputFile;
        loopstep = output.zDownsample;
        loopto = loopto - (((loopto - loopfrom) + 1) % loopstep); //avoid extras at end

    }

    QList <bool> useMasks;
    QList <bool> useSegs;

    for (i = 0; i <= maxUsedMask; i++)
        if ((outputObjects[object]->componentMasks.indexOf(i)) >= 0)
            useMasks.append(true);
        else useMasks.append(false);

    for (i = 0; i < segmentCount; i++)
        if ((outputObjects[object]->componentSegments.indexOf(i)) >= 0)
            useSegs.append(true);
        else useSegs.append(false);

    for (f = loopfrom; freached(f, loopto, loopfrom); f += loopstep) //loop through all files
    {
        QString message;
        QTextStream ms(&message);

        ms << "File: " << f;
        progress->setText(message);
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

        bigpos = 0;
        //get the files
        if (output.xyDownsample * output.zDownsample > 1)
        {
            //we are downsampling, so need to blank the temp array
            temparray.fill(0, (fmax + 1) * output.zDownsample);
            tpos = 0; //position in temp array
        }
        outputArray.fill(0);

        for (i = 0; i < output.zDownsample; i++)
        {
            int usefile = f + i;
            if ((usefile) >= slices.fileCount) usefile = slices.fileCount - 1; //off end! - can't go off start I hope. Just repeat last file
            {
                for (int j = 0; j < segmentCount; j++) loadSegmentImage(project, usefile, j);
                loadMasks(project, usefile);

                if (output.xyDownsample * output.zDownsample == 1)
                {
                    //no resample - build directly into fullarray


                    bigposfirst = bigpos;
                    for (int y = geometry.fheight - 1; y >= 0; y--)
                        for (int x = 0; x < geometry.fwidth; x++)
                        {
                            //work out segment - not in a function for speed
                            if ((useMasks[static_cast<quint8>(maskBuffer[y * geometry.fwidth + x])]))
                            {
                                int high = 128;
                                seg = -1;
                                for (int s = 0; s < segmentCount; s++)
                                {
                                    if (segments[s]->activated)
                                    {
                                        temp = static_cast<int>(*((greyArrays[s]->bits()) + (geometry.fheight - 1 - y) * geometry.fwidth4 + x));
                                        if (temp >= high)
                                        {
                                            high = temp;
                                            seg = s;
                                        }
                                    }
                                }

                                if (seg != -1)
                                    if (useSegs[seg]) //seg in list... is mask?
                                        outputArray[bigpos] = static_cast<char>(255);

                                //no need to enter a 0 - array is initialised to 0
                            }
                            bigpos++;
                        }

                    //Now curves
                    for (int sn = 0; sn < curveCount; sn++)
                    {
                        if (curves[sn]->segment != 0) //0 means not in any seg
                        {
                            int segcv = curves[sn]->segment - 1;
                            if (segments[segcv]->activated && useSegs[segcv])
                                drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(outputArray.data()), &useMasks, false, maskBuffer);
                            else
                                //If curve is in a segment that makes it invisible - should REMOVE all the points!
                                drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(outputArray.data()), &useMasks, true, maskBuffer);
                        }
                    }
                }
                else
                {
                    //Need to do resample, so work in temp array

                    mi = i * (fmax + 1);

                    for (int y = geometry.fheight - 1; y >= 0; y--)
                        for (int x = 0; x < geometry.fwidth; x++)
                            //work out segment - not in a function for speed
                        {
                            if ((useMasks[static_cast<quint8>(maskBuffer[y * geometry.fwidth + x])]))
                            {
                                int high = 128;
                                seg = -1;
                                for (int s = 0; s < segmentCount; s++)
                                {
                                    if (segments[s]->activated)
                                    {
                                        //RJG - have left a few of these old style cast due to the fact that these are pointers and don't necessarily need a static cast
                                        temp = static_cast<int>(*((greyArrays[s]->bits()) + (geometry.fheight - 1 - y) * geometry.fwidth4 + x));
                                        if (temp >= high)
                                        {
                                            high = temp;
                                            seg = s;
                                        }
                                    }
                                }

                                if (seg != -1)
                                    if (useSegs[seg]) //seg in list... is mask?
                                        temparray[tpos] = static_cast<char>(255);

                                //no need to enter a 0 - array is initialised to 0
                            }
                            tpos++;
                        }

                    //Now the curves
                    for (int sn = 0; sn < curveCount; sn++)
                    {
                        if (curves[sn]->segment != 0) //0 means not in any seg
                        {
                            int segcv = curves[sn]->segment - 1;
                            if (segments[segcv]->activated && useSegs[segcv])
                                drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(temparray.data()) + mi, &useMasks, false, maskBuffer);
                            else
                                //If curve is in a segment that makes it invisible - should REMOVE all the points!
                                drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(temparray.data()) + mi, &useMasks, true, maskBuffer);
                        }
                    }

                }

            }
        }

        if (output.xyDownsample * output.zDownsample > 1)
        {
            for (n = 0; n < awidth; n++) for (m = 0; m < aheight; m++)
                    if (resampleForLoRes(n * output.xyDownsample, m * output.xyDownsample, &temparray, geometry, output)) outputArray[m * awidth + n] = static_cast<char>(255);
        }

        if (*count == -1)
        {
            //NOT doing a count - so write a border of 0's round the edge to cap anything
            //top
            edgestart = 0;

            //PADDING

            for (n = 0; n < awidth; n++)   outputArray[edgestart++] = 0;

            //sides
            for (n = 1; n < (aheight - 2); n++)
            {
                outputArray[edgestart] = 0;
                edgestart += awidth;
                outputArray[edgestart - 1] = 0;
            }

            //bottom
            for (n = 0; n < awidth; n++)   outputArray[edgestart++] = 0;

            int gxsize = (awidth / GRID_SCALE) + 1;
            int gysize = (aheight / GRID_SCALE) + 1;
            QByteArray gridArray(gxsize * gysize, '\0'); //create 0 filled gridding array

            int gridPos = 0; //index into gridArray
            for (m = 0; m < gysize; m++) //for each row of grid
            {
                int ymax = gysize + GRID_SCALE;
                if (ymax > aheight) ymax = aheight; //height of cell (might be less than grid size at end)
                for (n = 0; n < gxsize; n++) //for each column
                {
                    int xmax = gxsize + GRID_SCALE;
                    if (xmax > awidth) xmax = awidth; //width of cell

                    //now within cell look at all pixels
                    for (int mm = gysize * GRID_SCALE; mm < ymax; mm++) //for each row
                    {
                        bigpos = m * GRID_SCALE * awidth + n * GRID_SCALE; //work out index into big array
                        for (int nn = gxsize * GRID_SCALE; nn < xmax; nn++) //row each column
                            if (outputArray[bigpos++])
                            {
                                gridArray[gridPos] = static_cast<char>(255);    //if I hit an on pixel turn grid cell on and stop
                                goto break2;
                            }
                    }
break2:
                    gridPos++;
                }
            }

            //Is whole grid array still 0?
            bool zflag = true;
            Q_UNUSED(zflag);
            gridPos = 0;
            for (m = 0; m < gysize; m++) for (n = 0; n < gxsize; n++) if (gridArray[gridPos++]) zflag = false;

            //Compression
            QByteArray comp1;
            //if (!zflag)
            comp1 = qCompress(outputArray, 9);

            //TO DO
            //OUTPUT -1 only if zflag is -1
            //OTHERWISE CONTINUE AS NORMAL, BUT INSERT NEW ARRAY
            //snip off header, stick on a size

            //For some reason code below doesn't work

            int outsize = comp1.size() - 4;
            QByteArray size(4, '\0');
            int fullOutArraySize = fullOutArray->size();
            fullOutArray->append(size);
            uchar *data = reinterpret_cast<uchar *>(fullOutArray->data());
            data[fullOutArraySize] = static_cast<uchar>(outsize % 256);
            outsize /= 256;
            data[fullOutArraySize + 1] = static_cast<uchar> (outsize % 256);
            outsize /= 256;
            data[fullOutArraySize + 2] = static_cast<uchar> (outsize % 256);
            outsize /= 256;
            data[fullOutArraySize + 3] = static_cast<uchar>(outsize);



            fullOutArray->append(comp1.right(comp1.size() - 4));

            (*fullOutArrayCount)++;
        }
        else //doing a count not an output - no capping, no compressing
        {
            int lsize = outputArray.size();
            uchar *d = reinterpret_cast<uchar *>(outputArray.data());
            for (int li = 0; li < lsize; li++)
                if  (d[li]) (*count)++;
        }
    }

    //restore settings for current file
    for (int j = 0; j < segmentCount; j++) loadSegmentImage(project, project.currentFile(), j);
    loadMasks(project, project.currentFile());

    return;

}
