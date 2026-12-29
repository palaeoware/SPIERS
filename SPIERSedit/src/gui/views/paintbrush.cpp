/**
 * @file
 * Source: Paint Brush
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

#include "app/failurereport.h"
#include "project/mask.h"
#include "gui/views/paintbrush.h"
#include "app/guistate.h"
#include "project/projectmanager.h"
#include "app/globals.h"
#include "processing/display.h"
#include "project/segment.h"
#include "stdlib.h"
#include "gui/mainwindow/mainwindow.h"
#include "ml/mlinterface.h"
#include <math.h>
#include "gui/views/slicescene.h"  //for the scene
#include <QPen>
#include <QGraphicsView>
#include <QInputDialog>


/**
 *
 * GuiState's brush: one for the run, made on first use (the GuiState
 * instance is made the same way). Defined here so that guistate.cpp, which
 * the unit tests build without Qt Widgets, needs no widget headers.
 *
 **/
PaintBrush &GuiState::brush()
{
    static PaintBrush brush;
    return brush;
}

PaintBrush::PaintBrush()
{
    resize(5, PaintBrush::Shape::Square, 0);
}

PaintBrush::~PaintBrush()
//destructor - probably not needed
{
    return;
}

PaintBrush::Shape PaintBrush::shapeFor(bool square, bool threeD)
{
    if (threeD) return square ? Shape::Cube : Shape::Ball;
    return square ? Shape::Square : Shape::Round;
}

