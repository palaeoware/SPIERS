/**
 * @file
 * Source: Display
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

#include "app/logging.h"
#include "project/curve.h"
#include "processing/display.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/slicefiles.h"
#include "project/segment.h"

#include <QImage>
#include <QColor>
#include <QTime>
#include <math.h>
#include "processing/curves.h"

#include <QDebug>

//add these to scene at some point!



// Calculate the distance between
// point pt and the segment p1 --> p2.

//From http://www.csharphelper.com/howtos/howto_point_segment_distance.html
double findDistanceToSegment(
    double ptx, double pty, double p1x, double p1y, double p2x, double p2y)
{
    float dx = p2x - p1x;
    float dy = p2y - p1y;
    if ((dx == 0) && (dy == 0))
    {
        // It's a point not a line segment.
        dx = ptx - p1x;
        dy = pty - p1y;
        return sqrt(dx * dx + dy * dy);
    }

    // Calculate the t that minimizes the distance.
    double t = ((ptx - p1x) * dx + (pty - p1y) * dy) /
               (dx * dx + dy * dy);

    // See if this represents one of the segment's
    // end points or a point in the middle.
    if (t < 0)
    {
        dx = ptx - p1x;
        dy = pty - p1y;
    }
    else if (t > 1)
    {
        dx = ptx - p2x;
        dy = pty - p2y;
    }
    else
    {
        double closestx = p1x + t * dx;
        double closesty = p1y + t * dy;

        dx = ptx - closestx;
        dy = pty - closesty;
    }

    return sqrt(dx * dx + dy * dy);
}

//This gets (as char array -128 to +127) the additions for each pixel to the gradient
QByteArray *getGradientArray(Project &project)
{
    const ProjectGenerationSettings generation = project.generationSettings();
    PixelBuffersLocker pixelsLocker(project);
    const QList<Curve *> curves = project.curves();
    const int maxUsedMask = project.maxUsedMask();
    const ProjectGeometry geometry = project.geometry();
    QByteArray* gradientData = new QByteArray(geometry.fheight * geometry.fwidth, 0);

    int curveIndex = project.selectedCurve();

    if (curveIndex == -1) return gradientData;

    QList<int> xPoints;
    QList<int> yPoints;

    getPointsOnSpline(project, curveIndex, &xPoints, &yPoints);


    bool insideNeeded = curves[curveIndex]->filled;

    QByteArray curveInsides(geometry.fwidth * geometry.fheight, 0);
    if (insideNeeded)
    {
        QList<bool> useMasks;
        for (int i = 0; i <= maxUsedMask; i++) useMasks.append(true); //use all - get excluded later
        drawCurveOutput(project, curveIndex, project.currentFile(), reinterpret_cast<uchar *>(curveInsides.data()), &useMasks, false, project.masks());
    }

    for (int x = 0; x < geometry.fwidth; x++)
        for (int y = 0; y < geometry.fheight; y++)
        {
            int closestDist = 99999;
            for (int i = 0; i < xPoints.count() - 1; i++)
            {


                int dist = static_cast<int>(findDistanceToSegment(x, y, xPoints[i], yPoints[i], xPoints[i + 1], yPoints[i + 1]) + .5);
                if (dist < closestDist) closestDist = dist;

            }

            char v;

            bool amInside = (static_cast<uchar>(curveInsides.at(y * geometry.fwidth + x)) == 255 && insideNeeded);

            if (amInside)
            {
                v = generation.gradientMinDistValue;
            }
            else
            {
                if (closestDist >= generation.gradientMaxDist)
                    v = static_cast<char>(generation.gradientMaxDistValue);
                else if (closestDist <= generation.gradientMinDist)
                    v = static_cast<char>(generation.gradientMinDistValue);
                else
                {
                    // between two values
                    double pos = static_cast<double>(closestDist - generation.gradientMinDist) / static_cast<double>(generation.gradientMaxDist - generation.gradientMinDist);
                    v = static_cast<char>(static_cast<double>(generation.gradientMaxDistValue) * pos + static_cast<double>(generation.gradientMinDistValue) * (1 - pos) + .5);
                }
            }
            (*gradientData)[y * geometry.fwidth + x] = v;
        }

    return gradientData;
}

QVector<int> getSegmentMap(Project &project)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    const int segmentCount = project.segmentCount();
    const ProjectGeometry geometry = project.geometry();
    QVector<int> segMap;

    //First - work out segments at each point
    segMap.resize(geometry.fwidth * geometry.fheight);

    QList <uchar *> greyArrayPointers;
    //set up my pointers - an optimisation to point straight to data
    for (int n = 0; n < segmentCount; n++)
        greyArrayPointers.append(greyArrays[n]->bits());


    for (int jx = 0; jx < geometry.fwidth; jx++)
        for (int jy = 0; jy < geometry.fheight; jy++)
        {
            int high = 128;
            int seg = -1;

            for (int i = 0; i < segmentCount; i++)
            {
                if (segments[i]->activated)
                {
                    int temp = static_cast<int>(*((greyArrayPointers[i]) + jy * geometry.fwidth4 + jx));

                    if (temp > 255) temp = 255;
                    if (temp < 0) temp = 0;

                    if (temp >= high)
                    {
                        high = temp;
                        seg = i;
                    }
                }
            }
            segMap[jy * geometry.fwidth + jx] = seg;
        }
    return segMap;
}

QImage generateThresh(Project &project)
{
    PixelBuffersLocker pixelsLocker(project);
    const ProjectDisplaySettings display = project.displaySettings();
    QList<QImage *> &greyArrays = project.greyArrays();
    QVector<int> &segmentMapBuffer = project.segmentMap();
    QByteArray &lockBuffer = project.locks();
    QByteArray &maskBuffer = project.masks();
    //Using current settings generate the threshold file for output
    const ProjectGeometry geometry = project.geometry();
    const int curveCount = project.curveCount();
    const int segmentCount = project.segmentCount();
    const QList<Mask *> maskSettings = project.maskSettings();
    const QList<Segment *> segments = project.segments();
    // Read once: the per-pixel loop below uses it
    const bool previewGradient = guiState().gradientPreview();

    QImage retThresh;
    uchar *data;
    int temp;
    int sn, n, m, invertedpos, max;
    Q_UNUSED(max);
    int x, y;
    int high, seg, i;
    bool lockmode, maskmode, greymode, mergeMasks, mergeMasks2;

    QByteArray *gradientArray;
    if (previewGradient) gradientArray = getGradientArray(project);


    //First - work out segments at each point
    segmentMapBuffer.resize(geometry.fwidth * geometry.fheight);

    QList <uchar *> greyArrayPointers;
    //set up my pointers - an optimisation to point straight to data
    for (n = 0; n < segmentCount; n++)
        greyArrayPointers.append(greyArrays[n]->bits());


    //additions for preview of radial

    int gradientAddition = 0;

    for (int jx = 0; jx < geometry.fwidth; jx++)
        for (int jy = 0; jy < geometry.fheight; jy++)
        {
            high = 128;
            seg = -1;
            for (i = 0; i < segmentCount; i++)
            {
                if (segments[i]->activated)
                {
                    if (previewGradient)
                        gradientAddition = (static_cast<int>(gradientArray->at(jy * geometry.fwidth + jx)));
                    else
                        gradientAddition = 0;

                    temp = static_cast<int>(*((greyArrayPointers[i]) + jy * geometry.fwidth4 + jx));
                    temp += gradientAddition;
                    if (temp > 255) temp = 255;
                    if (temp < 0) temp = 0;

                    if (temp >= high)
                    {
                        high = temp;
                        seg = i;
                    }
                }
            }
            segmentMapBuffer[jy * geometry.fwidth + jx] = seg;
        }



    //Code here is direct VB translation - hence superflous copying of bools!
    mergeMasks = display.showSegments; //bool for show segs in mask mode
    mergeMasks2 = display.showMasks; //bool for show masks in seg mode

    max = geometry.fwidth * geometry.fheight;

    if (project.currentMode() == EditMode::Lock) lockmode = true;
    else lockmode = false;
    if (project.currentMode() == EditMode::Mask) maskmode = true;
    else maskmode = false;
    if (display.showThreshold) greymode = false;
    else greymode = true;

    if (greymode)   // just copy the image
    {
        //but modify for gradient preview
        if (previewGradient)
        {
            uchar * oldData = greyArrays[project.currentSegment()]->bits();
            QImage tempImage(geometry.fwidth, geometry.fheight, QImage::Format_Grayscale8);

            uchar * newData = tempImage.bits();

            for (int jx = 0; jx < geometry.fwidth; jx++)
                for (int jy = 0; jy < geometry.fheight; jy++)
                {
                    invertedpos = (geometry.fheight - 1 - jy) * geometry.fwidth + jx;
                    gradientAddition = (static_cast<int>(gradientArray->at(jy * geometry.fwidth + jx)));

                    int v = oldData[jy * geometry.fwidth4 + jx];
                    v += gradientAddition;
                    if (v > 255) v = 255;
                    if (v < 0) v = 0;
                    newData[jy * geometry.fwidth4 + jx] = static_cast<uchar>(v);
                }
            retThresh = tempImage.convertToFormat(QImage::Format_RGB32);
        }
        else
        {
            retThresh = greyArrays[project.currentSegment()]->convertToFormat(QImage::Format_RGB32); //make sure it's in 32 bit ARGB
        }
    }
    else
    {
        //OK, algorithm is as follows
        //for each point, go through all grey arrays
        //find highest value > 128 (if nothing >= 128 its background)

        //First - set up thresh to correct size
        QImage thresh(geometry.fwidth, geometry.fheight, QImage::Format_RGB32); //set up buffer
        // The loops below write only the colour bytes. Format_RGB32 requires the
        // fourth byte to be 0xFF, and a new QImage leaves it uninitialised.
        thresh.fill(0xFF000000u);

        data = thresh.bits(); //pointer to data

        n = 0;
        for (y = 0; y < geometry.fheight; y++)
            for (x = 0; x < geometry.fwidth; x++)
            {
                invertedpos = (geometry.fheight - 1 - y) * geometry.fwidth + x;
                if (!(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->show))
                {
                    m = n * 4;
                    if (maskmode)
                    {
                        RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[0]);
                        GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[1]);
                        BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[2]);
                    }
                    else
                    {
                        RED(data, m) = static_cast<uchar>(0);
                        GREEN(data, m) = static_cast<uchar>(0);
                        BLUE(data, m) = static_cast<uchar>(0);
                    }
                }
                else
                {
                    m = n * 4;
                    seg = segmentMapBuffer[n];
                    if (lockmode)
                    {
                        if (lockBuffer[invertedpos * 2])   //*2 as these are qint16's. Just look at one byte is fine though - bools!
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->colour[0]) / 3);
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->colour[1]) / 3);
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->colour[2]));
                            }
                            else     //'background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(0);
                                GREEN(data, m) = static_cast<uchar>(0);
                                BLUE(data, m) = static_cast<uchar>(100);
                            }
                        }
                        else
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>(segments[seg]->colour[0]);
                                GREEN(data, m) = static_cast<uchar>(segments[seg]->colour[1]);
                                BLUE(data, m) = static_cast<uchar>(segments[seg]->colour[2]);
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(0);
                                GREEN(data, m) = static_cast<uchar>(0);
                                BLUE(data, m) = static_cast<uchar>(0);
                            }
                        }
                    }
                    else if (maskmode)
                    {
                        if (mergeMasks)
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->colour[0]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[0] / 2));
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->colour[1]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[1] / 2));
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->colour[2]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[2] / 2));
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[2]);
                            }
                        }
                        else
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[2]);
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[2]);
                            }
                        }
                    }
                    else
                    {
                        if (mergeMasks2)   // show masks in seg
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->colour[0]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[0] / 2));
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->colour[1]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[1] / 2));
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->colour[2]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->foreColour[2] / 2));
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->backColour[2]);
                            }
                        }
                        else
                        {
                            //This one is 'normal'
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>(segments[seg]->colour[0]);
                                GREEN(data, m) = static_cast<uchar>(segments[seg]->colour[1]);
                                BLUE(data, m) = static_cast<uchar>(segments[seg]->colour[2]);
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(0);
                                GREEN(data, m) = static_cast<uchar>(0);
                                BLUE(data, m) = static_cast<uchar>(0);
                            }
                        }
                    }
                }
                n++;
            }


        //Curves now
        if (project.currentMode() == EditMode::Curve)  for (sn = 0; sn < curveCount; sn++) drawCurve(project, sn, CurveColours::Curve, project.currentFile(), &thresh);
        else if (project.currentMode() == EditMode::Mask || mergeMasks2)  for (sn = 0; sn < curveCount; sn++) drawCurve(project, sn, CurveColours::None, project.currentFile(), &thresh);
        else for (sn = 0; sn < curveCount; sn++) drawCurve(project, sn, CurveColours::Segment, project.currentFile(), &thresh);

        if (previewGradient) delete gradientArray;
        return thresh;

    }
    if (previewGradient) delete gradientArray;
    return retThresh;

}

//For the label generator percentage system. Chat GPT generated
uint32_t sampleHash(int x, int y, int z)
{
    uint32_t h = static_cast<uint32_t>(x) * 73856093u
                 ^ static_cast<uint32_t>(y) * 19349663u
                 ^ static_cast<uint32_t>(z) * 83492791u;

    h ^= h >> 13;
    h *= 0x85ebca6bu;
    h ^= h >> 16;
    return h;
}

//Modified generateThresh to generate a byte array of segment numbers (=labels for ML)
//A few other simplfications too
QList<LabelledPoint> generateLabels(Project &project, const QList<int> &sliceIndexes, int percentage, const std::function<void(int)> &sliceStarted)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    QByteArray &lockBuffer = project.locks();
    const int segmentCount = project.segmentCount();
    const ProjectGeometry geometry = project.geometry();
    saveLocks(project, project.currentFile());
    // The loop below reads every selected slice, the current one included,
    // through the cache: put this slice's unsaved painting there first.
    saveChangedSliceData(project, project.currentFile());

    //First - work out segments at each point
    QList<LabelledPoint> labels;

    for (const int k : sliceIndexes)
    {
        sliceStarted(k);
        for (int n = 0; n < segmentCount; n++)
        {
            loadSegmentImage(project, k, n);
        }
        loadLocks(project, k);


        QList <uchar *> greyArrayPointers;
        //set up my pointers - an optimisation to point straight to data
        for (int n = 0; n < segmentCount; n++)
            greyArrayPointers.append(greyArrays[n]->bits());

        uchar *ldata = reinterpret_cast<uchar *>(lockBuffer.data()); //ditto locks

        for (int jx = 0; jx < geometry.fwidth; jx++)
            for (int jy = 0; jy < geometry.fheight; jy++)
            {
                if (ldata[((geometry.fheight - jy - 1) * geometry.fwidth + jx) * 2] > 0) //if locked
                {
                    int high = 128;
                    int seg = -1;
                    for (int i = 0; i < segmentCount; i++)
                    {
                        int temp = static_cast<int>(*((greyArrays[i]->bits()) + jy * geometry.fwidth4 + jx));
                        if (temp > 255) temp = 255;
                        if (temp < 0) temp = 0;

                        if (temp >= high)
                        {
                            high = temp;
                            seg = i;
                        }
                    }
                    if (seg != -1)
                    {
                        if (static_cast<int>(sampleHash(jx, jy, k) % 100) < percentage)
                            labels.append(LabelledPoint(jx, jy, k, seg));
                    }
                }
            }
    }

    //Restore data for normal operation
    for (int n = 0; n < segmentCount; n++)
    {
        loadSegmentImage(project, project.currentFile(), n);
    }
    loadLocks(project, project.currentFile());
    return labels;
}





void resetGreyArrays(Project &project)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const int segmentCount = project.segmentCount();
    //the project owns its grey array images (the cache keeps copies of its own)
    qDeleteAll(greyArrays);
    greyArrays.clear();

    if (guiState().active()) clearSliceCache(project);
    for (int i = 0; i < segmentCount; i++) greyArrays.append(nullptr); //sets up segment arrays
}

void alterImage(Project &project, QImage *myimage)
{
    PixelBuffersLocker pixelsLocker(project);
    const ProjectDisplaySettings display = project.displaySettings();
    QImage &colourBuffer = project.colourArray();
    const ProjectGeometry geometry = project.geometry();
//Does ALL preprocessing of image, which has already been loaded from source data
    int i, j, c, c2;
    int minval, maxval;
    int tcwidth, tcheight;
    double addon;
    double subtract;
    double col;
    double col2;
    double  transparencyFactor, opacityFactor;
    QImage thresh;
    QString info;

    minval = display.contrastMin;
    maxval = display.contrastMax;

    if (minval == 255)  minval = 254;

    if (maxval == 0)  maxval = 1;

    if (minval >= maxval)  minval = maxval - 1;


    addon = static_cast<double>(255.) / (static_cast<double>(maxval - minval));

    subtract = static_cast<double>(minval);


    transparencyFactor = static_cast<double>(display.transparency) / static_cast<double>(15);

    opacityFactor = static_cast<double>(15 - display.transparency) / static_cast<double>(15);

    thresh = generateThresh(project); //get threshold image generated and returned

    uchar *colpointer = colourBuffer.bits();
    uchar *outpointer = myimage->bits();
    uchar *threshpointer = thresh.bits();
    c = 0;
    c2 = 0;
    int c3 = 0;
    Q_UNUSED(c3);

    tcwidth = geometry.fwidth * geometry.colMonoScale;
    tcheight = geometry.fheight * geometry.colMonoScale; //now use fwidth, fheight

    if (geometry.greyImage)   //code for GS/Col copied and altered for speed
    {
        for (i = 0; i < tcheight; i++)
        {
            for (j = 0; j < geometry.cwidth; j++)
            {
                c2 = 4 * ((i / geometry.colMonoScale) * geometry.fwidth + j / geometry.colMonoScale);
                c = 4 * (i * geometry.cwidth + j);

                col = ((static_cast<double>(colpointer[i * geometry.cwidth4 + j])) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                col *= transparencyFactor;
                if (j < tcwidth) //deal with edge effects
                    col2 = static_cast<double>(RED(threshpointer, c2)); //threshold array
                else
                    col2 = 0;
                col2 = col + col2 * opacityFactor;
                if (col2 > 255) col2 = 255;
                if (col2 < 0) col2 = 0;
                RED(outpointer, c) = static_cast<uchar>(col2);

                if (j < tcwidth) //deal with edge effects
                    col2 = static_cast<double>(GREEN(threshpointer, c2)); //threshold array
                else
                    col2 = 0;
                col2 = col + col2 * opacityFactor;
                if (col2 > 255) col2 = 255;
                if (col2 < 0) col2 = 0;
                GREEN(outpointer, c) = static_cast<uchar>(col2);

                if (j < tcwidth)   //deal with edge effects
                {
                    col2 = static_cast<double>(BLUE(threshpointer, c2));   //threshold array
                }
                else
                    col2 = 0;
                col2 = col + col2 * opacityFactor;
                if (col2 > 255) col2 = 255;
                if (col2 < 0) col2 = 0;
                BLUE(outpointer, c) = static_cast<uchar>(col2);

                ALPHA(outpointer, c) = 255;
            }
            //now do any extra rows of colour only
        }
        c3 = 0;
        for (i = tcheight; i < geometry.cheight; i++)
            for (j = 0; j < geometry.cwidth; j++)
            {
                c = 4 * (i * geometry.cwidth + j);
                col = ((static_cast<double>(colpointer[i * geometry.cwidth4 + j])) - subtract) * addon;
                col *= transparencyFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                RED(outpointer, c) = static_cast<uchar>(col);
                GREEN(outpointer, c) = static_cast<uchar>(col);
                BLUE(outpointer, c) = static_cast<uchar>(col);
                ALPHA(outpointer, c) = 255;
            }
    }
    else
    {
        for (i = 0; i < tcheight; i++)
        {
            for (j = 0; j < geometry.cwidth; j++)
            {
                c2 = 4 * ((i / geometry.colMonoScale) * geometry.fwidth + j / geometry.colMonoScale);
                c = (i * geometry.cwidth + j) * 4;
                col = ((static_cast<double>(RED(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                if (j < tcwidth) //deal with edge effects
                    col2 = static_cast<double>(RED(threshpointer, c2)); //threshold array
                else
                    col2 = 0;
                col = col * transparencyFactor + col2 * opacityFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                RED(outpointer, c) = static_cast<uchar>(col);

                col = ((static_cast<double>(GREEN(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                if (j < tcwidth) //deal with edge effects
                    col2 = static_cast<double>(GREEN(threshpointer, c2)); //threshold array
                else
                    col2 = 0;
                col = col * transparencyFactor + col2 * opacityFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                GREEN(outpointer, c) = static_cast<uchar>(col);

                col = ((static_cast<double>(BLUE(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                if (j < tcwidth)   //deal with edge effects
                {
                    col2 = static_cast<double>(BLUE(threshpointer, c2));   //threshold array
                }
                else
                    col2 = 0;
                col = col * transparencyFactor + col2 * opacityFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                BLUE(outpointer, c) = static_cast<uchar>(col);

                ALPHA(outpointer, c) = 255;

            }
            //now do any extra rows of colour only
        }
        for (i = tcheight; i < geometry.cheight; i++)
            for (j = 0; j < geometry.cwidth; j++)
            {
                c = (i * geometry.cwidth + j) * 4;
                col = ((static_cast<double>(RED(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                col = col * transparencyFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                RED(outpointer, c) = static_cast<uchar>(col);

                col = ((static_cast<double>(GREEN(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                col = col * transparencyFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                GREEN(outpointer, c) = static_cast<uchar>(col);

                col = ((static_cast<double>(BLUE(colpointer, c))) - subtract) * addon;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                col = col * transparencyFactor;
                if (col > 255) col = 255;
                if (col < 0) col = 0;
                BLUE(outpointer, c) = static_cast<uchar>(col);

                ALPHA(outpointer, c) = 255;

            }
    }
    return;
}




QByteArray doMaskLocking(Project &project)
{
    const ProjectGenerationSettings generation = project.generationSettings();
    PixelBuffersLocker pixelsLocker(project);
    QByteArray &lockBuffer = project.locks();
    QByteArray &maskBuffer = project.masks();
    const QList<Mask *> maskSettings = project.maskSettings();
    const ProjectGeometry geometry = project.geometry();
    //This needs to look through all masks and segments. Any hidden masks and any locked segments shouldn't be written - write in
    //a 1 to the relevent lock entry
    const qsizetype pixelCount = static_cast<qsizetype>(geometry.fwidth) * geometry.fheight;
    QByteArray newlocks(pixelCount, 0);

    if (lockBuffer.size() < pixelCount * 2)
    {
        qCWarning(lcProcessing) << "Cannot calculate mask locking: lock data has"
                                << lockBuffer.size() << "bytes; expected" << pixelCount * 2;
        newlocks.fill(static_cast<char>(255));
        return newlocks;
    }

    if (generation.hiddenMasksLocked && maskBuffer.size() < pixelCount)
    {
        qCWarning(lcProcessing) << "Cannot calculate hidden-mask locking: mask data has"
                                << maskBuffer.size() << "bytes; expected" << pixelCount;
        newlocks.fill(static_cast<char>(255));
        return newlocks;
    }

    int firstInvalidMaskId = -1;
    int invalidMaskPixelCount = 0;
    for (int x = 0; x < geometry.fwidth; x++)
        for (int y = 0; y < geometry.fheight; y++)
        {
            const int hpos = (geometry.fheight - y - 1) * geometry.fwidth + x;
            const int outputPosition = geometry.fwidth * y + x;
            if (lockBuffer[hpos * 2])
                newlocks[outputPosition] = static_cast<char>(255);

            if (generation.hiddenMasksLocked)
            {
                const int maskId = static_cast<quint8>(maskBuffer[hpos]);
                if (maskId >= maskSettings.size() || maskSettings.at(maskId) == nullptr)
                {
                    newlocks[outputPosition] = static_cast<char>(255);
                    invalidMaskPixelCount++;
                    if (firstInvalidMaskId == -1)
                        firstInvalidMaskId = maskId;
                }
                else if (!maskSettings.at(maskId)->show)
                {
                    newlocks[outputPosition] = static_cast<char>(255);
                }
            }
        }

    if (invalidMaskPixelCount > 0)
    {
        qCWarning(lcProcessing) << "Hidden-mask locking found" << invalidMaskPixelCount
                                << "pixels referring to invalid mask IDs; first ID:"
                                << firstInvalidMaskId << "mask settings count:"
                                << maskSettings.size();
    }

    return newlocks;
}
void applyRadial(Project &project, int seg, int fnum, BeamHardening *bh,  bool flag = false)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    const ProjectGeometry geometry = project.geometry();
    //load data for file - can and should assume existing data is safe
    if (!flag) loadSliceData(project, fnum);

    if (segments[seg]->locked) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> dataOriginalVector(geometry.fwidth4 * geometry.fheight);
    uchar *dataOriginal = dataOriginalVector.data();
    memcpy(dataOriginal, data, geometry.fwidth4 * geometry.fheight);

    QByteArray newLocks = doMaskLocking(project);

    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(newLocks[(geometry.fwidth * h + w)]))
                *(data + (geometry.fwidth4 * h + w))
                    = radialPixel(w, h, dataOriginal, &newLocks, bh, geometry);
        }
    if (!flag) saveSegmentImage(project, fnum, seg);
}

//Do LCE - based on makeLinearGreyScale
void applyLce(Project &project, int seg, int fnum, bool flag = false)
{
    const ProjectGenerationSettings generation = project.generationSettings();
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    const ProjectGeometry geometry = project.geometry();
    //load data for file - can and should assume existing data is safe
    if (!flag) loadSliceData(project, fnum);

    if (segments[seg]->locked) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> dataOriginalVector(geometry.fwidth4 * geometry.fheight);
    uchar *dataOriginal = dataOriginalVector.data();
    memcpy(dataOriginal, data, geometry.fwidth4 * geometry.fheight);

    QByteArray newLocks = doMaskLocking(project);

    //ignore inversion - doesn't make sense for LCE
    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(newLocks[(geometry.fwidth * h + w)]))
                *(data + (geometry.fwidth4 * h + w))
                    = lcePixel(w, h, dataOriginal, &newLocks, geometry, generation);
        }
    if (!flag) saveSegmentImage(project, fnum, seg);


}


//Do LCE - based on makeLinearGreyScale
void applyGradient(Project &project, int seg, int fnum)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    const ProjectGeometry geometry = project.geometry();
    //load data for file - can and should assume existing data is safe
    loadSliceData(project, fnum);

    if (segments[seg]->locked) return;

    // A slice where the selected curve has no nodes gets no gradient (indexed as getPointsOnSpline does)
    if (project.curves()[project.selectedCurve()]->splinePoints[fnum * project.slices().zsparsity]->count == 0) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> dataOriginalVector(geometry.fwidth4 * geometry.fheight);
    uchar *dataOriginal = dataOriginalVector.data();
    memcpy(dataOriginal, data, geometry.fwidth4 * geometry.fheight);

    QByteArray newLocks = doMaskLocking(project);

    //getGradientArray uses currentfile - so bodge this
    int oldCurrentFile = project.currentFile();
    project.setCurrentFile(fnum);
    QByteArray *gradientData = getGradientArray(project);
    project.setCurrentFile(oldCurrentFile);

    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(newLocks[(geometry.fwidth * h + w)]))
            {
                int gradientAddition = (static_cast<int>(gradientData->at(h * geometry.fwidth + w)));

                int temp = static_cast<int>(*(data + (geometry.fwidth4 * h + w)));
                temp += gradientAddition;
                if (temp > 255) temp = 255;
                if (temp < 0) temp = 0;

                *(data + (geometry.fwidth4 * h + w)) = static_cast<uchar>(temp);
            }
        }

    delete gradientData;
    saveSegmentImage(project, fnum, seg);
}


void makeLinearGreyScale(Project &project, int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    QImage &colourImage = project.colourArray();
    //load data for file - can and should assume existing data is safe
    if (!flag) loadSliceData(project, fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = project.geometry();

    int r = segments[seg]->linPercent[0];
    int g = segments[seg]->linPercent[1];
    int b = segments[seg]->linPercent[2];
    int glob = segments[seg]->linGlobal;
    if (segments[seg]->locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray newLocks = doMaskLocking(project);


    if (segments[seg]->linInvert)
    {

        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(newLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = static_cast<uchar>(255) - greyScalePixel(w, h, r, g, b, glob, geometry, colourImage);
            }
    }
    else
    {
        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(newLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = greyScalePixel(w, h, r, g, b, glob, geometry, colourImage);
            }
    }

    if (!flag) saveSegmentImage(project, fnum, seg);

}

void makeBlankGreyScale(Project &project, int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const ProjectGeometry geometry = project.geometry();
    Q_UNUSED(flag);
    //load data for file - can and should assume existing data is safe
    loadSegmentImage(project, fnum, seg);
    uchar *data;
    data = greyArrays[seg]->bits();


    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            *(data + (geometry.fwidth4 * h + w)) = 0;
        }

    saveSegmentImage(project, fnum, seg);
}

void makeRangeGreyScale(Project &project, int seg, int fnum, bool flag = false)
{
    const ProjectGenerationSettings generation = project.generationSettings();
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    QImage &colourImage = project.colourArray();
    if (!flag) loadSliceData(project, fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = project.geometry();


    if (segments[seg]->locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray newLocks = doMaskLocking(project);

    int b = segments[seg]->rangeBase;
    int t = segments[seg]->rangeTop;

    //work out centers and gradients
    double c = static_cast<double>(b) + ((static_cast<double>(t) - static_cast<double>(b)) / 2.0);
    double g;
    if (b == t) g = 500;
    else g = (127.0) / ((static_cast<double>(t - b)) / 2.0);

    //ignore invert for range
    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(newLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = rangePixel(w, h, b, t, c, g, seg, geometry, segments, colourImage, generation);
        }
    if (!flag) saveSegmentImage(project, fnum, seg);

}

/**
 *
 * Polynomial generation is a legacy feature. Its constants were fitted by
 * older versions of SPIERSedit and are only ever loaded from their project
 * files; nothing in the current program fits them. A segment created now has
 * PolyScale -1 (and 0 means never fitted), so only segments loaded from an
 * older project carry a usable polynomial.
 *
 **/
