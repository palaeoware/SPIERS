/**
 * @file
 * Source: Curves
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

#include "curves.h"
#include "guistate.h"
#include "globals.h"
#include <math.h>

#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QImage>
#include <QMessageBox>
#include <QPen>


#define M11 0
#define M12 1
#define M13 0
#define M14 0
#define M21 -0.5
#define M22 0
#define M23 0.5
#define M24 0
#define M31 1
#define M32 -2.5
#define M33 2
#define M34 -0.5
#define M41 -0.5
#define M42 1.5
#define M43 -1.5
#define M44 0.5

int WrapSpline(int a, int c) //vb version passed curve number as c, this wants the number of spline points
{
    if (a < 0) return a + c;
    if (a < c) return a;
    return a - c;
}


double DCatmullRomSpline(double X, double v1, double v2, double v3, double v4)
{
    double c1, c2, c3, c4;

    c1 = M12 * v2;
    c2 = M21 * v1 + M23 * v3;
    c3 = M31 * v1 + M32 * v2 + M33 * v3 + M34 * v4;
    c4 = M41 * v1 + M42 * v2 + M43 * v3 + M44 * v4;

    return (((c4 * X + c3) * X + c2) * X + c1);
}


int CatmullRomSpline(double X, double v1, double v2, double v3, double v4)
{
    double c1, c2, c3, c4;

    c1 = M12 * v2;
    c2 = M21 * v1 + M23 * v3;
    c3 = M31 * v1 + M32 * v2 + M33 * v3 + M34 * v4;
    c4 = M41 * v1 + M42 * v2 + M43 * v3 + M44 * v4;

    return static_cast<int>(qRound(((c4 * X + c3) * X + c2) * X + c1));
}

int limitx(int x)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    if (x >= geometry.fwidth) return geometry.fwidth;
    if (x < 0) return 0;
    return x;
}

double limitx(double x)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    if (x >= static_cast<double>(geometry.fwidth)) return static_cast<double>(geometry.fwidth);
    if (x < 0) return 0;
    return x;
}

int limity(int y)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    if (y >= geometry.fwidth) return geometry.fwidth;
    if (y < 0) return 0;
    return y;
}

double limity(double y)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    if (y >= static_cast<double>(geometry.fwidth)) return static_cast<double>(geometry.fwidth);
    if (y < 0) return 0;
    return y;
}

void AddNode()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();

    int sn, sm, sx, sy, d, mind, mindSegment = 0;
    double sm2, mx, my;

    if (requireProject()->selectedCurve() == -1 || requireProject()->currentMode() != 2) return; //Not appropriate
    if (curves[requireProject()->selectedCurve()]->AutomaticallyInterpolated)
    {
        Message(
            "Nodes cannot be added to an automatically "
            "interpolated curve. Stop automatic interpolation "
            "first.");
        return;
    }

    requireProject()->setFileDirty(requireProject()->currentFile(), true);
    mx = static_cast<double>(guiState().lastMouseX()) / static_cast<double>(geometry.colMonoScale);
    my = static_cast<double>(guiState().lastMouseY()) / static_cast<double>(geometry.colMonoScale);

    if (curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count == 0)
    {
        //initial create - have to have 4 nodes - create then get out
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count = 4;

        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.append(mx);
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.append(limity(my + 5));

        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.append(mx);
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.append(my);

        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.append(limitx(mx + 5));
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.append(my);

        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.append(limitx(mx + 5));
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.append(limity(my + 5));

        requireProject()->setCurvesDirty(true);
        requireProject()->setCurvesUndoDirty(true);

        return;
    }

    //first trick - find the line point which we are closest too...
    mind = 10000000;

    PointList *p = curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity];
    if (curves[requireProject()->selectedCurve()]->Closed)   //closed loop
    {
        for (sn = 0; sn < p->Count; sn++)   //all the line segments
        {
            for (sm = 1; sm < 10; sm++)
            {
                sm2 = static_cast<double>(sm) / 10;

                sx = CatmullRomSpline(sm2, p->X[WrapSpline(sn - 1, p->Count)], p->X[WrapSpline(sn, p->Count)], p->X[WrapSpline(sn + 1, p->Count)], p->X[WrapSpline(sn + 2, p->Count)]);
                sy = CatmullRomSpline(sm2, p->Y[WrapSpline(sn - 1, p->Count)], p->Y[WrapSpline(sn, p->Count)], p->Y[WrapSpline(sn + 1, p->Count)], p->Y[WrapSpline(sn + 2, p->Count)]);

                d = static_cast<int>((sx - mx) * (sx - mx) + (sy - my) * (sy - my));
                if (d < mind)
                {
                    mind = d;
                    mindSegment = sn;
                }
            }
        }
    }
    else     //open curve
    {
        for (sn = 1; sn < (p->Count - 2); sn++)   //all the segments
        {
            for (sm = 1; sm < 10; sm++)
            {
                sm2 = double(sm) / 10;

                sx = CatmullRomSpline(sm2, p->X[WrapSpline(sn - 1, p->Count)], p->X[WrapSpline(sn, p->Count)], p->X[WrapSpline(sn + 1, p->Count)], p->X[WrapSpline(sn + 2, p->Count)]);
                sy = CatmullRomSpline(sm2, p->Y[WrapSpline(sn - 1, p->Count)], p->Y[WrapSpline(sn, p->Count)], p->Y[WrapSpline(sn + 1, p->Count)], p->Y[WrapSpline(sn + 2, p->Count)]);

                d = static_cast<int>((sx - mx) * (sx - mx) + (sy - my) * (sy - my));
                if (d < mind)
                {
                    mind = d;
                    mindSegment = sn;
                }
            }
        }
    }
    p->X.insert(mindSegment + 1, mx);
    p->Y.insert(mindSegment + 1, my);
    p->Count++;
    requireProject()->setCurvesDirty(true);
    requireProject()->setCurvesUndoDirty(true);
}

void KillNode(MainWindow *th)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (requireProject()->selectedCurve() >= 0
            && curves[requireProject()->selectedCurve()]->AutomaticallyInterpolated)
    {
        Message(
            "Nodes cannot be removed from an automatically "
            "interpolated curve. Stop automatic interpolation "
            "first.");
        return;
    }

    //find node
    int node = FindClosestNode(static_cast<double>(guiState().lastMouseX()), static_cast<double>(guiState().lastMouseY()));
    requireProject()->setFileDirty(requireProject()->currentFile(), true);

    if (node >= 0)   //selected curve must be 0 or more for this to be the case
    {
        if (curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count == 4)
        {
            if (QMessageBox::question(th, "Remove Nodes", "Minimum of four points required - do you want to remove all curve points from this image?", QMessageBox::Ok | QMessageBox::Cancel)
                    == QMessageBox::Ok)
            {
                curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count = 0;
                curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.clear();
                curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.clear();
            }
            return;
        }

        //remove the specified node then redraw
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count--;
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.removeAt(node);
        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.removeAt(node);
        requireProject()->setCurvesDirty(true);
        requireProject()->setCurvesUndoDirty(true);
        return;
    }
}


int FindClosestNode(double X, double Y)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //Which of the spline points is closest?
    double d, d2, min;
    int n, which;
    if (requireProject()->selectedCurve() == -1) return -1;
    PointList *p = curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity];

    //Y=(double)cheight-Y;
    which = -1;
    min = 350;

    for (n = 0; n < p->Count; n++)
    {
        //get distance
        d = p->X[n] * geometry.colMonoScale - X;
        d *= d;
        d2 = p->Y[n] * geometry.colMonoScale - Y;
        d2 *= d2;
        d += d2;
        if (d < min)
        {
            which = n;
            min = d;
        }
    }
    return which;
}

namespace {

void SetCurveAutomationError(
    QString *errorMessage,
    const QString &message)
{
    if (errorMessage != nullptr)
        *errorMessage = message;
}

void MarkCurveRangeDirty(
    const Curve *curve,
    int firstStoredSlice,
    int lastStoredSlice)
{
    requireProject()->setCurvesDirty(true);
    requireProject()->setCurvesUndoDirty(true);
    if (curve->Segment == 0 || requireProject()->filesDirty().isEmpty())
        return;

    const ProjectSlices slices = requireProject()->slices();
    const int firstFile = qMax(0, firstStoredSlice / slices.zsparsity);
    const int lastFile = qMin(
                             requireProject()->filesDirty().size() - 1,
                             lastStoredSlice / slices.zsparsity);
    for (int file = firstFile; file <= lastFile; file++)
        requireProject()->setFileDirty(file, true);
}

bool AutomatedCurveIsConsistent(
    const Curve *curve,
    QString *errorMessage = nullptr)
{
    if (curve == nullptr
            || !curve->AutomaticallyInterpolated
            || curve->AutomaticStartSlice < 0
            || curve->AutomaticEndSlice
            >= curve->SplinePoints.size()
            || curve->AutomaticStartSlice
            >= curve->AutomaticEndSlice)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The automatic curve range is invalid."));
        return false;
    }

    const int nodeCount =
        curve->SplinePoints[curve->AutomaticStartSlice]
        ->Count;
    if (nodeCount <= 0)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The automatic curve has no nodes."));
        return false;
    }

    for (int slice = curve->AutomaticStartSlice;
            slice <= curve->AutomaticEndSlice;
            slice++)
    {
        const PointList *points = curve->SplinePoints[slice];
        if (points->Count != nodeCount
                || points->X.size() != nodeCount
                || points->Y.size() != nodeCount
                || points->Fixed.size() != nodeCount)
        {
            SetCurveAutomationError(
                errorMessage,
                QStringLiteral(
                    "The automatic curve has inconsistent "
                    "node data."));
            return false;
        }
    }

    const PointList *first =
        curve->SplinePoints[curve->AutomaticStartSlice];
    const PointList *last =
        curve->SplinePoints[curve->AutomaticEndSlice];
    if (first->Fixed.contains(char(0))
            || last->Fixed.contains(char(0)))
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Every node on the first and last slices "
                "must be fixed."));
        return false;
    }
    return true;
}

bool InterpolateAutomatedCurveNode(
    Curve *curve,
    int nodeIndex)
{
    if (!AutomatedCurveIsConsistent(curve)
            || nodeIndex < 0
            || nodeIndex
            >= curve->SplinePoints[
                curve->AutomaticStartSlice]
            ->Count)
    {
        return false;
    }

    int previousFixed = curve->AutomaticStartSlice;
    for (int slice = curve->AutomaticStartSlice + 1;
            slice <= curve->AutomaticEndSlice;
            slice++)
    {
        PointList *points = curve->SplinePoints[slice];
        if (points->Fixed.at(nodeIndex) == 0)
            continue;

        const int nextFixed = slice;
        const PointList *first =
            curve->SplinePoints[previousFixed];
        const PointList *last =
            curve->SplinePoints[nextFixed];
        const double span = nextFixed - previousFixed;
        for (int calculatedSlice = previousFixed + 1;
                calculatedSlice < nextFixed;
                calculatedSlice++)
        {
            const double ratio =
                (calculatedSlice - previousFixed) / span;
            PointList *calculated =
                curve->SplinePoints[calculatedSlice];
            calculated->X[nodeIndex] =
                first->X[nodeIndex]
                + (last->X[nodeIndex] - first->X[nodeIndex])
                * ratio;
            calculated->Y[nodeIndex] =
                first->Y[nodeIndex]
                + (last->Y[nodeIndex] - first->Y[nodeIndex])
                * ratio;
        }
        previousFixed = nextFixed;
    }
    return previousFixed == curve->AutomaticEndSlice;
}

}

bool AutomateCurve(
    int curveIndex,
    int firstSlice,
    int lastSlice,
    int sourceSlice,
    QString *errorMessage)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral("No curve is selected."));
        return false;
    }
    if (firstSlice < 0
            || lastSlice >= slices.files.size()
            || firstSlice >= lastSlice
            || sourceSlice < firstSlice
            || sourceSlice > lastSlice)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Select at least two slices containing the "
                "curve source slice."));
        return false;
    }

    Curve *curve = curves[curveIndex];
    if (curve->AutomaticallyInterpolated)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "This curve is already automatically "
                "interpolated."));
        return false;
    }

    const int firstStoredSlice = firstSlice * slices.zsparsity;
    const int lastStoredSlice = lastSlice * slices.zsparsity;
    const int sourceStoredSlice = sourceSlice * slices.zsparsity;
    if (lastStoredSlice >= curve->SplinePoints.size())
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The selected range is outside the curve "
                "data."));
        return false;
    }

    const PointList *source =
        curve->SplinePoints[sourceStoredSlice];
    if (source->Count <= 0
            || source->X.size() != source->Count
            || source->Y.size() != source->Count)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The source slice has no valid curve data."));
        return false;
    }

    for (int slice = 0;
            slice < curve->SplinePoints.size();
            slice++)
    {
        if (slice != sourceStoredSlice
                && curve->SplinePoints[slice]->Count > 0)
        {
            SetCurveAutomationError(
                errorMessage,
                QStringLiteral(
                    "The curve already has data outside its "
                    "single source slice. Remove that data "
                    "before automating it."));
            return false;
        }
    }

    const QList<double> sourceX = source->X;
    const QList<double> sourceY = source->Y;
    const int nodeCount = source->Count;
    for (int slice = firstStoredSlice;
            slice <= lastStoredSlice;
            slice++)
    {
        PointList *points = curve->SplinePoints[slice];
        points->X = sourceX;
        points->Y = sourceY;
        points->Count = nodeCount;
        points->Fixed.fill(
            slice == firstStoredSlice
            || slice == lastStoredSlice
            ? char(1)
            : char(0),
            nodeCount);
    }

    curve->AutomaticallyInterpolated = true;
    curve->AutomaticStartSlice = firstStoredSlice;
    curve->AutomaticEndSlice = lastStoredSlice;
    MarkCurveRangeDirty(
        curve,
        firstStoredSlice,
        lastStoredSlice);
    return true;
}

void DeautomateCurve(int curveIndex)
{
    const QList<Curve *> curves = requireProject()->curves();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return;

    Curve *curve = curves[curveIndex];
    for (PointList *points : curve->SplinePoints)
        points->Fixed.clear();
    curve->AutomaticallyInterpolated = false;
    curve->AutomaticStartSlice = -1;
    curve->AutomaticEndSlice = -1;
    requireProject()->setCurvesDirty(true);
    requireProject()->setCurvesUndoDirty(true);
}

bool RecalculateAutomatedCurve(int curveIndex)
{
    const QList<Curve *> curves = requireProject()->curves();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return false;
    Curve *curve = curves[curveIndex];
    if (!AutomatedCurveIsConsistent(curve))
        return false;

    const int nodeCount =
        curve->SplinePoints[curve->AutomaticStartSlice]
        ->Count;
    for (int node = 0; node < nodeCount; node++)
    {
        if (!InterpolateAutomatedCurveNode(curve, node))
            return false;
    }
    MarkCurveRangeDirty(
        curve,
        curve->AutomaticStartSlice,
        curve->AutomaticEndSlice);
    return true;
}

bool FixAndInterpolateCurveNode(
    int curveIndex,
    int sliceIndex,
    int nodeIndex,
    bool wholeCurve)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return false;
    Curve *curve = curves[curveIndex];
    const int storedSlice = sliceIndex * slices.zsparsity;
    if (!AutomatedCurveIsConsistent(curve)
            || storedSlice < curve->AutomaticStartSlice
            || storedSlice > curve->AutomaticEndSlice)
    {
        return false;
    }

    PointList *points = curve->SplinePoints[storedSlice];
    if (nodeIndex < 0 || nodeIndex >= points->Count)
        return false;

    if (wholeCurve)
    {
        points->Fixed.fill(char(1), points->Count);
        return RecalculateAutomatedCurve(curveIndex);
    }

    points->Fixed[nodeIndex] = 1;
    const bool result =
        InterpolateAutomatedCurveNode(curve, nodeIndex);
    if (result)
    {
        MarkCurveRangeDirty(
            curve,
            curve->AutomaticStartSlice,
            curve->AutomaticEndSlice);
    }
    return result;
}

bool ReleaseAutomatedCurveNode(
    int curveIndex,
    int sliceIndex,
    int nodeIndex,
    bool wholeSlice,
    QString *errorMessage)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral("No curve is selected."));
        return false;
    }
    Curve *curve = curves[curveIndex];
    const int storedSlice = sliceIndex * slices.zsparsity;
    if (!AutomatedCurveIsConsistent(curve, errorMessage))
        return false;
    if (storedSlice <= curve->AutomaticStartSlice
            || storedSlice >= curve->AutomaticEndSlice)
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Nodes on the first and last automatic "
                "slices must remain fixed."));
        return false;
    }

    PointList *points = curve->SplinePoints[storedSlice];
    if (!wholeSlice
            && (nodeIndex < 0 || nodeIndex >= points->Count))
    {
        SetCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "There is no curve node under the cursor."));
        return false;
    }

    if (wholeSlice)
    {
        points->Fixed.fill(char(0), points->Count);
        return RecalculateAutomatedCurve(curveIndex);
    }

    points->Fixed[nodeIndex] = 0;
    const bool result =
        InterpolateAutomatedCurveNode(curve, nodeIndex);
    if (result)
    {
        MarkCurveRangeDirty(
            curve,
            curve->AutomaticStartSlice,
            curve->AutomaticEndSlice);
    }
    return result;
}


void ScanlineFill(int c, int mycol, QImage *Thresh, class PointList *LPointList)
{
    PixelBuffersLocker pixelsLocker;
    QVector<int> &segmentMapBuffer = requireProject()->segmentMap();
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectGeometry geometry = requireProject()->geometry();
    //Direct conversion from VB

    Curve *cv = curves[c];
    int n, m, apos;
    QList <double> intersections;
    int intercount;
    double acth, r;
    bool fill;
    int nextiter;
    uchar *data = Thresh->bits();

    uchar red = 0, g = 0, b = 0;
    if (mycol == 1 || cv->Segment == 0)
    {
        //use spline colours
        red = static_cast<uchar> (cv->Colour[0]);
        g = static_cast<uchar> (cv->Colour[1]);
        b = static_cast<uchar> (cv->Colour[2]);
    }
    else if (mycol == 0)     //seg colours
    {
        red = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[0]);
        g = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[1]);
        b = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[2]);
    }

    if (LPointList->Count == 0) return;
    //This needs an explanation!
    //LpointList are the points plotted in the normal line mode
    // - forming a fairly closely packed set of straight lines defining the shape
    //For each horizontal scanline, we work out the points of intersection with each of these lines
    //and stick them in a list
    //The list is then sorted, giving a set of on-off points for each scanline
    //all pixels in the line are then read through (starting at first on-point) and points plotted
    //turning on/off plotting as we go

    //put wrap around point in
    LPointList->X.append(LPointList->X[0]);
    LPointList->Y.append(LPointList->Y[0]);
    LPointList->Count++;

    for (n = 0; n < geometry.fheight; n++)
    {
        //new scanline
        intersections.clear();
        acth = n + 0.499;  //this is line y: avoid hitting points exactly
        intercount = 0;
        for (m = 0; m < ((LPointList->Count) - 1); m++)
        {
            //for each point
            if (LPointList->Y[m] < acth)
            {
                if (LPointList->Y[m + 1] > acth)
                {
                    //yep
                    r = (acth - LPointList->Y[m]) / (LPointList->Y[m + 1] - LPointList->Y[m]);
                    intersections.append(r * (LPointList->X[m + 1] - LPointList->X[m]) + LPointList->X[m]);
                    intercount++;
                }
            }
            else if (LPointList->Y[m] > acth)
            {
                if (LPointList->Y[m + 1] < acth)
                {
                    //yep again, same code
                    r = (acth - LPointList->Y[m]) / (LPointList->Y[m + 1] - LPointList->Y[m]);
                    intersections.append(r * (LPointList->X[m + 1] - LPointList->X[m]) + LPointList->X[m]);
                    intercount++;
                }
            }
        }
        //sanity check
        if (intercount % 2 != 0) Error ("Error in draw scanline - hit odd number of edges (should be impossible)");

        if (intercount > 0)
        {
            //there are intersections!
            //sort them into order - this is insertion sort algorithm

            std::sort(intersections.begin(), intersections.end());

            //and make sure they can't go off the left!
            //for (int i=0; i<intersections.count(); i++) if (intersections[i]<0) intersections[i]=0;

            //now we can fill these parts
            fill = true;
            nextiter = 1;
            for (m = qRound(intersections[0]); m < geometry.fwidth; m++)
            {
                //flick the fill flag if necessary
                if (m > qRound(intersections[nextiter]))
                {
                    fill = !fill;
                    nextiter++;
                    if (nextiter == intercount) goto nextrow;
                }
                //and draw if necessary
                if (fill)
                {
                    if (m >= 0)   //watch for 'off left' errors
                    {
                        apos = (n * geometry.fwidth + m) * 4; //offset for array
                        segmentMapBuffer[n * geometry.fwidth + m] = cv->Segment - 1;
                        if (mycol < 2  || cv->Segment == 0)
                        {
                            //use spline colours
                            RED(data, apos) = red;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            Mask *M = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - n - 1) * geometry.fwidth + m])];
                            RED(data, apos) = static_cast<uchar>(M->ForeColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(M->ForeColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(M->ForeColour[2]);
                        }
                    }
                }
            }
        }
nextrow:
        int tempM = m;
        m = tempM; //just a dummy so goto works
    }
}

void ScanlineFillOutput(int c, uchar *data, class PointList *LPointList, QList <bool> *UseMasks, uchar setval, const QByteArray &maskBuffer)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    Q_UNUSED(c);
    //qDebug()<<"In scanline - uchar is "<<setval;
    //Curve *cv = Curves[c];
    int n, m;
    QList <double> intersections;
    int intercount;
    double acth, r;
    bool fill;
    int nextiter;

    if (LPointList->Count == 0) return;

    //put wrap around point in
    LPointList->X.append(LPointList->X[0]);
    LPointList->Y.append(LPointList->Y[0]);
    LPointList->Count++;


    for (n = 0; n < geometry.fheight; n++)
    {
        //new scanline
        intersections.clear();
        acth = n + 0.499;  //this is line y: avoid hitting points exactly
        intercount = 0;
        for (m = 0; m < ((LPointList->Count) - 1); m++)
        {
            //for each point
            if (LPointList->Y[m] < acth)
            {
                if (LPointList->Y[m + 1] > acth)
                {
                    //yep
                    r = (acth - LPointList->Y[m]) / (LPointList->Y[m + 1] - LPointList->Y[m]);
                    intersections.append(r * (LPointList->X[m + 1] - LPointList->X[m]) + LPointList->X[m]);
                    intercount++;
                }
            }
            else if (LPointList->Y[m] > acth)
            {
                if (LPointList->Y[m + 1] < acth)
                {
                    //yep again, same code
                    r = (acth - LPointList->Y[m]) / (LPointList->Y[m + 1] - LPointList->Y[m]);
                    intersections.append(r * (LPointList->X[m + 1] - LPointList->X[m]) + LPointList->X[m]);
                    intercount++;
                }
            }
        }
        //sanity check
        if (intercount % 2 != 0) Error ("Error in draw scanline - hit odd number of edges (should be impossible)");

        if (intercount > 0)
        {
            //there are intersections!
            //sort them into order - this is insertion sort algorithm

            std::sort(intersections.begin(), intersections.end());

            //and make sure they can't go off the left!
            //for (int i=0; i<intersections.count(); i++) if (intersections[i]<0) intersections[i]=0;

            //now we can fill these parts
            fill = true;
            nextiter = 1;
            for (m = qRound(intersections[0]); m < geometry.fwidth; m++)
            {
                //flick the fill flag if necessary
                if (m > qRound(intersections[nextiter]))
                {
                    fill = !fill;
                    nextiter++;
                    if (nextiter == intercount) goto nextrow;
                }
                //and draw if necessary
                if (fill)
                {
                    if (m >= 0) //watch for 'off left' errors
                        if ((*UseMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - n) * geometry.fwidth + m])]) data[n * geometry.fwidth + m] = setval;
                }
            }
        }
nextrow:
        int tempM = m;
        m = tempM; //just a dummy so goto works
    }
}

void setcval(uchar *data, int offset, uchar setval)
{
    //if (offset>=fwidth*fheight) qDebug()<<"OOps - writing offset"<<offset;
    //if (offset<0) qDebug()<<"OOps - writing offset"<<offset;
    data[offset] = setval;
}

void DrawCurveOutput(int c, int file, uchar *data, QList <bool> *UseMasks, bool remove, const QByteArray &maskBuffer)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //This modified from C++ DrawCurve rather than VB DrawCurveOutput

    double d, d2, dist, sm2;
    int sn, sm, sx, sy;
    class PointList LPointList; //the list for filling
    file *= slices.zsparsity;

    uchar setval;
    if (remove) setval = 0;
    else setval = 255;

    Curve *cv = curves[c];

    PointList *p;

    if (cv->SplinePoints[file]->Count == 0) return; //nothing to see here!

    p = cv->SplinePoints[file];
    if (cv->Closed)
    {
        LPointList.X.clear();
        LPointList.Y.clear();
        LPointList.Count = 0;
        for (sn = 0; sn < p->Count; sn++)
        {
            //work out distance
            d = p->X[WrapSpline(sn, p->Count)] - p->X[WrapSpline(sn + 1, p->Count)];

            d2 = p->Y[WrapSpline(sn, p->Count)] - p->Y[WrapSpline(sn + 1, p->Count)];
            d = qAbs(d);
            d2 = qAbs(d2);
            if (d2 > d) d = d2;
            d *= 2; // a fudge factor carried over from VB
            if (d != 0)
            {
                dist = 1 / d;
                for (sm = 1; sm <= d; sm++)
                {
                    sm2 = double(sm) * dist;

                    sx = CatmullRomSpline(sm2, p->X[WrapSpline(sn - 1, p->Count)], p->X[WrapSpline(sn, p->Count)],
                                          p->X[WrapSpline(sn + 1, p->Count)], p->X[WrapSpline(sn + 2, p->Count)]);
                    sy = CatmullRomSpline(sm2, p->Y[WrapSpline(sn - 1, p->Count)], p->Y[WrapSpline(sn, p->Count)],
                                          p->Y[WrapSpline(sn + 1, p->Count)], p->Y[WrapSpline(sn + 2, p->Count)]);

                    if (cv->Filled)   //store them for scanline stuff even if off edge
                    {
                        LPointList.X.append(sx);
                        LPointList.Y.append(sy);
                    }
                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                        if ((*UseMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - sy) * geometry.fwidth + sx])]) data[sy * geometry.fwidth + sx] = setval;
                }
            }
        }
        LPointList.Count = LPointList.X.count();
        if (cv->Filled) ScanlineFillOutput(c, data, &LPointList, UseMasks, setval, maskBuffer);
    }
    else     //open
    {
        for (sn = 1; sn <= (p->Count - 3); sn++)   //all the segments
        {
            //work out distance
            d = p->X[sn] - p->X[sn + 1];
            d2 = p->Y[sn] - p->Y[sn + 1];
            d = qAbs(d);
            d2 = qAbs(d2);
            if (d2 > d) d = d2;
            d *= 2; //fudge factor it says here!
            if (d != 0)
            {
                dist = 1 / d;
                for (sm = 1; sm <= d; sm++)
                {
                    sm2 = static_cast<double>(sm * dist);

                    sx = CatmullRomSpline(sm2, p->X[sn - 1], p->X[sn], p->X[sn + 1], p->X[sn + 2]);
                    sy = CatmullRomSpline(sm2, p->Y[sn - 1], p->Y[sn], p->Y[sn + 1], p->Y[sn + 2]);

                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                        if ((*UseMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - sy) * geometry.fwidth + sx])]) data[sy * geometry.fwidth + sx] = setval;
                }
            }
        }
    }
}


void DrawCurve(int c, int mycol, int file, QImage *Thresh)
{
    PixelBuffersLocker pixelsLocker;
    QVector<int> &segmentMapBuffer = requireProject()->segmentMap();
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();


//Direct translation from old VB sub
    double d, d2, dist, sm2;
    int sn, sm, sx, sy, apos;
    uchar *data;
    class PointList LPointList; //the list for filling

    if (Thresh->width() == 0) return; //can get here with empty QImage apparently
    data = Thresh->bits();
    Curve *cv = curves[c];
    file *= slices.zsparsity;

    uchar r = 0, g = 0, b = 0;
    if (mycol == 1 || cv->Segment == 0)   //curve mode
    {
        //use spline colours
        r = static_cast<uchar>(cv->Colour[0]);
        g = static_cast<uchar>(cv->Colour[1]);
        b = static_cast<uchar>(cv->Colour[2]);
    }
    else if (mycol == 0)     //seg colours //seg mode or similar
    {
        r = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[0]);
        g = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[1]);
        b = static_cast<uchar>(segments[(cv->Segment) - 1]->Colour[2]);
    }

    PointList *p;

    if (cv->SplinePoints[file]->Count == 0)
    {
        return;   //nothing to see here!
    }

    if (cv->Segment == 0 && (requireProject()->selectedCurve() != c || requireProject()->currentMode() != 2)) return; //not in a segment - don't draw


    p = cv->SplinePoints[file];

    if (cv->Closed)
    {

        LPointList.X.clear();
        LPointList.Y.clear();
        LPointList.Count = 0;
        for (sn = 0; sn < p->Count; sn++)
        {
            //work out distance
            d = p->X[WrapSpline(sn, p->Count)] - p->X[WrapSpline(sn + 1, p->Count)];

            d2 = p->Y[WrapSpline(sn, p->Count)] - p->Y[WrapSpline(sn + 1, p->Count)];
            d = qAbs(d);
            d2 = qAbs(d2);
            if (d2 > d) d = d2;
            d *= 2; // a fudge factor carried over from VB
            if (d != 0)
            {
                dist = 1 / d;
                for (sm = 1; sm <= d; sm++)
                {
                    sm2 = double(sm) * dist;

                    sx = CatmullRomSpline(sm2, p->X[WrapSpline(sn - 1, p->Count)], p->X[WrapSpline(sn, p->Count)],
                                          p->X[WrapSpline(sn + 1, p->Count)], p->X[WrapSpline(sn + 2, p->Count)]);
                    sy = CatmullRomSpline(sm2, p->Y[WrapSpline(sn - 1, p->Count)], p->Y[WrapSpline(sn, p->Count)],
                                          p->Y[WrapSpline(sn + 1, p->Count)], p->Y[WrapSpline(sn + 2, p->Count)]);

                    if (cv->Filled)   //store them for scanline stuff even if off edge
                    {
                        LPointList.X.append(sx);
                        LPointList.Y.append(sy);
                    }
                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                    {
                        segmentMapBuffer[sy * geometry.fwidth + sx] = cv->Segment - 1;
                        apos = (sy) * geometry.fwidth * 4 + sx * 4; //offset for array

                        if (mycol < 2  || cv->Segment == 0)
                        {
                            //use spline or segment colours
                            RED(data, apos) = r;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            //if (SegsFlag) //this is 'show segs in masks mode
                            //{
                            //   Mask *M = MasksSettings[(quint8)Masks[(fheight-sy-1)*fwidth + sx]];
                            //  RED(data,apos) = (uchar)(r/2  + M->ForeColour[0] / 2);
                            //  GREEN(data,apos) = (uchar)(g/2  + M->ForeColour[1] / 2);
                            //  BLUE(data,apos) = (uchar)(b/2  + M->ForeColour[2] / 2);
                            //}
                            //else //background - no seg over 128
                            //{
                            Mask *M = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - sy - 1) * geometry.fwidth + sx])];
                            RED(data, apos) = static_cast<uchar>(M->ForeColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(M->ForeColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(M->ForeColour[2]);
                            //}
                        }
                    }
                }
            }
        }
        LPointList.Count = LPointList.X.count();
        if (cv->Filled) ScanlineFill(c, mycol, Thresh, &LPointList);
    }
    else     //open
    {

        for (sn = 1; sn <= (p->Count - 3); sn++)   //all the segments
        {
            //work out distance
            d = p->X[sn] - p->X[sn + 1];
            d2 = p->Y[sn] - p->Y[sn + 1];
            d = qAbs(d);
            d2 = qAbs(d2);
            if (d2 > d) d = d2;
            d *= 2; //fudge factor it says here!
            if (d != 0)
            {
                dist = 1 / d;
                for (sm = 1; sm <= d; sm++)
                {
                    sm2 = static_cast<double>(sm) * dist;

                    sx = CatmullRomSpline(sm2, p->X[sn - 1], p->X[sn], p->X[sn + 1], p->X[sn + 2]);
                    sy = CatmullRomSpline(sm2, p->Y[sn - 1], p->Y[sn], p->Y[sn + 1], p->Y[sn + 2]);

                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                    {
                        apos = (sy) * geometry.fwidth * 4 + sx * 4; //offset for array
                        segmentMapBuffer[sy * geometry.fwidth + sx] = cv->Segment - 1;

                        if (mycol < 2  || cv->Segment == 0)
                        {
                            //use spline colours
                            RED(data, apos) = r;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            Mask *M = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - sy - 1) * geometry.fwidth + sx])];
                            RED(data, apos) = static_cast<uchar>(M->ForeColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(M->ForeColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(M->ForeColour[2]);
                        }
                    }
                }
            }
        }
    }
}

QList <QGraphicsItem *> MarkerList;

namespace {

constexpr double MARKER_BASE_SIZE = 10.0; /// On-screen size of an ordinary curve node marker, in pixels before zoom scaling
constexpr double AUTOMATED_MARKER_BASE_SIZE = 13.0; /// On-screen size of an automated curve node marker, in pixels before zoom scaling
constexpr double MARKER_PEN_WIDTH = 3.0; /// Pen width used to draw ordinary curve node markers
constexpr double AUTOMATED_MARKER_PEN_WIDTH = 2.0; /// Pen width used to draw automated curve node markers
constexpr double MARKER_OUTLINE_EXTRA_WIDTH = 4.0; /// Added to the marker pen width to form the outline
constexpr double MARKER_OUTLINE_Z = 1.9; /// Outlines sit just below the markers they outline
constexpr double MARKER_Z = 2.0; /// Z value used by all curve node markers

/**
 *
 * Builds the black outline pen used behind a curve node marker. Markers are
 * drawn with thin cosmetic pens in green or blue, which can be very hard to
 * make out against light or busy datasets. Each marker is therefore drawn
 * twice - once in black at a greater pen width, and once in its own colour on
 * top - leaving a black margin visible around the marker.
 *
 **/