void PaintBrush::resize(int size, Shape shape, double offset)
//set up the brush - size is radius
{
    const ProjectPtr project = requireProject();
    // On the slice being edited a round 3D brush paints what the 2D round brush does. From size 4 up the 2D rule
    // (pixel centres inside the radius) gives the same pixels as the 3D rule (half a pixel or more inside); at
    // sizes 2 and 3 the 2D brush has hand-drawn shapes, which suit a small brush, so use them here too.
    if (shape == Shape::Ball && offset == 0.0 && size <= 3)
    {
        resize(size, Shape::Round, 0.0);
        for (int i = 0; i < Dist.count(); i++) Dist[i] = 0; //no soft edge in 3D, as below
        return;
    }

    int x, y;
    int d = size * size;
    int d2;
    bool flag;
    Radius = size;
    //clear everything
    Xpos.clear();
    Ypos.clear();
    Soft.clear();
    PixelCount = 0;
    LeftLinesX.clear();
    RightLinesX.clear();
    TopLinesX.clear();
    BottomLinesX.clear();
    LeftLinesY.clear();
    RightLinesY.clear();
    TopLinesY.clear();
    BottomLinesY.clear();
    LeftLinesCount = 0;
    RightLinesCount = 0;
    TopLinesCount = 0;
    BottomLinesCount = 0;

    if (shape == Shape::Square)
    {
        for (x = 0 - (size - 1); x < size; x++)
            for (y = 0 - (size - 1); y < size; y++)
            {
                if (x == (0 - (size - 1)))
                {
                    LeftLinesX << x;
                    LeftLinesY << y;
                    LeftLinesCount++;
                }
                if (x >= (size - 1))
                {
                    RightLinesX << x;
                    RightLinesY << y;
                    RightLinesCount++;
                }
                Xpos << x;
                Ypos << y;
                PixelCount++;
            }

        //now put in tops and bottoms
        for (x = 0 - (size - 1); x < size; x++)
        {
            TopLinesX << x;
            TopLinesY << (0 - (size - 1));
            TopLinesCount++;
            BottomLinesX << x;
            BottomLinesY << (size - 1);
            BottomLinesCount++;
        }

        //soft edge dist array
        Dist.clear();
        for (int i = 0; i < PixelCount; i++)
            Dist.append(qMax(qAbs(Xpos[i]), qAbs(Ypos[i])));

    }
    else if (shape == Shape::Round)
    {
        //do special cases
        if (size == 2)
        {
            //cross
            LeftLinesX << -1;
            LeftLinesY << 0;
            LeftLinesCount++;
            LeftLinesX << 0;
            LeftLinesY << 1;
            LeftLinesCount++;
            LeftLinesX << 0;
            LeftLinesY << -1;
            LeftLinesCount++;
            RightLinesX << 1;
            RightLinesY << 0;
            RightLinesCount++;
            RightLinesX << 0;
            RightLinesY << 1;
            RightLinesCount++;
            RightLinesX << 0;
            RightLinesY << -1;
            RightLinesCount++;
            TopLinesX << 0;
            TopLinesY << -1;
            TopLinesCount++;
            TopLinesX << -1;
            TopLinesY << 0;
            TopLinesCount++;
            TopLinesX << 1;
            TopLinesY << 0;
            TopLinesCount++;
            BottomLinesX << 0;
            BottomLinesY << 1;
            BottomLinesCount++;
            BottomLinesX << -1;
            BottomLinesY << 0;
            BottomLinesCount++;
            BottomLinesX << 1;
            BottomLinesY << 0;
            BottomLinesCount++;
            Xpos << 0;
            Ypos << -1;
            Xpos << 0;
            Ypos << 0;
            Xpos << 0;
            Ypos << 1;
            Xpos << -1;
            Ypos << 0;
            Xpos << 1;
            Ypos << 0;
            PixelCount = 5;
        }
        else if (size == 3)
        {
            //cross
            LeftLinesX << -1;
            LeftLinesY << -2;
            LeftLinesCount++;
            LeftLinesX << -2;
            LeftLinesY << -1;
            LeftLinesCount++;
            LeftLinesX << -2;
            LeftLinesY << 0;
            LeftLinesCount++;
            LeftLinesX << -2;
            LeftLinesY << 1;
            LeftLinesCount++;
            LeftLinesX << -1;
            LeftLinesY << 2;
            LeftLinesCount++;

            RightLinesX << 1;
            RightLinesY << -2;
            RightLinesCount++;
            RightLinesX << 2;
            RightLinesY << -1;
            RightLinesCount++;
            RightLinesX << 2;
            RightLinesY << 0;
            RightLinesCount++;
            RightLinesX << 2;
            RightLinesY << 1;
            RightLinesCount++;
            RightLinesX << 1;
            RightLinesY << 2;
            RightLinesCount++;

            TopLinesX << -2;
            TopLinesY << -1;
            TopLinesCount++;
            TopLinesX << -1;
            TopLinesY << -2;
            TopLinesCount++;
            TopLinesX << 0;
            TopLinesY << -2;
            TopLinesCount++;
            TopLinesX << 1;
            TopLinesY << -2;
            TopLinesCount++;
            TopLinesX << 2;
            TopLinesY << -1;
            TopLinesCount++;

            BottomLinesX << -2;
            BottomLinesY << 1;
            BottomLinesCount++;
            BottomLinesX << -1;
            BottomLinesY << 2;
            BottomLinesCount++;
            BottomLinesX << 0;
            BottomLinesY << 2;
            BottomLinesCount++;
            BottomLinesX << 1;
            BottomLinesY << 2;
            BottomLinesCount++;
            BottomLinesX << 2;
            BottomLinesY << 1;
            BottomLinesCount++;

            Xpos << -2;
            Ypos << -1;
            Xpos << -2;
            Ypos << 0;
            Xpos << -2;
            Ypos << 1;
            Xpos << 2;
            Ypos << -1;
            Xpos << 2;
            Ypos << 0;
            Xpos << 2;
            Ypos << 1;
            for (int i = 0; i < 5; i++)
            {
                Xpos << 1;
                Ypos << i - 2;
                Xpos << 0;
                Ypos << i - 2;
                Xpos << -1;
                Ypos << i - 2;
            }
            PixelCount = 21;
        }

        else
        {
            for (y = 0 - (size - 1); y < size; y++)
            {
                flag = false;
                for (x = 0 - (size - 1); x < size; x++)
                {
                    //work out distance
                    d2 = y * y + x * x;
                    if (d2 < d)   //inside
                    {
                        if (!flag)   //first one
                        {
                            LeftLinesX << x;
                            LeftLinesY << y;
                            LeftLinesCount++;
                            flag = true;
                        }
                        Xpos << x;
                        Ypos << y;
                        PixelCount++;
                    }
                    else if (flag)     //run off end - LAST pixel should be edge
                    {
                        flag = false;
                        RightLinesX << (x - 1);
                        RightLinesY << y;
                        RightLinesCount++;
                    }
                }
                //if flag is still true need to set right still
                if (flag)
                {
                    RightLinesX << (x - 1);
                    RightLinesY << y;
                    RightLinesCount++;
                    flag = true;
                }

            }

            //run loop again other way round to do top and bottom
            for (x = 0 - (size - 1); x < size; x++)
            {
                flag = false;
                for (y = 0 - (size - 1); y < size; y++)
                {
                    //work out distance
                    d2 = y * y + x * x;
                    if (d2 < d)   //inside
                    {
                        if (!flag)   //first one
                        {
                            TopLinesX << x;
                            TopLinesY << y;
                            TopLinesCount++;
                            flag = true;
                        }
                    }
                    else if (flag)     //run off end - LAST pixel should be edge
                    {
                        flag = false;
                        BottomLinesX << x;
                        BottomLinesY << (y - 1);
                        BottomLinesCount++;
                    }
                }
                //if flag is still true need to set right still
                if (flag)
                {
                    BottomLinesX << x;
                    BottomLinesY << (y - 1);
                    BottomLinesCount++;
                    flag = true;
                }

            }
        }

        //soft edge dist array
        Dist.clear();
        for (int i = 0; i < PixelCount; i++)
            Dist.append(sqrt(static_cast<double>(Xpos[i]*Xpos[i] + Ypos[i]*Ypos[i])));

    }
    else if (shape == Shape::Cube || shape == Shape::Ball)
    {
        //3d shapes
        ThreeDBrushPixels(&Xpos, &Ypos, &PixelCount, offset, shape);

        const ProjectBrushSettings brushSettings = project->brushSettings();
        int max = qMax(qMax(brushSettings.size, brushSettings.sizeY), brushSettings.sizeZ);

        //do vertical sweeps first
        for (int x = 0 - max; x < max; x++)
        {
            QList <int> TY;
            int i = -1;
            while ((i = Xpos.indexOf(x, i + 1)) != -1) TY.append(Ypos[i]);

            if (TY.count())
            {
                std::sort(TY.begin(), TY.end()); //replaced qSort
                bool on = false;
                int last = TY[0] - 2;
                foreach (int y, TY)
                {
                    if (y != last + 1)
                    {
                        //top line
                        TopLinesX << x;
                        TopLinesY << y;
                        TopLinesCount++;
                        if (on)   //also need to close last one
                        {
                            BottomLinesX << x;
                            BottomLinesY << last;
                            BottomLinesCount++;
                        }
                    }
                    last = y;
                    on = true;
                }
                //and closing line
                BottomLinesX << x;
                BottomLinesY << last;
                BottomLinesCount++;
            }
        }

        //Now horizontal
        for (int y = 0 - max; y < max; y++)
        {
            QList <int> TX;
            int i = -1;
            while ((i = Ypos.indexOf(y, i + 1)) != -1) TX.append(Xpos[i]);

            if (TX.count())
            {
                std::sort(TX.begin(), TX.end());

                bool on = false;
                int last = TX[0] - 2;
                foreach (int x, TX)
                {
                    if (x != last + 1)
                    {
                        //left line
                        LeftLinesX << x;
                        LeftLinesY << y;
                        LeftLinesCount++;
                        if (on)   //also need to close last one
                        {
                            RightLinesX << last;
                            RightLinesY << y;
                            RightLinesCount++;
                        }
                    }
                    last = x;
                    on = true;
                }
                //and closing
                RightLinesX << last;
                RightLinesY << y;
                RightLinesCount++;
            }
        }

        //soft edge dist array
        Dist.clear();
        for (int i = 0; i < PixelCount; i++)
            Dist.append(0); //might have to be a high number - but essentially we want to disable soft brushing

    }
    else
    {
        reportProgramError(QStringLiteral("Resize brush: unknown brush shape. The brush paints nothing."));
    }

}