bool hasLegacyPolynomial(const Segment *segment)
{
    return segment != nullptr && segment->polyScale != -1.0 && segment->polyScale != 0.0;
}

double calcPoly(unsigned char r, unsigned char g, unsigned char b, Segment *seg)
{
    //Work out result of polynomial on given RGB!

    double result;
    double red, green, blue;
    int n;

    double redp, greenp, bluep; //will be the powers - mult up each time!

    redp = red = static_cast<double>(r);
    greenp = green = static_cast<double>(g);
    bluep = blue = static_cast<double>(b);

    result = seg->polyKall; //start with constant

    // Known slip, deliberately kept: gc and bc should point at PolyGreenConsts
    // and PolyBlueConsts, but every polynomial in existence was made and used
    // with this code. Only older project files reach here (see
    // hasLegacyPolynomial()), and "fixing" it would change their generated
    // segments. Do not change these three lines.
    double *rc = seg->polyRedConsts;
    double *gc = seg->polyRedConsts;
    double *bc = seg->polyRedConsts;

    int check = seg->polyOrder;
    for (n = 0; n < check; n++)
    {
        result += (rc[n] * redp + gc[n] * greenp + bc[n] * bluep);
        //raise powers for next iteration
        greenp *= green;
        redp *= red;
        bluep *= blue;
    }

    return result;
}

