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

#include "project/curve.h"
#include "processing/display.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include "io/fileio.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/histogramview.h"
#include "project/segment.h"

#include <QGraphicsPixmapItem>
#include <QImage>
#include <QColor>
#include <QTime>
#include <QTransform>
#include <math.h>
#include "processing/curves.h"
#include "gui/views/slicescene.h"
#include "gui/views/curvemarkers.h"
#include "gui/views/paintbrush.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/dialogs/mlupdateblockingdialog.h"

#include <QDebug>

//add these to scene at some point!

void SaveMainImage(QString fname)
{
    guiState().mainImage()->pixmap().save(fname);
}


// Calculate the distance between
// point pt and the segment p1 --> p2.

//From http://www.csharphelper.com/howtos/howto_point_segment_distance.html
double FindDistanceToSegment(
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
//        closest = new PointF(p1.X, p1.Y);
        dx = ptx - p1x;
        dy = pty - p1y;
    }
    else if (t > 1)
    {
//        closest = new PointF(p2.X, p2.Y);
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
QByteArray *GetGradientArray()
{
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    PixelBuffersLocker pixelsLocker;
    const QList<Curve *> curves = requireProject()->curves();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const ProjectGeometry geometry = requireProject()->geometry();
    QByteArray* gradientData = new QByteArray(geometry.fheight * geometry.fwidth, 0);

    int curveIndex = requireProject()->selectedCurve();

    if (curveIndex == -1) return gradientData;

    QList<int> xPoints;
    QList<int> yPoints;

    GetPointsOnSpline(curveIndex, &xPoints, &yPoints);

    //qDebug()<<generation.gradientDensity<<generation.gradientMinDist<<generation.gradientMaxDist<<generation.gradientMinDistValue<<generation.gradientMaxDistValue;

    bool insideNeeded = curves[curveIndex]->Filled;

    QByteArray curveInsides(geometry.fwidth * geometry.fheight, 0);
    if (insideNeeded)
    {
        QList<bool> useMasks;
        for (int i = 0; i <= maxUsedMask; i++) useMasks.append(true); //use all - get excluded later
        DrawCurveOutput(curveIndex, requireProject()->currentFile(), (uchar *)curveInsides.data(), &useMasks, false, requireProject()->masks());
    }

    for (int x = 0; x < geometry.fwidth; x++)
        for (int y = 0; y < geometry.fheight; y++)
        {
            int closestDist = 99999;
            for (int i = 0; i < xPoints.count() - 1; i++)
            {


                int dist = (int)(FindDistanceToSegment(x, y, xPoints[i], yPoints[i], xPoints[i + 1], yPoints[i + 1]) + .5);
                if (dist < closestDist) closestDist = dist;

            }

            char v;

            bool amInside = ((uchar)curveInsides.at(y * geometry.fwidth + x) == 255 && insideNeeded);

            if (amInside)
            {
                v = generation.gradientMinDistValue;
            }
            else
            {
                //if (x==0) qDebug()<<closestDist<<generation.gradientMaxDist<<generation.gradientMinDist;
                if (closestDist >= generation.gradientMaxDist)
                    v = (char)generation.gradientMaxDistValue;
                else if (closestDist <= generation.gradientMinDist)
                    v = (char)generation.gradientMinDistValue;
                else
                {
                    // between two values
                    double pos = (double)(closestDist - generation.gradientMinDist) / (double) (generation.gradientMaxDist - generation.gradientMinDist);
                    v = (char)((double)generation.gradientMaxDistValue * pos + (double)generation.gradientMinDistValue * (1 - pos) + .5);
                    //qDebug()<<x<<y<<closestDist<<pos<<v;
                }
            }
            (*gradientData)[y * geometry.fwidth + x] = v;
        }

    return gradientData;
}

QVector<int> GetSegmentMap()
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectGeometry geometry = requireProject()->geometry();
    QVector<int> segMap;

    //First - work out segments at each point
    segMap.resize(geometry.fwidth * geometry.fheight);

    QList <uchar *> GApointers;
    //set up my pointers - an optimisation to point straight to data
    for (int n = 0; n < segmentCount; n++)
        GApointers.append(greyArrays[n]->bits());


    for (int jx = 0; jx < geometry.fwidth; jx++)
        for (int jy = 0; jy < geometry.fheight; jy++)
        {
            int high = 128;
            int seg = -1;

            for (int i = 0; i < segmentCount; i++)
            {
                if (segments[i]->Activated)
                {
                    int temp = (int)  * ((GApointers[i]) + jy * geometry.fwidth4 + jx);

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

QImage GenerateThresh()
{
    PixelBuffersLocker pixelsLocker;
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QVector<int> &segmentMapBuffer = requireProject()->segmentMap();
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
    //Using current settings generate the threshold file for output
    const ProjectGeometry geometry = requireProject()->geometry();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    // Read once: the per-pixel loop below uses it
    const bool previewGradient = guiState().gradientPreview();

//        qDebug()<<"In GT";
    QImage RetThresh;
    uchar *data;
    int temp;
    int sn, n, m, invertedpos, max;
    Q_UNUSED(max);
    int x, y;
    int high, seg, i;
    bool lockmode, maskmode, greymode, MergeMasks, MergeMasks2;

    QByteArray *gradientArray;
    if (previewGradient) gradientArray = GetGradientArray();


    //First - work out segments at each point
    segmentMapBuffer.resize(geometry.fwidth * geometry.fheight);

    QList <uchar *> GApointers;
    //set up my pointers - an optimisation to point straight to data
    for (n = 0; n < segmentCount; n++)
        GApointers.append(greyArrays[n]->bits());


    //additions for preview of radial

    int gradientAddition = 0;

    for (int jx = 0; jx < geometry.fwidth; jx++)
        for (int jy = 0; jy < geometry.fheight; jy++)
        {
            high = 128;
            seg = -1;
            //n=j*4;
            for (i = 0; i < segmentCount; i++)
            {
                if (segments[i]->Activated)
                {
                    if (previewGradient)
                        gradientAddition = ((int)(gradientArray->at(jy * geometry.fwidth + jx)));
                    else
                        gradientAddition = 0;

                    temp = (int)  * ((GApointers[i]) + jy * geometry.fwidth4 + jx);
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
    MergeMasks = display.showSegments; //bool for show segs in mask mode
    MergeMasks2 = display.showMasks; //bool for show masks in seg mode

    max = geometry.fwidth * geometry.fheight;

    if (requireProject()->currentMode() == EditMode::Lock) lockmode = true;
    else lockmode = false;
    if (requireProject()->currentMode() == EditMode::Mask) maskmode = true;
    else maskmode = false;
    if (display.showThreshold) greymode = false;
    else greymode = true;

    if (greymode)   // just copy the image
    {
        //but modify for gradient preview
        if (previewGradient)
        {
            uchar * oldData = greyArrays[requireProject()->currentSegment()]->bits();
            QImage tempImage(geometry.fwidth, geometry.fheight, QImage::Format_Grayscale8);

            uchar * newData = tempImage.bits();

            for (int jx = 0; jx < geometry.fwidth; jx++)
                for (int jy = 0; jy < geometry.fheight; jy++)
                {
                    invertedpos = (geometry.fheight - 1 - jy) * geometry.fwidth + jx;
                    gradientAddition = ((int)(gradientArray->at(jy * geometry.fwidth + jx)));

                    int v = oldData[jy * geometry.fwidth4 + jx];
                    v += gradientAddition;
                    if (v > 255) v = 255;
                    if (v < 0) v = 0;
                    newData[jy * geometry.fwidth4 + jx] = (uchar)v;
                }
            RetThresh = tempImage.convertToFormat(QImage::Format_RGB32);
        }
        else
        {
            RetThresh = greyArrays[requireProject()->currentSegment()]->convertToFormat(QImage::Format_RGB32); //make sure it's in 32 bit ARGB
        }
    }
    else
    {
        //OK, algorithm is as follows
        //for each point, go through all grey arrays
        //find highest value > 128 (if nothing >= 128 its background)

        //First - set up Thresh to correct size
        QImage Thresh(geometry.fwidth, geometry.fheight, QImage::Format_RGB32); //set up buffer
        // The loops below write only the colour bytes. Format_RGB32 requires the
        // fourth byte to be 0xFF, and a new QImage leaves it uninitialised.
        Thresh.fill(0xFF000000u);

        data = Thresh.bits(); //pointer to data

        n = 0;
        for (y = 0; y < geometry.fheight; y++)
            for (x = 0; x < geometry.fwidth; x++)
            {
                invertedpos = (geometry.fheight - 1 - y) * geometry.fwidth + x;
                if (!(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->Show))
                {
                    m = n * 4;
                    if (maskmode)
                    {
                        RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[0]);
                        GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[1]);
                        BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[2]);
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
                            //qDebug()<<"Drawinglock";
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->Colour[0]) / 3);
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->Colour[1]) / 3);
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->Colour[2]));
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
                                RED(data, m) = static_cast<uchar>(segments[seg]->Colour[0]);
                                GREEN(data, m) = static_cast<uchar>(segments[seg]->Colour[1]);
                                BLUE(data, m) = static_cast<uchar>(segments[seg]->Colour[2]);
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
                        if (MergeMasks)
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->Colour[0]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[0] / 2));
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->Colour[1]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[1] / 2));
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->Colour[2]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[2] / 2));
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[2]);
                            }
                        }
                        else
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[2]);
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[2]);
                            }
                        }
                    }
                    else
                    {
                        if (MergeMasks2)   // show masks in seg
                        {
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>((segments[seg]->Colour[0]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[0] / 2));
                                GREEN(data, m) = static_cast<uchar>((segments[seg]->Colour[1]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[1] / 2));
                                BLUE(data, m) = static_cast<uchar>((segments[seg]->Colour[2]) / 2  + (maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->ForeColour[2] / 2));
                            }
                            else     //background - no seg over 128
                            {
                                RED(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[0]);
                                GREEN(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[1]);
                                BLUE(data, m) = static_cast<uchar>(maskSettings[static_cast<quint8>(maskBuffer[invertedpos])]->BackColour[2]);
                            }
                        }
                        else
                        {
                            //This one is 'normal'
                            if (seg >= 0)
                            {
                                RED(data, m) = static_cast<uchar>(segments[seg]->Colour[0]);
                                GREEN(data, m) = static_cast<uchar>(segments[seg]->Colour[1]);
                                BLUE(data, m) = static_cast<uchar>(segments[seg]->Colour[2]);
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
        if (requireProject()->currentMode() == EditMode::Curve)  for (sn = 0; sn < curveCount; sn++) DrawCurve(sn, CurveColours::Curve, requireProject()->currentFile(), &Thresh);
        else if (requireProject()->currentMode() == EditMode::Mask || MergeMasks2)  for (sn = 0; sn < curveCount; sn++) DrawCurve(sn, CurveColours::None, requireProject()->currentFile(), &Thresh);
        else for (sn = 0; sn < curveCount; sn++) DrawCurve(sn, CurveColours::Segment, requireProject()->currentFile(), &Thresh);

        if (previewGradient) delete gradientArray;
        return Thresh;
        //RetThresh = Thresh.scaled(fwidth*ColMonoScale, fheight*ColMonoScale, Qt::IgnoreAspectRatio, Qt::FastTransformation);

    }
    if (previewGradient) delete gradientArray;
    return RetThresh;

}