namespace
{
constexpr int COVERAGE_STEPS = 256; /// Strips used to measure a pixel's area inside a disc

/// Length of [low, high] inside [-half, half]
double overlap(double low, double high, double half)
{
    return qMax(0.0, qMin(high, half) - qMax(low, -half));
}

/**
 *
 * The fraction of the pixel centred at (x, y), a unit square, that lies
 * inside the disc of @p radius centred on (0, 0): 1 or 0 when the pixel is
 * wholly inside or outside, otherwise measured in thin vertical strips.
 *
 **/
double discCoverage(int x, int y, double radius)
{
    const double radiusSquared = radius * radius;
    const double nearX = qMax(0.0, qAbs(x) - 0.5);
    const double nearY = qMax(0.0, qAbs(y) - 0.5);
    const double farX = qAbs(x) + 0.5;
    const double farY = qAbs(y) + 0.5;
    if (farX * farX + farY * farY <= radiusSquared) return 1.0;
    if (nearX * nearX + nearY * nearY >= radiusSquared) return 0.0;
    double area = 0.0;
    for (int step = 0; step < COVERAGE_STEPS; step++)
    {
        const double stripX = x - 0.5 + (step + 0.5) / COVERAGE_STEPS;
        const double rest = radiusSquared - stripX * stripX;
        if (rest > 0.0) area += overlap(y - 0.5, y + 0.5, sqrt(rest));
    }
    return area / COVERAGE_STEPS;
}

/**
 *
 * True for the pixels of the 2D round brush's hand-drawn shapes: a cross at
 * size 2, a 5 x 5 square without its corners at size 3 (and everything at
 * other sizes, which have none).
 *
 **/
bool insideSmallRound(int x, int y, int size)
{
    if (size == 2) return qAbs(x) + qAbs(y) <= 1;
    if (size == 3) return qAbs(x) <= 2 && qAbs(y) <= 2 && !(qAbs(x) == 2 && qAbs(y) == 2);
    return true;
}

/// The fraction of the pixel centred at (x, y) inside the square of half-width @p half centred on (0, 0)
double squareCoverage(int x, int y, double half)
{
    return overlap(x - 0.5, x + 0.5, half) * overlap(y - 0.5, y + 0.5, half);
}
}