uchar polyPixel(int w, int h, int s, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, double polyContrast)
{
    w *= geometry.colMonoScale;
    h *= geometry.colMonoScale;
    int rtot = 0, gtot = 0, btot = 0;
    Segment *seg = segments[s];
    uchar *data = colourImage.bits();

    if (geometry.greyImage)
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                rtot += static_cast<int>(data[n + m * geometry.cwidth4]);
            }
        rtot /= (geometry.colMonoScale * geometry.colMonoScale);
        gtot = rtot;
        btot = rtot;
    }
    else
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                int p = 4 * (n + m * geometry.cwidth);
                rtot += static_cast<int>(RED(data, p));
                gtot += static_cast<int>(GREEN(data, p));
                btot += static_cast<int>(BLUE(data, p));
            }
        rtot /=  (geometry.colMonoScale * geometry.colMonoScale);
        gtot /=  (geometry.colMonoScale * geometry.colMonoScale);
        btot /=  (geometry.colMonoScale * geometry.colMonoScale);
    }

    //have my average RGB values  - work out function!
    int temp = static_cast<int>(128 + calcPoly(static_cast<uchar>(rtot), static_cast<uchar>(gtot), static_cast<uchar>(btot), seg) * polyContrast);

    if (temp < 0) return 0;
    if (temp > 255) return 255;
    return static_cast<uchar>(temp);
}