//For the label generator percentage system. Chat GPT generated
uint32_t SampleHash(int x, int y, int z)
{
    uint32_t h = static_cast<uint32_t>(x) * 73856093u
                 ^ static_cast<uint32_t>(y) * 19349663u
                 ^ static_cast<uint32_t>(z) * 83492791u;

    h ^= h >> 13;
    h *= 0x85ebca6bu;
    h ^= h >> 16;
    return h;
}

//Modified GenerateThresh to generate a byte array of segment numbers (=labels for ML)
//A few other simplfications too
QList<LabelledPoint> GenerateLabels(MainWindow *mw, int percentage)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    SaveLocks(requireProject()->currentFile());
    // The loop below reads every selected slice, the current one included,
    // through the cache: put this slice's unsaved painting there first.
    WriteAllData(requireProject()->currentFile());

    //First - work out segments at each point
    QList<LabelledPoint> labels;

    for (int k = 0; k < slices.files.count(); k++)
    {
        if (mw->SliceSelectorList->item(k)->isSelected())
        {
            MLUpdateBlockingDialog::updateDetailText(QString("Slice %1").arg(k));
            for (int n = 0; n < segmentCount; n++)
            {
                LoadGreyData(k, n);
            }
            LoadLocks(k);


            QList <uchar *> GApointers;
            //set up my pointers - an optimisation to point straight to data
            for (int n = 0; n < segmentCount; n++)
                GApointers.append(greyArrays[n]->bits());

            uchar *ldata = (uchar *) lockBuffer.data(); //ditto locks

            for (int jx = 0; jx < geometry.fwidth; jx++)
                for (int jy = 0; jy < geometry.fheight; jy++)
                {
                    if (ldata[((geometry.fheight - jy - 1) * geometry.fwidth + jx) * 2] > 0) //if locked
                    {
                        //qDebug()<<"Pixel locked "<<k<<jx<<jy;
                        int high = 128;
                        int seg = -1;
                        //n=j*4;
                        for (int i = 0; i < segmentCount; i++)
                        {
                            int temp = (int)  * ((greyArrays[i]->bits()) + jy * geometry.fwidth4 + jx);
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
                            if ((int)(SampleHash(jx, jy, k) % 100) < percentage)
                                labels.append(LabelledPoint(jx, jy, k, seg));
                        }
                    }
                }
        }
    }

    //Restore data for normal operation
    for (int n = 0; n < segmentCount; n++)
    {
        LoadGreyData(requireProject()->currentFile(), n);
    }
    LoadLocks(requireProject()->currentFile());
    return labels;
}