/**
 *
 * The 3D brush is centred on the clicked pixel's centre. The ball's radius is
 * the brush size in working pixels; the cube's half-width is size - 0.5 (and
 * it is as deep as it is wide). On the clicked slice each paints what the 2D
 * brush of that shape paints. This gives the section of the shape on a slice
 * @p offset slices away (in stretch units), in working pixels: the disc's
 * radius, or the square's half-width; 0 or less when the slice is outside
 * the shape. Distances across slices are compared in mm: pixPerMM is source
 * pixels per mm (a working pixel is colMonoScale source pixels) and
 * slicePerMM is slices per mm. (This used to multiply by pixPerMM where it
 * divides, which made the ball pixPerMM squared times too deep.)
 *
 **/
double PaintBrush::threeDBrushSection(double offset, Shape shape) const
{
    const ProjectPtr project = requireProject();
    const ProjectGeometry geometry = project->geometry();
    // An uncalibrated value (0 or less) counts as 1 per mm
    const double pixelsPerMM = project->pixPerMM() > 0.0 ? project->pixPerMM() : 1.0;
    const double slicesPerMM = project->slicePerMM() > 0.0 ? project->slicePerMM() : 1.0;
    const double mmPerWorkingPixel = static_cast<double>(geometry.colMonoScale) / pixelsPerMM;
    const double distance = qAbs(offset) / slicesPerMM;                            // mm
    const int size = project->brushSettings().size;
    if (shape == Shape::Cube)
    {
        const double half = size - 0.5;                                            // working pixels
        // A slice exactly on the cube's face is inside (allow for rounding in the mm conversion)
        return distance <= half * mmPerWorkingPixel * (1.0 + 1e-9) ? half : 0.0;
    }
    const double radius = static_cast<double>(size) * mmPerWorkingPixel;         // mm
    if (distance >= radius)
    {
        return 0.0;
    }
    return sqrt(radius * radius - distance * distance) / mmPerWorkingPixel;
}

/// The fraction of the pixel (x, y) from the centre inside a 3D brush section of the given size
static double sectionCoverage(int x, int y, double section, PaintBrush::Shape shape)
{
    return shape == PaintBrush::Shape::Cube ? squareCoverage(x, y, section) : discCoverage(x, y, section);
}

bool PaintBrush::threeDBrushReaches(double offset, Shape shape) const
{
    // The slice gets a pixel if half or more of the centre pixel is inside the section
    const double section = threeDBrushSection(offset, shape);
    return section > 0.0 && sectionCoverage(0, 0, section, shape) >= 0.5;
}

void PaintBrush::ThreeDBrushPixels(QList <int> *X, QList <int> *Y, int *PointCount, double offset, Shape shape)
{
    const ProjectPtr project = requireProject();
    //returns the pixels of the 3D brush's section on a slice offset slices away (in stretch units), about the
    //clicked pixel: those with half or more of their area inside the section, so the footprint is symmetric.
    //A small ball (sizes 2 and 3) paints its hand-drawn shape on the clicked slice (see resize()), and no
    //other slice paints beyond it
    const double section = threeDBrushSection(offset, shape);
    const int size = project->brushSettings().size;
    if (section > 0.0)
    {
        const int reach = static_cast<int>(ceil(section)) + 1;
        for (int y = -reach; y <= reach; y++)
        {
            for (int x = -reach; x <= reach; x++)
            {
                if (sectionCoverage(x, y, section, shape) >= 0.5 && (shape != Shape::Ball || insideSmallRound(x, y, size)))
                {
                    *X << x;
                    *Y << y;
                }
            }
        }
    }

    *PointCount = X->count();
}