uchar rangePixel(int w, int h, int bot, int top, double cen, double gra, int seg, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage,
                 const ProjectGenerationSettings &generation)
{
    Q_UNUSED(bot);
    Q_UNUSED(top);

    w *= geometry.colMonoScale;
    h *= geometry.colMonoScale;
    int rtot = 0, gtot = 0, btot = 0;
    int r;
    uchar *data = colourImage.bits();

    if (geometry.greyImage)
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                rtot += static_cast<int>(data[n + m * geometry.cwidth4]);
            }
        rtot /= (geometry.colMonoScale * geometry.colMonoScale);
        r = rtot;
    }
    else
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                int p = 4 * (n + m * geometry.cwidth);
                rtot += static_cast<int>(RED(data, p));
                gtot += static_cast<int>(GREEN(data, p));
                btot += static_cast<int>(BLUE(data, p));
            }
        rtot /=  (geometry.colMonoScale * geometry.colMonoScale);
        gtot /=  (geometry.colMonoScale * geometry.colMonoScale);
        btot /=  (geometry.colMonoScale * geometry.colMonoScale);
        r = (rtot + gtot + btot) / 3;
    }

    //have my average RGB value  - work out function!
    if (generation.rangeHardFill)
    {
        if (r >= segments[seg]->rangeBase && r <= segments[seg]->rangeTop)
            //Fix up any other segs
            return 255;
        else
            return 0;
    }
    else
    {
        double val = 255.0 - gra * qAbs(static_cast<double>(r) - cen);
        if (val < 0) return 0;
        else return static_cast<uchar>(val + .5);
    }
}