QPen markerOutlinePen(const QPen &markerPen)
{
    QPen outlinePen(QBrush(QColor(0, 0, 0)), markerPen.widthF() + MARKER_OUTLINE_EXTRA_WIDTH);
    outlinePen.setCosmetic(true);
    return outlinePen;
}

/**
 *
 * Adds an outlined ellipse marker to the scene and to the marker list.
 *
 **/
void addMarkerEllipse(QGraphicsScene *scene, double x, double y, double width, double height, const QPen &markerPen, const QBrush &fillBrush = QBrush(Qt::NoBrush))
{
    QGraphicsEllipseItem *outline = new QGraphicsEllipseItem(x, y, width, height);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsEllipseItem *marker = new QGraphicsEllipseItem(x, y, width, height);
    marker->setPen(markerPen);
    marker->setBrush(fillBrush);
    marker->setZValue(MARKER_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

/**
 *
 * Adds an outlined rectangle marker to the scene and to the marker list.
 *
 **/
void addMarkerRect(QGraphicsScene *scene, double x, double y, double width, double height, const QPen &markerPen)
{
    QGraphicsRectItem *outline = new QGraphicsRectItem(x, y, width, height);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsRectItem *marker = new QGraphicsRectItem(x, y, width, height);
    marker->setPen(markerPen);
    marker->setZValue(MARKER_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

/**
 *
 * Adds an outlined line marker to the scene and to the marker list. Used for
 * the arms of cross-style node markers.
 *
 **/
void addMarkerLine(QGraphicsScene *scene, double x1, double y1, double x2, double y2, const QPen &markerPen)
{
    QGraphicsLineItem *outline = new QGraphicsLineItem(x1, y1, x2, y2);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsLineItem *marker = new QGraphicsLineItem(x1, y1, x2, y2);
    marker->setPen(markerPen);
    marker->setZValue(MARKER_Z);
    MarkerList.append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

}

void DrawCurveMarkers(QGraphicsScene *scene)
{
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    if (MarkerList.count() > 0)
        foreach (QGraphicsItem *item, MarkerList)
        {
            scene->removeItem(item);
            delete item;
        }
    MarkerList.clear();

    //redraw all the markers if mode is appropriate
    if (requireProject()->currentMode() != 2) return; //only draw in curve mode
    if (requireProject()->selectedCurve() < 0) return; //need a selected curve


    double size = MARKER_BASE_SIZE / (display.zoom);
    double size2 = size / 2.0;

    PointList *p = curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity];
    QPen mypen = QPen(QBrush(QColor(0, 255, 0)), MARKER_PEN_WIDTH);
    mypen.setCosmetic(true);
    QPen redpen = QPen(QBrush(QColor(0, 100, 255)), MARKER_PEN_WIDTH);
    redpen.setCosmetic(true);

    Curve *selectedCurve = curves[requireProject()->selectedCurve()];
    const int storedSlice = requireProject()->currentFile() * slices.zsparsity;
    if (selectedCurve->AutomaticallyInterpolated
            && storedSlice >= selectedCurve->AutomaticStartSlice
            && storedSlice <= selectedCurve->AutomaticEndSlice
            && p->Fixed.size() == p->Count)
    {
        const double automatedSize = AUTOMATED_MARKER_BASE_SIZE / (display.zoom);
        const double automatedHalf = automatedSize / 2.0;
        const double calculatedSize = automatedSize * 0.58;
        const double calculatedHalf = calculatedSize / 2.0;
        QPen calculatedPen(
            QBrush(QColor(190, 190, 190)),
            AUTOMATED_MARKER_PEN_WIDTH);
        calculatedPen.setCosmetic(true);

        for (int i = 0; i < p->Count; i++)
        {
            const bool fixed = p->Fixed.at(i) != 0;
            const QColor fixedColour =
                i >= p->Count - 2
                ? QColor(0, 100, 255)
                : QColor(0, 255, 0);
            QPen fixedPen(QBrush(fixedColour), AUTOMATED_MARKER_PEN_WIDTH);
            fixedPen.setCosmetic(true);
            const double markerSize =
                fixed ? automatedSize : calculatedSize;
            const double markerHalf =
                fixed ? automatedHalf : calculatedHalf;

            if (requireProject()->editingOptions().curveMarkersAsCrosses)
            {
                const QPen markerPen = fixed ? fixedPen : calculatedPen;
                addMarkerLine(
                    scene,
                    p->X[i] * geometry.colMonoScale - markerHalf,
                    p->Y[i] * geometry.colMonoScale,
                    p->X[i] * geometry.colMonoScale + markerHalf,
                    p->Y[i] * geometry.colMonoScale,
                    markerPen);
                addMarkerLine(
                    scene,
                    p->X[i] * geometry.colMonoScale,
                    p->Y[i] * geometry.colMonoScale - markerHalf,
                    p->X[i] * geometry.colMonoScale,
                    p->Y[i] * geometry.colMonoScale + markerHalf,
                    markerPen);
            }
            else
            {
                addMarkerEllipse(
                    scene,
                    p->X[i] * geometry.colMonoScale - markerHalf,
                    p->Y[i] * geometry.colMonoScale - markerHalf,
                    markerSize,
                    markerSize,
                    fixed ? fixedPen : calculatedPen,
                    fixed ? QBrush(fixedColour) : QBrush(Qt::NoBrush));
            }
        }
        return;
    }


    //First job - delete all existing markers
    if (MarkerList.count() > 0)
        foreach (QGraphicsItem *item, MarkerList)
        {
            scene->removeItem(item);
            delete item;
        }
    MarkerList.clear();

    //OK, plan is - cycle through all the markers
    for (int i = 0; i < p->Count; i++)
    {
        if (requireProject()->editingOptions().curveMarkersAsCrosses)
        {
            if (i == 0)
            {
                //first - green box AND cross
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, mypen);
            }
            else if (i == p->Count - 1)
            {
                //last - red box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, redpen);
            }
            //always do a cross
            const QPen crosspen = (i >= p->Count - 2) ? redpen : mypen;
            addMarkerLine(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale, (p->X[i])*geometry.colMonoScale + size2, (p->Y[i])*geometry.colMonoScale, crosspen);
            addMarkerLine(scene, (p->X[i])*geometry.colMonoScale, (p->Y[i])*geometry.colMonoScale - size2, (p->X[i])*geometry.colMonoScale, (p->Y[i])*geometry.colMonoScale + size2, crosspen);
        }
        else     //plain circle markers
        {
            if (i == 0)
            {
                //first - green box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, mypen);
            }
            else if (i == p->Count - 1)
            {
                //last - red box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, redpen);
            }
            else
            {
                //otherwise - plain old marker
                addMarkerEllipse(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, (i == p->Count - 2) ? redpen : mypen);
            }
        }
    }

}



/* Now some function relating to direct curve surfacing. Directly translated from the VB */

double GetLinearSplineLength(int scurve, int filenum, QList <double> *NodeSpacings)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    //calc and return spline length ignoring curvature of segments
    double s1, s2;
    int i;

    double GetLinearSplineLength = 0;
    if (curves[scurve]->Closed)
    {
        for (i = 1; i < curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Count; i++)
        {
            s1 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[i] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[i - 1];
            s2 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[i] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[i - 1];
            GetLinearSplineLength += (*NodeSpacings)[i] = sqrt(s1 * s1 + s2 * s2);
        }
        //and the 'wrapround' one
        s1 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[i - 1] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[0];
        s2 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[i - 1] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[0];
        GetLinearSplineLength += (*NodeSpacings)[0] = sqrt(s1 * s1 + s2 * s2);
    }
    else
    {
        for (i = 2; i < curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Count - 1; i++)
        {
            s1 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[i] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->X[i - 1];
            s2 = curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[i] - curves[scurve]->SplinePoints[filenum * slices.zsparsity]->Y[i - 1];
            GetLinearSplineLength += (*NodeSpacings)[i] = sqrt(s1 * s1 + s2 * s2);
        }
    }
    return GetLinearSplineLength;
}

void WorkOutNewNodes(int scurve, int filenum, double SplineLength, QList <double> *NodeSpacings, int NodesToUse, QList <double> *NodeX, QList <double> *NodeY, QList <double> *NodeNormX,
                     QList <double> *NodeNormY, int ArrayBase)
{
    const ProjectOutputSettings output = requireProject()->outputSettings();
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    Q_UNUSED(NodeNormY);
    int nextpoint, i, v1, v2, v3, v4, currentpoint;
    double DistIncrement, currentpos, ratiopos,  ratiopos2, ratiopos1, scaledown;

    scaledown = output.xyDownsample;
    //work out X and Y for specified number of nodes along line
    //note fudge to get round issues from false rounding
    DistIncrement = (SplineLength / static_cast<double>(NodesToUse - 1)) - 0.00000001;
    PointList *p = curves[scurve]->SplinePoints[filenum * slices.zsparsity];

    currentpos = 0;
    if (curves[scurve]->Closed)
    {
        currentpoint = 0;
        nextpoint = 1;

        for (i = 0; i < NodesToUse; i++)
        {
            if (currentpos < (*NodeSpacings)[nextpoint])
            {
                if (currentpoint == 0)
                {
                    v1 = p->Count - 1;
                    v2 = 0;
                    v3 = 1;
                    v4 = 2;
                }
                else if ( currentpoint == (p->Count - 1))
                {
                    v1 = p->Count - 2;
                    v2 = p->Count - 1;
                    v3 = 0;
                    v4 = 1;
                }
                else if (currentpoint == (p->Count - 2))
                {
                    v1 = p->Count - 3;
                    v2 = p->Count - 2;
                    v3 = p->Count - 1;
                    v4 = 0;
                }
                else
                {
                    v1 = currentpoint - 1;
                    v2 = currentpoint;
                    v3 = currentpoint + 1;
                    v4 = currentpoint + 2;
                }

                ratiopos = currentpos / (*NodeSpacings)[nextpoint];
                (*NodeX)[i + ArrayBase] = DCatmullRomSpline(ratiopos, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown;
                (*NodeY)[i + ArrayBase] = DCatmullRomSpline(ratiopos, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown;

                //and the gradient - store x increase and y increase in NodeNormX, NodeNormY
                ratiopos2 = ratiopos + 0.01;
                if (ratiopos2 > 1) ratiopos2 = 1;
                ratiopos1 = ratiopos2 - 0.02;
                (*NodeNormX)[i + ArrayBase] = DCatmullRomSpline(ratiopos2, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown
                                              - DCatmullRomSpline(ratiopos1, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown;
                (*NodeNormX)[i + ArrayBase] = DCatmullRomSpline(ratiopos2, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown
                                              - DCatmullRomSpline(ratiopos1, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown;

                if (i != NodesToUse - 1)   //skip for last iteration
                {
                    currentpos += DistIncrement;
                    while (currentpos > (*NodeSpacings)[nextpoint])
                    {
                        currentpos -= (*NodeSpacings)[nextpoint];
                        currentpoint++;
                        nextpoint = currentpoint + 1;
                        if (nextpoint > (p->Count - 1)) nextpoint = 0;
                    }
                }
            }
        }
    }
    else
    {
        currentpoint = 1;
        for (i = 0; i < NodesToUse; i++)
        {
            if (currentpos < (*NodeSpacings)[currentpoint + 1])
            {
                v1 = currentpoint - 1;
                v2 = currentpoint;
                v3 = currentpoint + 1;
                v4 = currentpoint + 2;
                ratiopos = currentpos / (*NodeSpacings)[currentpoint + 1];
                (*NodeX)[i + ArrayBase] = DCatmullRomSpline(ratiopos, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown;
                (*NodeY)[i + ArrayBase] = DCatmullRomSpline(ratiopos, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown;

                //and the gradient - store x increase and y increase in NodeNormX, NodeNormY
                ratiopos2 = ratiopos + 0.01;
                if (ratiopos2 > 1) ratiopos2 = 1;
                ratiopos1 = ratiopos2 - 0.02;
                (*NodeNormX)[i + ArrayBase] = DCatmullRomSpline(ratiopos2, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown
                                              - DCatmullRomSpline(ratiopos1, p->X[v1], p->X[v2], p->X[v3], p->X[v4]) / scaledown;
                (*NodeNormX)[i + ArrayBase] = DCatmullRomSpline(ratiopos2, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown
                                              - DCatmullRomSpline(ratiopos1, p->Y[v1], p->Y[v2], p->Y[v3], p->Y[v4]) / scaledown;


                if (i != NodesToUse - 1)   //skip for last iteration
                {
                    currentpos = currentpos + DistIncrement;
                    while (currentpos > (*NodeSpacings)[currentpoint + 1])
                        currentpos = currentpos - (*NodeSpacings)[currentpoint++ + 1];
                }
            }
        }
    }
}

double GetStretch(int Index, QList <double> *stretches, int Smax)
{
    if (Index < 0) return (*stretches)[0] - (*stretches)[1]  - (*stretches)[0];
    if (Index > Smax) return (*stretches)[Smax] + (*stretches)[Smax] - (*stretches)[Smax - 1];
    return (*stretches)[Index];
}


double GetZpos(int Index, QList <double> *stretches)
{
    Index++;
    if (Index >= (stretches->size() - 1))
    {
        if (Index == (stretches->size() - 1)) return (*stretches)[Index];
        else return 0;
    }

    return (((*stretches)[Index] + (*stretches)[Index + 1])) / 2;
}

void SurfaceCurve(int scurve, int firstfile, int lastfile, QList <double> *stretches, int resamps, QVector <double> *TrigArray, int *TrigCount)
{
    const ProjectOutputSettings output = requireProject()->outputSettings();
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    int n, i, m, NodesToUse, tpos = 0;
    double SplineLength;

    //find the biggest spline count
    int max = 0;
    for (i = firstfile; i <= lastfile; i++) if (max < curves[scurve]->SplinePoints[i * slices.zsparsity]->Count) max = curves[scurve]->SplinePoints[i * slices.zsparsity]->Count;
    QList <double> NodeSpacings;
    for (i = 0; i < max; i++) NodeSpacings.append(0); //initialise to 0's
    //should produce nodespacings of correct size

    QList <double> NodeX;
    QList <double> NodeY;
    QList <double> NodeNormX;
    QList <double> NodeNormY;
    QList <double> NodeNormZ;
    QList <bool> Present;

    double zposa, zposb;
    int NodeBase;
    bool running;
    double v1x, v1y, v1z, v3x, v3y, v3z, cx, cy, cz;

    int Arrayn, tmp, nstep, nmin, nmax, Smax;
    bool flag;
    double XYresamp;
    Q_UNUSED(XYresamp);

    XYresamp = output.xyDownsample;
    Smax = lastfile - firstfile;
    NodesToUse = resamps; //for now

    //set up full size for arrays
    //Qvector is a trick, as we can't initialise Qlists to a set size

    QVector <double> temp(NodesToUse * (lastfile - firstfile + 1));
    NodeX = QList<double>::fromVector(temp);
    NodeY = QList<double>::fromVector(temp);
    NodeNormX = QList<double>::fromVector(temp);
    NodeNormY = QList<double>::fromVector(temp);
    NodeNormZ = QList<double>::fromVector(temp);

    QVector <bool> temp2(lastfile - firstfile + 1);
    Present = QList<bool>::fromVector(temp2);



    //flip running order if mirroring is no

    nstep = 1;
    nmin = firstfile;
    nmax = lastfile + 1;
    if (output.mirroring)
    {
        nmin = lastfile;
        nmax = firstfile - 1;
        nstep = -1;
    }

    //get all the data and work out new nodes
    Arrayn = 0;
    for (n = nmin; n != nmax; n += nstep)
    {
        Present[Arrayn] = false;
        if (curves[scurve]->SplinePoints[n * slices.zsparsity]->Count > 0)
        {
            Present[Arrayn] = true;
            SplineLength = GetLinearSplineLength(scurve, n, &NodeSpacings);  //needs fnum
            NodeBase = Arrayn * NodesToUse;  //first position in NodeX/Y arrays
            WorkOutNewNodes (scurve, n, SplineLength, &NodeSpacings, NodesToUse, &NodeX, &NodeY, &NodeNormX, &NodeNormY, NodeBase);
        }
        Arrayn++;
    }

    //OK, now we work out normals for each node
    running = false;
    for (n = firstfile + 1; n <= lastfile; n++)
    {
        Arrayn = n - firstfile - 1;
        if (Present[Arrayn])
        {
            flag = false;
            if (n != nmax)
                if (Present[Arrayn + 1])
                {
                    flag = true;
                    //there is one next too
                    if (running == false)
                        v1z = GetZpos(Arrayn + 1, stretches) - GetZpos(Arrayn, stretches);
                    else
                        v1z = GetZpos(Arrayn + 1, stretches) - GetZpos(Arrayn - 1, stretches);

                    for (m = 0; m < NodesToUse; m++)
                    {
                        if (running == false)
                        {
                            //first one - use vector from this to next
                            v1x = NodeX[(Arrayn + 1) * NodesToUse + m] - NodeX[Arrayn * NodesToUse + m];
                            v1y = NodeY[(Arrayn + 1) * NodesToUse + m] - NodeY[Arrayn * NodesToUse + m];
                        }
                        else
                        {
                            //from last to next
                            v1x = NodeX[(Arrayn + 1) * NodesToUse + m] - NodeX[(Arrayn - 1) * NodesToUse + m];
                            v1y = NodeY[(Arrayn + 1) * NodesToUse + m] - NodeY[(Arrayn - 1) * NodesToUse + m];
                        }
                        //now do x product
                        v3x = 0 - v1z * NodeNormY[Arrayn * NodesToUse + m];
                        v3y = v1z * NodeNormX[Arrayn * NodesToUse + m];
                        v3z = v1x * NodeNormY[Arrayn * NodesToUse + m] - v1y * NodeNormX[Arrayn * NodesToUse + m];

                        NodeNormX[Arrayn * NodesToUse + m] = v3x;
                        NodeNormY[Arrayn * NodesToUse + m] = v3y;
                        NodeNormZ[Arrayn * NodesToUse + m] = v3z;
                    }
                    running = true;
                }

            if (flag == false)   //this is just an else for the double if
            {
                //this is the last of a run, so
                v1z = (*stretches)[Arrayn] - GetStretch(Arrayn - 1, stretches, Smax);
                v1z = GetZpos(Arrayn, stretches) - GetZpos(Arrayn, stretches);
                if (running)
                {
                    for (m = 0; m < NodesToUse; m++)
                    {
                        v1x = NodeX[(Arrayn) * NodesToUse + m] - NodeX[(Arrayn - 1) * NodesToUse + m];
                        v1y = NodeY[(Arrayn) * NodesToUse + m] - NodeY[(Arrayn - 1) * NodesToUse + m];

                        //now do x product
                        v3x = 0 - v1z * NodeNormY[Arrayn * NodesToUse + m];
                        v3y = v1z * NodeNormX[Arrayn * NodesToUse + m];
                        v3z = v1x * NodeNormY[Arrayn * NodesToUse + m] - v1y * NodeNormX[Arrayn * NodesToUse + m];

                        NodeNormX[Arrayn * NodesToUse + m] = v3x;
                        NodeNormY[Arrayn * NodesToUse + m] = v3y;
                        NodeNormZ[Arrayn * NodesToUse + m] = v3z;
                    }
                }
                else
                {
                    //if last AND first do nothing much
                    running = true;
                }
            }
        }
        else
        {
            running = false;
        }
    }

    //OK, hopefully now have normals

    //generate triglist
    //output node, normal for all triangles in a strip
    //terminate with a BIG number in nodeX
    running = false;
    for (n = firstfile; n < lastfile; n++)
    {
        Arrayn = n - firstfile;
        if (Present[Arrayn] && Present[Arrayn + 1])
        {
            //is this the start? If so a cap may be needed
            if (curves[scurve]->Filled && curves[scurve]->Closed && running == false)
            {
                //start cap
                //find centroid of all points on first curve, cx, cy
                cx = 0;
                cy = 0;
                for (m = 0; m < NodesToUse; m++)
                {
                    tmp = Arrayn * NodesToUse + m;
                    cx += NodeX[tmp];
                    cy += NodeY[tmp];
                }
                cx /= NodesToUse;
                cy /= NodesToUse;
                cz = (GetZpos(Arrayn, stretches) + GetZpos(Arrayn - 1, stretches)) / 2;

                //now define a triangle strip with all a points as this
                TrigArray->resize(*TrigCount * 6 + (NodesToUse * 12) + 6); //resizes array
                //possible bug - do I need to initialise Tpos here?
                zposb = GetZpos(Arrayn, stretches);
                for (m = 0; m < NodesToUse; m++)
                {
                    tmp = Arrayn * NodesToUse + m;
                    (*TrigArray)[tpos] = 0;
                    (*TrigArray)[tpos + 1] = 0;
                    (*TrigArray)[tpos + 2] = 1;
                    (*TrigArray)[tpos + 3] = cx;
                    (*TrigArray)[tpos + 4] = cy;
                    (*TrigArray)[tpos + 5] = cz;

                    tmp = (Arrayn) * NodesToUse + m;
                    (*TrigArray)[tpos + 6] = NodeNormX[tmp];
                    (*TrigArray)[tpos + 7] = NodeNormY[tmp];
                    (*TrigArray)[tpos + 8] = NodeNormZ[tmp];
                    (*TrigArray)[tpos + 9] = NodeX[tmp];
                    (*TrigArray)[tpos + 10] = NodeY[tmp];
                    (*TrigArray)[tpos + 11] = zposb;
                    tpos += 12;
                }
                (*TrigArray)[tpos] = 10000000; //termination code
                tpos += 6;
                *TrigCount += NodesToUse * 2 + 1;
            }
            running = true;
            TrigArray->resize(*TrigCount * 6 + (NodesToUse * 12)  + 6);
            tpos = *TrigCount * 6;
            zposa = GetZpos(Arrayn, stretches);
            zposb = GetZpos(Arrayn + 1, stretches);
            for (m = 0; m < NodesToUse; m++)
            {
                tmp = Arrayn * NodesToUse + m;
                (*TrigArray)[tpos] = NodeNormX[tmp];
                (*TrigArray)[tpos + 1] = NodeNormY[tmp];
                (*TrigArray)[tpos + 2] = NodeNormZ[tmp];
                (*TrigArray)[tpos + 3] = NodeX[tmp];
                (*TrigArray)[tpos + 4] = NodeY[tmp];
                (*TrigArray)[tpos + 5] = zposa;

                tmp = (Arrayn + 1) * NodesToUse + m;
                (*TrigArray)[tpos + 6] = NodeNormX[tmp];
                (*TrigArray)[tpos + 7] = NodeNormY[tmp];
                (*TrigArray)[tpos + 8] = NodeNormZ[tmp];
                (*TrigArray)[tpos + 9] = NodeX[tmp];
                (*TrigArray)[tpos + 10] = NodeY[tmp];
                (*TrigArray)[tpos + 11] = zposb;
                tpos += 12;
            }
            (*TrigArray)[tpos] = 10000000; //termination code
            tpos += 6;
            *TrigCount += NodesToUse * 2 + 1;
        }
        if ((! (Present[Arrayn] && Present[Arrayn + 1]) || n == lastfile - 1) && running)
        {
            if ( n == lastfile - 1 && Present[Arrayn] && Present[Arrayn + 1]) Arrayn++;
            if ( curves[scurve]->Filled && curves[scurve]->Closed)
            {
                //end cap
                //find centroid of all points on last curve, cx, cy
                cx = 0;
                cy = 0;
                for (m = 0; m < NodesToUse; m++)
                {
                    tmp = Arrayn * NodesToUse + m;
                    cx += NodeX[tmp];
                    cy += NodeY[tmp];
                }
                cx /= NodesToUse;
                cy /= NodesToUse;
                cz = (GetZpos(Arrayn, stretches) + GetZpos(Arrayn + 1, stretches)) / 2;
                //cz = GetStretch(Arrayn + 1, stretches, Smax)

                //now define a triangle strip with all a points as this
                TrigArray->resize(*TrigCount * 6 + (NodesToUse * 12) + 6);
                zposb = GetZpos(Arrayn, stretches);
                for (m = 0; m < NodesToUse; m++)
                {
                    (*TrigArray)[tpos + 6] = 0;
                    (*TrigArray)[tpos + 7] = 0;
                    (*TrigArray)[tpos + 8] = -1;
                    (*TrigArray)[tpos + 9] = cx;
                    (*TrigArray)[tpos + 10] = cy;
                    (*TrigArray)[tpos + 11] = cz;

                    tmp = (Arrayn) * NodesToUse + m;
                    (*TrigArray)[tpos + 0] = NodeNormX[tmp];
                    (*TrigArray)[tpos + 1] = NodeNormY[tmp];
                    (*TrigArray)[tpos + 2] = NodeNormZ[tmp];
                    (*TrigArray)[tpos + 3] = NodeX[tmp];
                    (*TrigArray)[tpos + 4] = NodeY[tmp];
                    (*TrigArray)[tpos + 5] = zposb;
                    tpos += 12;
                }
                (*TrigArray)[tpos] = 10000000; //termination code
                tpos += 6;
                TrigCount += NodesToUse * 2 + 1;
            }
            running = false;
        }
    }
}

void PopulateTriangleList(int OutObject, int firstfile, int lastfile, QList<double> *stretches, int resamps, QVector<double> *TrigArray, int *TrigCount)
{
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    int n;
    //ReDim OutTrigArray(0) As Double
    for (n = 0; n < outputObjects[OutObject]->CurveComponents.count(); n++)
        SurfaceCurve (n, firstfile, lastfile, stretches, resamps, TrigArray, TrigCount);
}


int GetGradientXPos(double pos, PointList *p)
{
    //get int and double parts of pos
    int intPart = (int)pos;
    double doublePart = pos - (double)intPart;
    if (doublePart < 0) doublePart = 0;
    if (doublePart > 1) doublePart = 1;

    int i0 = intPart - 1;
    if (i0 < 0) i0 += p->Count;
    if (i0 >= p->Count) i0 -= p->Count;
    int i1 = intPart;
    if (i1 < 0) i1 += p->Count;
    if (i1 >= p->Count) i1 -= p->Count;
    int i2 = intPart + 1;
    if (i2 < 0) i2 += p->Count;
    if (i2 >= p->Count) i2 -= p->Count;
    int i3 = intPart + 2;
    if (i3 < 0) i3 += p->Count;
    if (i3 >= p->Count) i3 -= p->Count;

    //points are, apparently, already in threshold space.
    return CatmullRomSpline(doublePart, (*p).X[i0], (*p).X[i1], (*p).X[i2], (*p).X[i3]);

}


int GetGradientYPos(double pos, PointList *p)
{
    //get int and double parts of pos
    int intPart = (int)pos;
    double doublePart = pos - (double)intPart;
    if (doublePart < 0) doublePart = 0;
    if (doublePart > 1) doublePart = 1;

    int i0 = intPart - 1;
    if (i0 < 0) i0 += p->Count;
    if (i0 >= p->Count) i0 -= p->Count;
    int i1 = intPart;
    if (i1 < 0) i1 += p->Count;
    if (i1 >= p->Count) i1 -= p->Count;
    int i2 = intPart + 1;
    if (i2 < 0) i2 += p->Count;
    if (i2 >= p->Count) i2 -= p->Count;
    int i3 = intPart + 2;
    if (i3 < 0) i3 += p->Count;
    if (i3 >= p->Count) i3 -= p->Count;

    return CatmullRomSpline(doublePart, (*p).Y[i0], (*p).Y[i1], (*p).Y[i2], (*p).Y[i3]);

}


// for gradients system. Sample - in threshold image space - a series of positions
// Assumed lists are empty
void GetPointsOnSpline(int curveIndex, QList<int> *xPos, QList<int> *yPos)
{
    const QList<Curve *> curves = requireProject()->curves();
    xPos->clear();
    yPos->clear();

    Curve *cv = curves[curveIndex];
    PointList *p = cv->SplinePoints[requireProject()->currentFile()];

    // No nodes on this slice: no points (the spline helpers would index an empty list)
    if (p->Count == 0) return;

    int pointCount = p->Count;
    double posBase = 0;
    if (!cv->Closed)
    {
        pointCount -= 3;
        posBase = 1;
    }
    double posAdd;

    const int gradientDensity = requireProject()->generationSettings().gradientDensity;
    int numberOfPoints = gradientDensity * pointCount + 1;
    //qDebug()<<numberOfPoints;
    if (gradientDensity == 0)
    {
        posAdd = 0;
        numberOfPoints = 1;
    }
    else
        posAdd = 1.0 / (double)gradientDensity;

    for (int i = 0; i < numberOfPoints; i++)
    {

        xPos->append(GetGradientXPos(posBase + i * posAdd, p));
        yPos->append(GetGradientYPos(posBase + i * posAdd, p));
    }
}