void PaintBrush::Brush_Flag_Restart()
{
    RestartFlag = true;
}


bool PaintBrush::draw(int x, int y)
//Draw the lines onto the graphicsscene
//returns true if anything drawn, otherwise false (allows cursor to change)
{
    const ProjectPtr project = requireProject();
    const ProjectGeometry geometry = project->geometry();
    int n;
    bool NoRecreateFlag = false;
    QPen MyPen;
    qreal rcms = static_cast<qreal>(geometry.colMonoScale);
    qreal rx1, rx2, ry1, ry2;
    int lx, ly;

    if (guiState().active() == false) return false;
    QGraphicsLineItem *temp;
    MyPen.setCosmetic(true);
    MyPen.setColor(QColor(102, 153, 255));
    MyPen.setWidth(2);

    //first check to see if we need to recreate or just move lines
    if (LineList.count() == TopLinesCount + BottomLinesCount + LeftLinesCount + RightLinesCount) NoRecreateFlag = true;
    if (RestartFlag) NoRecreateFlag = false; //on a reload you need to redo it all - no lines left!

    if (NoRecreateFlag) for (n = 0; n < LineList.count(); n++) LineList[n]->setVisible(false);


    //remove list
    if (!NoRecreateFlag)
    {
        if (!RestartFlag) qDeleteAll(LineList.begin(), LineList.end());
        LineList.clear();
        //remove all line items from scene
        if (!RestartFlag) foreach (temp, LineList)
            {
                guiState().scene()->removeItem(temp);
            }
    }
    RestartFlag = false;

    int counter = 0;
    for (n = 0; n < LeftLinesCount; n++)
    {
        lx = LeftLinesX[n] + (x / geometry.colMonoScale);
        ly = LeftLinesY[n] + (y / geometry.colMonoScale);

        if (lx >= 0 && lx < (geometry.fwidth) && ly >= 0 && ly < (geometry.fheight))   //pixel is in range
        {
            rx1 = static_cast<qreal>(lx) * rcms;
            rx2 = rx1;
            ry1 = static_cast<qreal>(ly) * rcms;
            ry2 = (static_cast<qreal>(ly) + 1) * rcms;
            if (NoRecreateFlag)
            {
                LineList[counter]->setLine (rx1, ry1, rx2, ry2);
                LineList[counter++]->setVisible(true);
            }
            else
            {
                temp = guiState().scene()->addLine( rx1, ry1, rx2, ry2, MyPen);
                temp->setZValue(1);
                LineList.append(temp);
            }
        }
    }

    for (n = 0; n < RightLinesCount; n++)
    {
        lx = RightLinesX[n] + (x / geometry.colMonoScale);
        ly = RightLinesY[n] + (y / geometry.colMonoScale);

        if (lx >= 0 && lx < (geometry.fwidth) && ly >= 0 && ly < (geometry.fheight))   //pixel is in range
        {
            rx1 = (static_cast<qreal>(lx) + 1) * rcms;
            rx2 = rx1;
            ry1 = static_cast<qreal>(ly) * rcms;
            ry2 = (static_cast<qreal>(ly) + 1) * rcms;
            if (NoRecreateFlag)
            {
                LineList[counter]->setLine (rx1, ry1, rx2, ry2);
                LineList[counter++]->setVisible(true);
            }
            else
            {
                temp = guiState().scene()->addLine( rx1, ry1, rx2, ry2, MyPen);
                temp->setZValue(1);
                LineList.append(temp);
            }
        }
    }

    for (n = 0; n < BottomLinesCount; n++)
    {
        lx = BottomLinesX[n] + (x / geometry.colMonoScale);
        ly = BottomLinesY[n] + (y / geometry.colMonoScale);

        if (lx >= 0 && lx < (geometry.fwidth) && ly >= 0 && ly < (geometry.fheight))   //pixel is in range
        {
            rx1 = static_cast<qreal>(lx) * rcms;
            rx2 = (static_cast<qreal>(lx) + 1) * rcms;
            ry1 = (static_cast<qreal>(ly) + 1) * rcms;
            ry2 = ry1;
            if (NoRecreateFlag)
            {
                LineList[counter]->setLine (rx1, ry1, rx2, ry2);
                LineList[counter++]->setVisible(true);
            }
            else
            {
                temp = guiState().scene()->addLine( rx1, ry1, rx2, ry2, MyPen);
                temp->setZValue(1);
                LineList.append(temp);
            }
        }
    }

    for (n = 0; n < TopLinesCount; n++)
    {
        lx = TopLinesX[n] + (x / geometry.colMonoScale);
        ly = TopLinesY[n] + (y / geometry.colMonoScale);

        if (lx >= 0 && lx < (geometry.fwidth) && ly >= 0 && ly < (geometry.fheight))   //pixel is in range
        {
            rx1 = static_cast<qreal>(lx) * rcms;
            rx2 = (static_cast<qreal>(lx) + 1) * rcms;
            ry1 = (static_cast<qreal>(ly)) * rcms;
            ry2 = ry1;
            if (NoRecreateFlag)
            {
                LineList[counter]->setLine (rx1, ry1, rx2, ry2);
                LineList[counter++]->setVisible(true);
            }
            else
            {
                temp = guiState().scene()->addLine( rx1, ry1, rx2, ry2, MyPen);
                temp->setZValue(1);
                LineList.append(temp);
            }
        }
    }

    return true;

}