/**
 *
 * Legacy polynomial generation, kept so projects from older versions of
 * SPIERSedit still regenerate as they did. Does nothing for a segment without
 * a fitted polynomial (any segment created by the current program).
 *
 **/
void makePolyGreyScale(Project &project, int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<Segment *> segments = project.segments();
    QImage &colourImage = project.colourArray();
    if (!hasLegacyPolynomial(segments[seg])) return;

    const double polyContrast = pow(static_cast<double>(2), segments[seg]->polyContrast) / segments[seg]->polyScale;

    //load data for file - can and should assume existing data is safe
    if (!flag) loadSliceData(project, fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = project.geometry();

    if (segments[seg]->locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray newLocks = doMaskLocking(project);

    if (segments[seg]->linInvert)
    {

        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(newLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = static_cast<uchar>(255) - polyPixel(w, h, seg, geometry, segments, colourImage, polyContrast);
            }
    }
    else
    {
        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(newLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = polyPixel(w, h, seg, geometry, segments, colourImage, polyContrast);
            }
    }
    if (!flag) saveSegmentImage(project, fnum, seg);
}



uchar genPixel(GenerationMethod method, int x, int y, int s, QVector<uchar> *sample, QByteArray *locks, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage,
               const ProjectGenerationSettings &generation)
{
    //generate a pixel using whatever method
    if (method == GenerationMethod::Linear)
    {
        uchar t = greyScalePixel( x,  y,  segments[s]->linPercent[0],
                                  segments[s]->linPercent[1],  segments[s]->linPercent[2],  segments[s]->linGlobal, geometry, colourImage);

        if (segments[s]->linInvert) return 255 - t;
        else return t;
    }

    if (method == GenerationMethod::MachineLearning)
    {
        qCWarning(lcProcessing) << "genPixel: machine learning does not generate pixel by pixel";
    }

    if (method == GenerationMethod::Range)
    {
        int b = segments[s]->rangeBase;
        int t = segments[s]->rangeTop;
        //work out centers and gradients
        double c = static_cast<double>(b) + ((static_cast<double>(t) - static_cast<double>(b)) / 2.0);
        double g;
        if (b == t) g = 500;
        else g = (127.0) / ((static_cast<double>(t - b)) / 2.0);
        uchar t2 = rangePixel(x, y, b, t, c, g, s, geometry, segments, colourImage, generation);
        return t2;
    }

    if (method == GenerationMethod::LCE)
    {
        return lcePixel(x, y, sample->data(), locks, geometry, generation);
    }

    return 0;
}

uchar radialPixel(int w, int h, uchar *originalData, QByteArray *newLocks, BeamHardening *bh, const ProjectGeometry &geometry)
{
    Q_UNUSED(newLocks)

    int val = static_cast<int>(originalData[w + geometry.fwidth4 * h]);

    val += bh->getCorrectionAtWorkingImageCoordinates(w, h, geometry);

    if (val > 255) val = 255;
    if (val < 0) val = 0;
    return static_cast<uchar>(val);

}

uchar lcePixel(int w, int h, uchar *originalData, QByteArray *newLocks, const ProjectGeometry &geometry, const ProjectGenerationSettings &generation)
{

    int val = static_cast<int>(originalData[w + geometry.fwidth4 * h]);


    //work out min, max h and w for loop
    int minw = w - generation.lceRadius;
    if (minw < 0) minw = 0;
    int maxw = w + generation.lceRadius;
    if (maxw >= geometry.fwidth) maxw = geometry.fwidth - 1;
    int minh = h - generation.lceRadius;
    if (minh < 0) minh = 0;
    int maxh = h + generation.lceRadius;
    if (maxh >= geometry.fheight) maxh = geometry.fheight - 1;

    int radiusSquared = generation.lceRadius * generation.lceRadius;
    quint64 count = 0;
    quint64 sum = 0;
    for (int ypos = minh; ypos <= maxh; ypos++)
        for (int xpos = minw; xpos <= maxw; xpos++)
        {
            //Exclude outside radius
            int d0 = ypos - h;
            int d1 = xpos - w;
            if (d0 * d0 + d1 * d1 <= radiusSquared)
            {
                if (!(newLocks->at(ypos * geometry.fwidth + xpos))) // exclude lock-excluded pixels
                {
                    sum += static_cast<quint64>(originalData[ypos * geometry.fwidth4 + xpos]);
                    count++;
                }
            }
        }
    if (count == 0) return static_cast<uchar>(val); //probably impossible?
    int mean = static_cast<int>(sum / count);

    int diff = static_cast<int>(val) - mean;
    int boost = (diff * generation.lceBoost) / 5 + generation.lceAdjust;
    val += boost;
    if (val < 0) return 0;
    if (val > 255) return 255;
    return static_cast<uchar>(val);
}

uchar greyScalePixel(int w, int h, int r, int g, int b, int glob, const ProjectGeometry &geometry, QImage &colourImage)
{
    w *= geometry.colMonoScale;
    h *= geometry.colMonoScale;
    int rtot = 0;
    uchar *data = colourImage.bits();
    int temp;
    if (geometry.greyImage)
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                rtot += static_cast<int>(data[n + m * geometry.cwidth4]) * (glob - 1) / 50;
            }
        temp = rtot / (geometry.colMonoScale * geometry.colMonoScale);
    }
    else
    {
        for (int n = w; n < (w + geometry.colMonoScale); n++)
            for (int m = h; m < (h + geometry.colMonoScale); m++)
            {
                int p = 4 * (n + m * geometry.cwidth);
                rtot += static_cast<int>(RED(data, p)) * r;
                rtot += static_cast<int>(GREEN(data, p)) * g;
                rtot += static_cast<int>(BLUE(data, p)) * b;
            }
        rtot *= glob;
        temp = rtot / (geometry.colMonoScale * geometry.colMonoScale * 10000);
    }


    if (temp < 0) temp = 0;
    if (temp > 255) temp = 255;
    return static_cast<uchar>(temp);
}