void ClearImages()
{
    //called to reset on a reload
    delete guiState().mainImage();
    delete guiState().scene();
}

void InitImage(QGraphicsView *gv)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    //Set up all display objects after a load
    int i;

//  if (Active==false) return;

    QGraphicsPixmapItem *mainImage = new QGraphicsPixmapItem(slices.files.at(0));
    guiState().setMainImage(mainImage);
    guiState().setScene(new SliceScene);

    //the project owns its grey array images (the cache keeps copies of its own)
    qDeleteAll(greyArrays);
    greyArrays.clear();

    if (guiState().active()) ClearCache();
    for (i = 0; i < segmentCount; i++) greyArrays.append(nullptr); //sets up segment arrays

    // The source image size (the main image's pixmap) is stored by the caller,
    // MainWindow::Start(), together with the working size in one step.

    mainImage->setCursor(Qt::BlankCursor);
    mainImage->setZValue(0);
    guiState().scene()->addItem(mainImage);

    gv->setScene(guiState().scene());
    gv->show();

}


void AlterImage(QImage *myimage)
{
    PixelBuffersLocker pixelsLocker;
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectGeometry geometry = requireProject()->geometry();
//Does ALL preprocessing of image, which has already been loaded from source data
    int i, j, c, c2;
    int minval, maxval;
    int tcwidth, tcheight;
    double addon;
    double subtract;
    double Col;
    double Col2;
    double  Transf, Transf2;
    QImage Thresh;
    QString Info;

    minval = display.contrastMin;
    maxval = display.contrastMax;

    if (minval == 255)  minval = 254;

    if (maxval == 0)  maxval = 1;

    if (minval >= maxval)  minval = maxval - 1;


    addon = static_cast<double>(255.) / (static_cast<double>(maxval - minval));

    subtract = static_cast<double>(minval);


    Transf = static_cast<double>(display.transparency) / static_cast<double>(15);

    Transf2 = static_cast<double>(15 - display.transparency) / static_cast<double>(15);

    Thresh = GenerateThresh(); //get threshold image generated and returned

    uchar *colpointer = colourBuffer.bits();
    uchar *outpointer = myimage->bits();
    uchar *threshpointer = Thresh.bits();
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

                Col = ((static_cast<double>(colpointer[i * geometry.cwidth4 + j])) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                Col *= Transf;
                if (j < tcwidth) //deal with edge effects
                    Col2 = static_cast<double>(RED(threshpointer, c2)); //threshold array
                else
                    Col2 = 0;
                Col2 = Col + Col2 * Transf2;
                if (Col2 > 255) Col2 = 255;
                if (Col2 < 0) Col2 = 0;
                RED(outpointer, c) = static_cast<uchar>(Col2);

                if (j < tcwidth) //deal with edge effects
                    Col2 = static_cast<double>(GREEN(threshpointer, c2)); //threshold array
                else
                    Col2 = 0;
                Col2 = Col + Col2 * Transf2;
                if (Col2 > 255) Col2 = 255;
                if (Col2 < 0) Col2 = 0;
                GREEN(outpointer, c) = static_cast<uchar>(Col2);

                if (j < tcwidth)   //deal with edge effects
                {
                    Col2 = static_cast<double>(BLUE(threshpointer, c2));   //threshold array
                }
                else
                    Col2 = 0;
                Col2 = Col + Col2 * Transf2;
                if (Col2 > 255) Col2 = 255;
                if (Col2 < 0) Col2 = 0;
                BLUE(outpointer, c) = static_cast<uchar>(Col2);

                ALPHA(outpointer, c) = 255;
            }
            //now do any extra rows of colour only
        }
        c3 = 0;
        for (i = tcheight; i < geometry.cheight; i++)
            for (j = 0; j < geometry.cwidth; j++)
            {
                c = 4 * (i * geometry.cwidth + j);
                Col = ((static_cast<double>(colpointer[i * geometry.cwidth4 + j])) - subtract) * addon;
                Col *= Transf;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                RED(outpointer, c) = static_cast<uchar>(Col);
                GREEN(outpointer, c) = static_cast<uchar>(Col);
                BLUE(outpointer, c) = static_cast<uchar>(Col);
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
                Col = ((static_cast<double>(RED(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                if (j < tcwidth) //deal with edge effects
                    Col2 = static_cast<double>(RED(threshpointer, c2)); //threshold array
                else
                    Col2 = 0;
                Col = Col * Transf + Col2 * Transf2;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                RED(outpointer, c) = static_cast<uchar>(Col);

                Col = ((static_cast<double>(GREEN(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                if (j < tcwidth) //deal with edge effects
                    Col2 = static_cast<double>(GREEN(threshpointer, c2)); //threshold array
                else
                    Col2 = 0;
                Col = Col * Transf + Col2 * Transf2;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                GREEN(outpointer, c) = static_cast<uchar>(Col);

                Col = ((static_cast<double>(BLUE(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                if (j < tcwidth)   //deal with edge effects
                {
                    Col2 = static_cast<double>(BLUE(threshpointer, c2));   //threshold array
                }
                else
                    Col2 = 0;
                Col = Col * Transf + Col2 * Transf2;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                BLUE(outpointer, c) = static_cast<uchar>(Col);

                ALPHA(outpointer, c) = 255;

            }
            //now do any extra rows of colour only
        }
        for (i = tcheight; i < geometry.cheight; i++)
            for (j = 0; j < geometry.cwidth; j++)
            {
                c = (i * geometry.cwidth + j) * 4;
                Col = ((static_cast<double>(RED(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                Col = Col * Transf;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                RED(outpointer, c) = static_cast<uchar>(Col);

                Col = ((static_cast<double>(GREEN(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                Col = Col * Transf;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                GREEN(outpointer, c) = static_cast<uchar>(Col);

                Col = ((static_cast<double>(BLUE(colpointer, c))) - subtract) * addon;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                Col = Col * Transf;
                if (Col > 255) Col = 255;
                if (Col < 0) Col = 0;
                BLUE(outpointer, c) = static_cast<uchar>(Col);

                ALPHA(outpointer, c) = 255;

            }
    }
    //myimage->save("d:/test/threstest-myimage.bmp");
    return;
}


void ShowImage(QGraphicsView *gv)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    //qDebug()<<"Here in Graphics View2";
    QTransform identity; //will default to this
    if (guiState().active() == false) return;
    QImage myimage(geometry.cwidth, geometry.cheight, QImage::Format_RGB32);

    //qDebug()<<cwidth;
    //qDebug()<<cheight;

    AlterImage(&myimage); //Preprocess original image (contrast, transparency), add new one
    guiState().mainImage()->setPixmap(QPixmap::fromImage(myimage));

    gv->setSceneRect(myimage.rect()); //keep scene size to this image - in case of curve markers for instance dragging it out
    const double zoom = requireProject()->displaySettings().zoom;
    if (guiState().viewZoom() != zoom)
    {
        gv->setTransform(identity);
        gv->scale(zoom, zoom);
        guiState().setViewZoom(zoom);
    }


    guiState().histogram()->Refresh();

    //Do curve markers

    DrawCurveMarkers(gv->scene());

    MainWindow *mw = static_cast<MainWindow *>(gv->parent()->parent());
    if (geometry.greyImage)
    {
        mw->generationPanel->LinearRedSpinBox->setVisible(false);
        mw->generationPanel->LinearGreenSpinBox->setVisible(false);
        mw->generationPanel->LinearBlueSpinBox->setVisible(false);
    }
    else
    {
        mw->generationPanel->LinearRedSpinBox->setVisible(true);
        mw->generationPanel->LinearGreenSpinBox->setVisible(true);
        mw->generationPanel->LinearBlueSpinBox->setVisible(true);
    }

}


QByteArray DoMaskLocking()
{
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    PixelBuffersLocker pixelsLocker;
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const ProjectGeometry geometry = requireProject()->geometry();
    //This needs to look through all masks and segments. Any hidden masks and any locked segments shouldn't be written - write in
    //a 1 to the relevent lock entry
    const qsizetype pixelCount = static_cast<qsizetype>(geometry.fwidth) * geometry.fheight;
    QByteArray newlocks(pixelCount, 0);

    if (lockBuffer.size() < pixelCount * 2)
    {
        qWarning() << "Cannot calculate mask locking: lock data has"
                   << lockBuffer.size() << "bytes; expected" << pixelCount * 2;
        newlocks.fill(static_cast<char>(255));
        return newlocks;
    }

    if (generation.hiddenMasksLocked && maskBuffer.size() < pixelCount)
    {
        qWarning() << "Cannot calculate hidden-mask locking: mask data has"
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
                else if (!maskSettings.at(maskId)->Show)
                {
                    newlocks[outputPosition] = static_cast<char>(255);
                }
            }
        }

    if (invalidMaskPixelCount > 0)
    {
        qWarning() << "Hidden-mask locking found" << invalidMaskPixelCount
                   << "pixels referring to invalid mask IDs; first ID:"
                   << firstInvalidMaskId << "mask settings count:"
                   << maskSettings.size();
    }

    return newlocks;
}
void ApplyRadial(int seg, int fnum, BeamHardening *bh,  bool flag = false)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectGeometry geometry = requireProject()->geometry();
    //load data for file - can and should assume existing data is safe
    if (!flag) LoadAllData(fnum);

    if (segments[seg]->Locked) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> data_original_vector(geometry.fwidth4 * geometry.fheight);
    uchar *data_original = data_original_vector.data();
    memcpy(data_original, data, geometry.fwidth4 * geometry.fheight);

    QByteArray NewLocks = DoMaskLocking();

    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(NewLocks[(geometry.fwidth * h + w)]))
                *(data + (geometry.fwidth4 * h + w))
                    = RadialPixel(w, h, data_original, &NewLocks, bh, geometry);
        }
    if (!flag) SaveGreyData(fnum, seg);
}

//Do LCE - based on MakeLinearGreyScale
void ApplyLCE(int seg, int fnum, bool flag = false)
{
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectGeometry geometry = requireProject()->geometry();
    //load data for file - can and should assume existing data is safe
    if (!flag) LoadAllData(fnum);

    if (segments[seg]->Locked) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> data_original_vector(geometry.fwidth4 * geometry.fheight);
    uchar *data_original = data_original_vector.data();
    memcpy(data_original, data, geometry.fwidth4 * geometry.fheight);

    QByteArray NewLocks = DoMaskLocking();

    //ignore inversion - doesn't make sense for LCE
    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(NewLocks[(geometry.fwidth * h + w)]))
                *(data + (geometry.fwidth4 * h + w))
                    = LCEPixel(w, h, data_original, &NewLocks, geometry, generation);
        }
    if (!flag) SaveGreyData(fnum, seg);


}


//Do LCE - based on MakeLinearGreyScale
void ApplyGradient(int seg, int fnum)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectGeometry geometry = requireProject()->geometry();
    //load data for file - can and should assume existing data is safe
    LoadAllData(fnum);

    if (segments[seg]->Locked) return;

    // A slice where the selected curve has no nodes gets no gradient (indexed as GetPointsOnSpline does)
    if (requireProject()->curves()[requireProject()->selectedCurve()]->SplinePoints[fnum * requireProject()->slices().zsparsity]->Count == 0) return;
    uchar *data = greyArrays[seg]->bits(); // get data from the grey array

    //make a copy of underlying data
    QVector<uchar> data_original_vector(geometry.fwidth4 * geometry.fheight);
    uchar *data_original = data_original_vector.data();
    memcpy(data_original, data, geometry.fwidth4 * geometry.fheight);

    QByteArray NewLocks = DoMaskLocking();

    //GetGradientArray uses currentfile - so bodge this
    int oldCurrentFile = requireProject()->currentFile();
    requireProject()->setCurrentFile(fnum);
    QByteArray *gradientData = GetGradientArray();
    requireProject()->setCurrentFile(oldCurrentFile);

    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(NewLocks[(geometry.fwidth * h + w)]))
            {
                int gradientAddition = ((int)(gradientData->at(h * geometry.fwidth + w)));

                int temp = (int) *(data + (geometry.fwidth4 * h + w));
                temp += gradientAddition;
                if (temp > 255) temp = 255;
                if (temp < 0) temp = 0;

                *(data + (geometry.fwidth4 * h + w)) = (uchar)temp;
            }
        }

    delete gradientData;
    SaveGreyData(fnum, seg);
}


void MakeLinearGreyScale(int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    QImage &colourImage = requireProject()->colourArray();
    //load data for file - can and should assume existing data is safe
    if (!flag) LoadAllData(fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = requireProject()->geometry();

    int r = segments[seg]->LinPercent[0];
    int g = segments[seg]->LinPercent[1];
    int b = segments[seg]->LinPercent[2];
    int glob = segments[seg]->LinGlobal;
    if (segments[seg]->Locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray NewLocks = DoMaskLocking();


    if (segments[seg]->LinInvert)
    {

        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(NewLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = static_cast<uchar>(255) - GreyScalePixel(w, h, r, g, b, glob, geometry, colourImage);
            }
    }
    else
    {
        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(NewLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = GreyScalePixel(w, h, r, g, b, glob, geometry, colourImage);
            }
    }

    if (!flag) SaveGreyData(fnum, seg);

}

void MakeBlankGreyScale(int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const ProjectGeometry geometry = requireProject()->geometry();
    Q_UNUSED(flag);
    //load data for file - can and should assume existing data is safe
    LoadGreyData(fnum, seg);
    uchar *data;
    data = greyArrays[seg]->bits();


    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            *(data + (geometry.fwidth4 * h + w)) = 0;
        }

    SaveGreyData(fnum, seg);
}

void MakeRangeGreyScale(int seg, int fnum, bool flag = false)
{
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    QImage &colourImage = requireProject()->colourArray();
    if (!flag) LoadAllData(fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = requireProject()->geometry();


    if (segments[seg]->Locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray NewLocks = DoMaskLocking();

    int b = segments[seg]->RangeBase;
    int t = segments[seg]->RangeTop;

    //work out centers and gradients
    double c = static_cast<double>(b) + ((static_cast<double>(t) - static_cast<double>(b)) / 2.0);
    double g;
    if (b == t) g = 500;
    else g = (127.0) / ((static_cast<double>(t - b)) / 2.0);

    //ignore invert for range
    for (int h = 0; h < geometry.fheight; h++)
        for (int w = 0; w < geometry.fwidth; w++)
        {
            if (!(NewLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = RangePixel(w, h, b, t, c, g, seg, geometry, segments, colourImage, generation);
        }
    if (!flag) SaveGreyData(fnum, seg);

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
bool HasLegacyPolynomial(const Segment *segment)
{
    return segment != nullptr && segment->PolyScale != -1.0 && segment->PolyScale != 0.0;
}

double CalcPoly(unsigned char r, unsigned char g, unsigned char b, Segment *seg)
{
    //Work out result of polynomial on given RGB!

    double result;
    double red, green, blue;
    int n;

    double redp, greenp, bluep; //will be the powers - mult up each time!

    redp = red = static_cast<double>(r);
    greenp = green = static_cast<double>(g);
    bluep = blue = static_cast<double>(b);

    result = seg->PolyKall; //start with constant

    // Known slip, deliberately kept: gc and bc should point at PolyGreenConsts
    // and PolyBlueConsts, but every polynomial in existence was made and used
    // with this code. Only older project files reach here (see
    // HasLegacyPolynomial()), and "fixing" it would change their generated
    // segments. Do not change these three lines.
    double *rc = seg->PolyRedConsts;
    double *gc = seg->PolyRedConsts;
    double *bc = seg->PolyRedConsts;

    int check = seg->PolyOrder;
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

uchar PolyPixel(int w, int h, int s, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, double polyContrast)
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
    int temp = static_cast<int>(128 + CalcPoly(static_cast<uchar>(rtot), static_cast<uchar>(gtot), static_cast<uchar>(btot), seg) * polyContrast);

    if (temp < 0) return 0;
    if (temp > 255) return 255;
    return static_cast<uchar>(temp);
}


uchar RangePixel(int w, int h, int bot, int top, double cen, double gra, int seg, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, const ProjectGenerationSettings &generation)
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
        if (r >= segments[seg]->RangeBase && r <= segments[seg]->RangeTop)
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
void MakePolyGreyScale(int seg, int fnum, bool flag = false)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<Segment *> segments = requireProject()->segments();
    QImage &colourImage = requireProject()->colourArray();
    if (!HasLegacyPolynomial(segments[seg])) return;

    const double polyContrast = pow(static_cast<double>(2), segments[seg]->PolyContrast) / segments[seg]->PolyScale;

    //load data for file - can and should assume existing data is safe
    if (!flag) LoadAllData(fnum);
    //after the load: loading a slice sets the source format (greyImage, cwidth4)
    const ProjectGeometry geometry = requireProject()->geometry();

    if (segments[seg]->Locked) return;
    uchar *data;
    data = greyArrays[seg]->bits();

    QByteArray NewLocks = DoMaskLocking();

    if (segments[seg]->LinInvert)
    {

        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(NewLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = static_cast<uchar>(255) - PolyPixel(w, h, seg, geometry, segments, colourImage, polyContrast);
            }
    }
    else
    {
        for (int h = 0; h < geometry.fheight; h++)
            for (int w = 0; w < geometry.fwidth; w++)
            {
                if (!(NewLocks[(geometry.fwidth * h + w)])) *(data + (geometry.fwidth4 * h + w)) = PolyPixel(w, h, seg, geometry, segments, colourImage, polyContrast);
            }
    }
    if (!flag) SaveGreyData(fnum, seg);
}



uchar GenPixel(int x, int y, int s, QVector<uchar> *sample, QByteArray *locks, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, const ProjectGenerationSettings &generation)
{
    //generate a pixel using whatever method
    if (g_mainWindow->generationPanel->tabWidget->currentIndex() == 0)
    {
        uchar t = GreyScalePixel( x,  y,  segments[s]->LinPercent[0],
                                  segments[s]->LinPercent[1],  segments[s]->LinPercent[2],  segments[s]->LinGlobal, geometry, colourImage);

        if (segments[s]->LinInvert) return 255 - t;
        else return t;
    }

    if (g_mainWindow->generationPanel->tabWidget->currentIndex() == 1)
    {
        qDebug() << "ERROR!!!";
    }

    if (g_mainWindow->generationPanel->tabWidget->currentIndex() == 2)
    {
        int b = segments[s]->RangeBase;
        int t = segments[s]->RangeTop;
        //work out centers and gradients
        double c = static_cast<double>(b) + ((static_cast<double>(t) - static_cast<double>(b)) / 2.0);
        double g;
        if (b == t) g = 500;
        else g = (127.0) / ((static_cast<double>(t - b)) / 2.0);
        uchar t2 = RangePixel(x, y, b, t, c, g, s, geometry, segments, colourImage, generation);
        return t2;
    }

    if (g_mainWindow->generationPanel->tabWidget->currentIndex() == 3)
    {
        return LCEPixel(x, y, sample->data(), locks, geometry, generation);
    }

    return 0;
}

uchar RadialPixel(int w, int h, uchar *original_data, QByteArray *new_locks, BeamHardening *bh, const ProjectGeometry &geometry)
{
    Q_UNUSED(new_locks)

    int val = (int)original_data[w + geometry.fwidth4 * h];

    val += bh->GetCorrectionAtWorkingImageCoordinates(w, h, geometry);

    if (val > 255) val = 255;
    if (val < 0) val = 0;
    return (uchar) val;

}

uchar LCEPixel(int w, int h, uchar *original_data, QByteArray *new_locks, const ProjectGeometry &geometry, const ProjectGenerationSettings &generation)
{

    int val = (int)original_data[w + geometry.fwidth4 * h];


    //work out min, max h and w for loop
    int minw = w - generation.lceRadius;
    if (minw < 0) minw = 0;
    int maxw = w + generation.lceRadius;
    if (maxw >= geometry.fwidth) maxw = geometry.fwidth - 1;
    int minh = h - generation.lceRadius;
    if (minh < 0) minh = 0;
    int maxh = h + generation.lceRadius;
    if (maxh >= geometry.fheight) maxh = geometry.fheight - 1;

    int radius_squared = generation.lceRadius * generation.lceRadius;
    quint64 count = 0;
    quint64 sum = 0;
    for (int ypos = minh; ypos <= maxh; ypos++)
        for (int xpos = minw; xpos <= maxw; xpos++)
        {
            //Exclude outside radius
            int d0 = ypos - h;
            int d1 = xpos - w;
            if (d0 * d0 + d1 * d1 <= radius_squared)
            {
                if (!(new_locks->at(ypos * geometry.fwidth + xpos))) // exclude lock-excluded pixels
                {
                    sum += static_cast<quint64>(original_data[ypos * geometry.fwidth4 + xpos]);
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

uchar GreyScalePixel(int w, int h, int r, int g, int b, int glob, const ProjectGeometry &geometry, QImage &colourImage)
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