void PaintBrush::brighten(int x, int y, int segment, int effect)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QList<QImage *> &greyArrays = project->greyArrays();
    QByteArray &dirtyBuffer = project->dirtyPixels();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    const ProjectGeometry geometry = project->geometry();
    //qDebug()<<x<<y<<segment<<effect;
    int n;
    int soft_effect = 10 - g_mainWindow->mainToolboxPanel->SpinSoft->value();
    //work out real values for this
    int soft_start = static_cast<int>((static_cast<double>(soft_effect)   * static_cast<double>(Radius) / 10.0));
    //soft_start is distance out if pixels for softing to start
    uchar *data;
    int pos;
    int val;
    int xoff, yoff;
    int ax, ay;
    int high, seg, temp;
    double divisor = static_cast<double>(Radius) - static_cast<double>(soft_start);
    int act_effect = effect; // won't get changed if no soft-brushing

    if (segments[segment]->Locked) return;
    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;
    data = greyArrays[segment]->bits();
    bool flag = false;
    for (n = 0; n < segmentCount; n++) if (segments[n]->Locked)flag = true;
    for (n = 0; n < PixelCount; n++)
    {
        ay = Ypos[n] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[n] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {
                        pos = ay * geometry.fwidth + ax;
                        int pos4 = ay * geometry.fwidth4 + ax;
                        //work out distance

                        if (soft_effect != 10)
                        {
                            if (Dist[n] > soft_start) //Will be a soft_effect
                                act_effect = static_cast<int>(static_cast<double>(effect) * (static_cast<double>(divisor - (Dist[n] - soft_start))) / divisor);
                            else
                                act_effect = effect;
                        }

                        if (dirtyBuffer.at(pos) < qAbs(act_effect))
                        {
                            if (flag)
                            {
                                //this stuff checks for locked segments - can't do brightening if there's a locked segment assigned to here!
                                high = 128;
                                seg = -1;
                                bool sflag = false;
                                for (int i = 0; i < segmentCount; i++)
                                {
                                    if (segments[i]->Activated)
                                    {
                                        temp = static_cast<int>(*((greyArrays[i]->bits()) + pos4));
                                        if (temp >= high)
                                        {
                                            high = temp;
                                            seg = i;
                                            sflag = segments[seg]->Locked;
                                        }
                                    }
                                }
                                if (sflag) dirtyBuffer[pos] = effect;
                                else
                                {
                                    val = static_cast<int>(data[pos4]);
                                    if (act_effect < 0)
                                    {
                                        val += act_effect + dirtyBuffer.at(pos);
                                        if (val < 0) val = 0;
                                    }
                                    else
                                    {
                                        val += act_effect - dirtyBuffer.at(pos);
                                        if (val > 255) val = 255;
                                    }
                                    data[pos4] = static_cast<uchar>(val);
                                    dirtyBuffer[pos] = static_cast<uchar>(qAbs(act_effect));
                                }
                            }
                            else
                            {
                                val = static_cast<int>(data[pos4]);
                                if (act_effect < 0)
                                    val += act_effect + dirtyBuffer.at(pos);
                                else
                                    val += act_effect - dirtyBuffer.at(pos);
                                if (val > 255) val = 255;
                                else if (val < 0) val = 0;
                                data[pos4] = static_cast<uchar>(val);
                                dirtyBuffer[pos] = static_cast<uchar>(qAbs(act_effect));
                            }
                        }
                    }
            }
    }
    segments[project->currentSegment()]->Dirty = true;
    segments[project->currentSegment()]->UndoDirty = true;
}

void PaintBrush::recalcForML(int x, int y, QByteArray *locks)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QList<QImage *> &greyArrays = project->greyArrays();
    QByteArray &dirtyBuffer = project->dirtyPixels();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    const ProjectGeometry geometry = project->geometry();
    const int currentFile = project->currentFile();
    int n;
    int pos;
    int xoff, yoff;
    int ax, ay;

    //segBuffer is a fixed-size array
    if (segmentCount > static_cast<int>(std::size(segBuffer))) return;

    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;

    for (n = 0; n < PixelCount; n++)
    {
        ay = Ypos[n] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[n] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {
                        pos = ay * geometry.fwidth + ax;
                        int pos4 = ay * geometry.fwidth4 + ax;
                        if (locks->at(pos) == 0)
                        {
                            //no model, failed prediction or visibility changed since training - leave pixel alone
                            if (!g_mainWindow->mlInterface()->GetProbabilitiesAllSegments(ax, ay, currentFile, segBuffer, geometry, segments, segmentCount))
                                continue;
                            for (int i = 0; i < segmentCount; i++)
                            {
                                if (!segments[i]->Locked)
                                {
                                    greyArrays[i]->bits()[pos4] = static_cast<uchar>(segBuffer[i]);
                                    segments[i]->Dirty = true;
                                    segments[i]->UndoDirty = true;
                                }
                            }
                            dirtyBuffer[pos] = 1;
                        }
                    }
            }
    }
    ;

}

void PaintBrush::recalc(int x, int y, int segment, QVector<uchar> *sample, QByteArray *locks)
{
    const ProjectPtr project = requireProject();
    const ProjectGenerationSettings generation = project->generationSettings(); // read once, not per pixel
    PixelBuffersLocker pixelsLocker(*project);
    QList<QImage *> &greyArrays = project->greyArrays();
    QByteArray &dirtyBuffer = project->dirtyPixels();
    const QList<Segment *> segments = project->segments();
    const ProjectGeometry geometry = project->geometry();
    QImage &colourImage = project->colourArray();
    int n;
    uchar *data;
    int pos;
    int xoff, yoff;
    int ax, ay;

    const GenerationMethod method = g_mainWindow->generationPanel->method(); // read once, not per pixel
    if (method == GenerationMethod::MachineLearning) //Special case - recalc for ML - affects all segments
    {
        recalcForML(x, y, locks);
        return;
    }

    if (segments[segment]->Locked) return;
    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;
    data = greyArrays[segment]->bits();
    // Recalc does not skip locked segments
    for (n = 0; n < PixelCount; n++)
    {
        ay = Ypos[n] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[n] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {
                        pos = ay * geometry.fwidth + ax;
                        int pos4 = ay * geometry.fwidth4 + ax;
                        if (locks->at(pos) == 0)
                        {
                            data[pos4] = GenPixel(method, ax, ay, segment, sample, locks, geometry, segments, colourImage, generation);
                            dirtyBuffer[pos] = 1;
                        }
                    }
            }
    }
    segments[segment]->Dirty = true;
    segments[segment]->UndoDirty = true;
}


void PaintBrush::mask(int x, int y, int mask)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QByteArray &maskBuffer = project->masks();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    const ProjectGeometry geometry = project->geometry();
    int n;
    uchar *data;
    int pos;
    int xoff, yoff;
    int ax, ay;
    uchar m = static_cast<uchar>(mask);
    uchar tmp;

    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;
    data = reinterpret_cast<uchar *>(maskBuffer.data());
    for (n = 0; n < PixelCount; n++)
    {
        ay = Ypos[n] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[n] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {
                        pos = ((geometry.fheight - ay - 1) * geometry.fwidth + ax);
                        tmp = data[pos];
                        if (tmp <= maxUsedMask) if ((maskSettings[static_cast<int>(tmp)]->Lock) == false) data[pos] = m;
                    }
            }
    }
    project->setMasksDirty(true);
    project->setMasksUndoDirty(true);
}


void PaintBrush::lock(int x, int y, int effect)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QByteArray &lockBuffer = project->locks();
    const ProjectGeometry geometry = project->geometry();
    int n;
    uchar *data;
    int pos;
    int xoff, yoff;
    int ax, ay;

    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;
    data = reinterpret_cast<uchar *>(lockBuffer.data());

    for (n = 0; n < PixelCount; n++)
    {
        ay = Ypos[n] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[n] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {
                        pos = ((geometry.fheight - ay - 1) * geometry.fwidth + ax) * 2;
                        if (effect) data[pos] = 255;
                        else data[pos] = 0;
                    }
            }
    }
    project->setLocksDirty(true);
    project->setLocksUndoDirty(true);
}


void PaintBrush::segment(int x, int y, int effect)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    const ProjectBrushSettings brushSettings = project->brushSettings(); // read once, not per pixel
    QList<QImage *> &greyArrays = project->greyArrays();
    QByteArray &lockBuffer = project->locks();
    QByteArray &maskBuffer = project->masks();
    const QList<Mask *> maskSettings = project->maskSettings();
    const QList<Segment *> segments = project->segments();
    const int maxUsedMask = project->maxUsedMask();
    const int segmentCount = project->segmentCount();
    const ProjectGeometry geometry = project->geometry();
    int n, i, smax;
    uchar max;
    int pos;
    int xoff, yoff;
    int ax, ay;
    uchar tmp;
    uchar *mdata = reinterpret_cast<uchar *>(maskBuffer.data()); //for seg applies mask case
    uchar *ldata = reinterpret_cast<uchar *>(lockBuffer.data()); //ditto locks
    int m, s; //will be mask to apply
    QList <uchar *> data;

    for (n = 0; n < segmentCount; n++) data.append(greyArrays[n]->bits()); //get pointers to grey arrays

    if (effect) m = project->selectedMask();
    else m = project->selectedRightMask();
    xoff = x / geometry.colMonoScale;
    yoff = y / geometry.colMonoScale;

    if (effect) s = project->currentSegment();
    else s = project->currentRightSegment();

    for (i = 0; i < PixelCount; i++)
    {
        ay = Ypos[i] + yoff;
        if (ay >= 0)
            if (ay < geometry.fheight)
            {
                ax = Xpos[i] + xoff;
                if (ax >= 0)
                    if (ax < geometry.fwidth)
                    {


                        if (brushSettings.segmentAppliesMasks)
                        {
                            pos = ((geometry.fheight - ay - 1) * geometry.fwidth + ax);
                            tmp = mdata[pos];
                            if (tmp <= maxUsedMask)
                                if ((maskSettings[static_cast<int>(tmp)]->Lock) == false)
                                    mdata[pos] = static_cast<uchar>(m);
                        }
                        //now do actual segmentation effect

                        if (s == -2)   //delete mode
                        {
                            pos = (ay * geometry.fwidth4 + ax);
                            for (n = 0; n < segmentCount; n++) if (!(segments[n]->Locked))(data[n])[pos] = 0; // all segments blank
                        }
                        else     //not delete - normal segment mode
                        {
                            pos = (ay * geometry.fwidth4 + ax);
                            max = 128;
                            smax = 0;
                            bool flag = false;
                            for (n = 0; n < segmentCount; n++)
                                if (segments[n]->Activated)
                                {
                                    if ((data[n])[pos] >= max)
                                    {
                                        smax = n + 1;
                                        max = (data[n])[pos];
                                        flag = segments[n]->Locked;
                                    }
                                }
                            //max now has maximum, smax the segment (+1 - 0 means none), flag is true if our max seg is locked
                            if (!flag)
                            {
                                if (!(segments[s]->Locked))
                                {
                                    if (smax == 0)
                                    {
                                        (data[s])[pos] = static_cast<uchar>(255);

                                    }
                                    else
                                    {
                                        for (n = 0; n < segmentCount; n++)
                                            if ((data[n])[pos] == 255)
                                                if (!(segments[n]->Locked))
                                                    (data[n])[pos] = static_cast<uchar>(254); // all segments capped at 254
                                        (data[s])[pos] = static_cast<uchar>(255);
                                    }

                                    if (brushSettings.segmentAppliesLocks)
                                    {

                                        pos = ((geometry.fheight - ay - 1) * geometry.fwidth + ax) * 2;
                                        if (s == -2)
                                            ldata[pos] = 0;
                                        else
                                            ldata[pos] = 255;
                                    }
                                }
                            }
                        }
                    }
            }
    }
    foreach (Segment *s, segments)
    {
        s->Dirty = true;
        s->UndoDirty = true;
    }
    if (brushSettings.segmentAppliesMasks) project->setMasksDirty(true);
    if (brushSettings.segmentAppliesLocks) project->setLocksDirty(true);
}

