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

#include "app/failurereport.h"
#include "project/curve.h"
#include "processing/curves.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "project/projectmanager.h"
#include <math.h>

#include <QImage>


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

int wrapSpline(int a, int c) //vb version passed curve number as c, this wants the number of spline points
{
    if (a < 0) return a + c;
    if (a < c) return a;
    return a - c;
}


double dCatmullRomSpline(double x, double v1, double v2, double v3, double v4)
{
    double c1, c2, c3, c4;

    c1 = M12 * v2;
    c2 = M21 * v1 + M23 * v3;
    c3 = M31 * v1 + M32 * v2 + M33 * v3 + M34 * v4;
    c4 = M41 * v1 + M42 * v2 + M43 * v3 + M44 * v4;

    return (((c4 * x + c3) * x + c2) * x + c1);
}


int catmullRomSpline(double x, double v1, double v2, double v3, double v4)
{
    double c1, c2, c3, c4;

    c1 = M12 * v2;
    c2 = M21 * v1 + M23 * v3;
    c3 = M31 * v1 + M32 * v2 + M33 * v3 + M34 * v4;
    c4 = M41 * v1 + M42 * v2 + M43 * v3 + M44 * v4;

    return static_cast<int>(qRound(((c4 * x + c3) * x + c2) * x + c1));
}

int limitx(Project &project, int x)
{
    const ProjectGeometry geometry = project.geometry();
    if (x >= geometry.fwidth) return geometry.fwidth;
    if (x < 0) return 0;
    return x;
}

double limitx(Project &project, double x)
{
    const ProjectGeometry geometry = project.geometry();
    if (x >= static_cast<double>(geometry.fwidth)) return static_cast<double>(geometry.fwidth);
    if (x < 0) return 0;
    return x;
}

int limity(Project &project, int y)
{
    const ProjectGeometry geometry = project.geometry();
    if (y >= geometry.fwidth) return geometry.fwidth;
    if (y < 0) return 0;
    return y;
}

double limity(Project &project, double y)
{
    const ProjectGeometry geometry = project.geometry();
    if (y >= static_cast<double>(geometry.fwidth)) return static_cast<double>(geometry.fwidth);
    if (y < 0) return 0;
    return y;
}

void addNode(Project &project)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();

    int sn, sm, sx, sy, d, mind, mindSegment = 0;
    double sm2, mx, my;

    if (project.selectedCurve() == -1 || project.currentMode() != EditMode::Curve) return; //Not appropriate
    if (curves[project.selectedCurve()]->automaticallyInterpolated)
    {
        showMessageBox(
            "Nodes cannot be added to an automatically "
            "interpolated curve. Stop automatic interpolation "
            "first.");
        return;
    }

    project.setFileDirty(project.currentFile(), true);
    mx = static_cast<double>(guiState().lastMouseX()) / static_cast<double>(geometry.colMonoScale);
    my = static_cast<double>(guiState().lastMouseY()) / static_cast<double>(geometry.colMonoScale);

    if (curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->count == 0)
    {
        //initial create - have to have 4 nodes - create then get out
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->count = 4;

        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.append(mx);
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.append(limity(project, my + 5));

        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.append(mx);
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.append(my);

        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.append(limitx(project, mx + 5));
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.append(my);

        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.append(limitx(project, mx + 5));
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.append(limity(project, my + 5));

        project.setCurvesDirty(true);
        project.setCurvesUndoDirty(true);

        return;
    }

    //first trick - find the line point which we are closest too...
    mind = 10000000;

    PointList *p = curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity];
    if (curves[project.selectedCurve()]->closed)   //closed loop
    {
        for (sn = 0; sn < p->count; sn++)   //all the line segments
        {
            for (sm = 1; sm < 10; sm++)
            {
                sm2 = static_cast<double>(sm) / 10;

                sx = catmullRomSpline(sm2, p->x[wrapSpline(sn - 1, p->count)], p->x[wrapSpline(sn, p->count)], p->x[wrapSpline(sn + 1, p->count)], p->x[wrapSpline(sn + 2, p->count)]);
                sy = catmullRomSpline(sm2, p->y[wrapSpline(sn - 1, p->count)], p->y[wrapSpline(sn, p->count)], p->y[wrapSpline(sn + 1, p->count)], p->y[wrapSpline(sn + 2, p->count)]);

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
        for (sn = 1; sn < (p->count - 2); sn++)   //all the segments
        {
            for (sm = 1; sm < 10; sm++)
            {
                sm2 = double(sm) / 10;

                sx = catmullRomSpline(sm2, p->x[wrapSpline(sn - 1, p->count)], p->x[wrapSpline(sn, p->count)], p->x[wrapSpline(sn + 1, p->count)], p->x[wrapSpline(sn + 2, p->count)]);
                sy = catmullRomSpline(sm2, p->y[wrapSpline(sn - 1, p->count)], p->y[wrapSpline(sn, p->count)], p->y[wrapSpline(sn + 1, p->count)], p->y[wrapSpline(sn + 2, p->count)]);

                d = static_cast<int>((sx - mx) * (sx - mx) + (sy - my) * (sy - my));
                if (d < mind)
                {
                    mind = d;
                    mindSegment = sn;
                }
            }
        }
    }
    p->x.insert(mindSegment + 1, mx);
    p->y.insert(mindSegment + 1, my);
    p->count++;
    project.setCurvesDirty(true);
    project.setCurvesUndoDirty(true);
}

void killNode(Project &project, const std::function<bool()> &confirmRemoveAllPoints)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    if (project.selectedCurve() >= 0
            && curves[project.selectedCurve()]->automaticallyInterpolated)
    {
        showMessageBox(
            "Nodes cannot be removed from an automatically "
            "interpolated curve. Stop automatic interpolation "
            "first.");
        return;
    }

    //find node
    int node = findClosestNode(project, static_cast<double>(guiState().lastMouseX()), static_cast<double>(guiState().lastMouseY()));
    project.setFileDirty(project.currentFile(), true);

    if (node >= 0)   //selected curve must be 0 or more for this to be the case
    {
        if (curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->count == 4)
        {
            if (confirmRemoveAllPoints())
            {
                curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->count = 0;
                curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.clear();
                curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.clear();
            }
            return;
        }

        //remove the specified node then redraw
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->count--;
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->x.removeAt(node);
        curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity]->y.removeAt(node);
        project.setCurvesDirty(true);
        project.setCurvesUndoDirty(true);
        return;
    }
}


int findClosestNode(Project &project, double x, double y)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    //Which of the spline points is closest?
    double d, d2, min;
    int n, which;
    if (project.selectedCurve() == -1) return -1;
    PointList *p = curves[project.selectedCurve()]->splinePoints[project.currentFile() * slices.zsparsity];

    which = -1;
    min = 350;

    for (n = 0; n < p->count; n++)
    {
        //get distance
        d = p->x[n] * geometry.colMonoScale - x;
        d *= d;
        d2 = p->y[n] * geometry.colMonoScale - y;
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

void setCurveAutomationError(
    QString *errorMessage,
    const QString &message)
{
    if (errorMessage != nullptr)
        *errorMessage = message;
}

void markCurveRangeDirty(Project &project,
                         const Curve *curve,
                         int firstStoredSlice,
                         int lastStoredSlice)
{
    project.setCurvesDirty(true);
    project.setCurvesUndoDirty(true);
    if (curve->segment == 0 || project.filesDirty().isEmpty())
        return;

    const ProjectSlices slices = project.slices();
    const int firstFile = qMax(0, firstStoredSlice / slices.zsparsity);
    const int lastFile = qMin(
                             project.filesDirty().size() - 1,
                             lastStoredSlice / slices.zsparsity);
    for (int file = firstFile; file <= lastFile; file++)
        project.setFileDirty(file, true);
}

bool automatedCurveIsConsistent(
    const Curve *curve,
    QString *errorMessage = nullptr)
{
    if (curve == nullptr
            || !curve->automaticallyInterpolated
            || curve->automaticStartSlice < 0
            || curve->automaticEndSlice
            >= curve->splinePoints.size()
            || curve->automaticStartSlice
            >= curve->automaticEndSlice)
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The automatic curve range is invalid."));
        return false;
    }

    const int nodeCount =
        curve->splinePoints[curve->automaticStartSlice]
        ->count;
    if (nodeCount <= 0)
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The automatic curve has no nodes."));
        return false;
    }

    for (int slice = curve->automaticStartSlice;
            slice <= curve->automaticEndSlice;
            slice++)
    {
        const PointList *points = curve->splinePoints[slice];
        if (points->count != nodeCount
                || points->x.size() != nodeCount
                || points->y.size() != nodeCount
                || points->fixed.size() != nodeCount)
        {
            setCurveAutomationError(
                errorMessage,
                QStringLiteral(
                    "The automatic curve has inconsistent "
                    "node data."));
            return false;
        }
    }

    const PointList *first =
        curve->splinePoints[curve->automaticStartSlice];
    const PointList *last =
        curve->splinePoints[curve->automaticEndSlice];
    if (first->fixed.contains(char(0))
            || last->fixed.contains(char(0)))
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Every node on the first and last slices "
                "must be fixed."));
        return false;
    }
    return true;
}

bool interpolateAutomatedCurveNode(
    Curve *curve,
    int nodeIndex)
{
    if (!automatedCurveIsConsistent(curve)
            || nodeIndex < 0
            || nodeIndex
            >= curve->splinePoints[
                curve->automaticStartSlice]
            ->count)
    {
        return false;
    }

    int previousFixed = curve->automaticStartSlice;
    for (int slice = curve->automaticStartSlice + 1;
            slice <= curve->automaticEndSlice;
            slice++)
    {
        PointList *points = curve->splinePoints[slice];
        if (points->fixed.at(nodeIndex) == 0)
            continue;

        const int nextFixed = slice;
        const PointList *first =
            curve->splinePoints[previousFixed];
        const PointList *last =
            curve->splinePoints[nextFixed];
        const double span = nextFixed - previousFixed;
        for (int calculatedSlice = previousFixed + 1;
                calculatedSlice < nextFixed;
                calculatedSlice++)
        {
            const double ratio =
                (calculatedSlice - previousFixed) / span;
            PointList *calculated =
                curve->splinePoints[calculatedSlice];
            calculated->x[nodeIndex] =
                first->x[nodeIndex]
                + (last->x[nodeIndex] - first->x[nodeIndex])
                * ratio;
            calculated->y[nodeIndex] =
                first->y[nodeIndex]
                + (last->y[nodeIndex] - first->y[nodeIndex])
                * ratio;
        }
        previousFixed = nextFixed;
    }
    return previousFixed == curve->automaticEndSlice;
}

}

bool automateCurve(Project &project,
                   int curveIndex,
                   int firstSlice,
                   int lastSlice,
                   int sourceSlice,
                   QString *errorMessage)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
    {
        setCurveAutomationError(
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
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Select at least two slices containing the "
                "curve source slice."));
        return false;
    }

    Curve *curve = curves[curveIndex];
    if (curve->automaticallyInterpolated)
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "This curve is already automatically "
                "interpolated."));
        return false;
    }

    const int firstStoredSlice = firstSlice * slices.zsparsity;
    const int lastStoredSlice = lastSlice * slices.zsparsity;
    const int sourceStoredSlice = sourceSlice * slices.zsparsity;
    if (lastStoredSlice >= curve->splinePoints.size())
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The selected range is outside the curve "
                "data."));
        return false;
    }

    const PointList *source =
        curve->splinePoints[sourceStoredSlice];
    if (source->count <= 0
            || source->x.size() != source->count
            || source->y.size() != source->count)
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "The source slice has no valid curve data."));
        return false;
    }

    for (int slice = 0;
            slice < curve->splinePoints.size();
            slice++)
    {
        if (slice != sourceStoredSlice
                && curve->splinePoints[slice]->count > 0)
        {
            setCurveAutomationError(
                errorMessage,
                QStringLiteral(
                    "The curve already has data outside its "
                    "single source slice. Remove that data "
                    "before automating it."));
            return false;
        }
    }

    const QList<double> sourceX = source->x;
    const QList<double> sourceY = source->y;
    const int nodeCount = source->count;
    for (int slice = firstStoredSlice;
            slice <= lastStoredSlice;
            slice++)
    {
        PointList *points = curve->splinePoints[slice];
        points->x = sourceX;
        points->y = sourceY;
        points->count = nodeCount;
        points->fixed.fill(
            slice == firstStoredSlice
            || slice == lastStoredSlice
            ? char(1)
            : char(0),
            nodeCount);
    }

    curve->automaticallyInterpolated = true;
    curve->automaticStartSlice = firstStoredSlice;
    curve->automaticEndSlice = lastStoredSlice;
    markCurveRangeDirty(project,
                        curve,
                        firstStoredSlice,
                        lastStoredSlice);
    return true;
}

void deautomateCurve(Project &project, int curveIndex)
{
    const QList<Curve *> curves = project.curves();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return;

    Curve *curve = curves[curveIndex];
    for (PointList *points : curve->splinePoints)
        points->fixed.clear();
    curve->automaticallyInterpolated = false;
    curve->automaticStartSlice = -1;
    curve->automaticEndSlice = -1;
    project.setCurvesDirty(true);
    project.setCurvesUndoDirty(true);
}

bool recalculateAutomatedCurve(Project &project, int curveIndex)
{
    const QList<Curve *> curves = project.curves();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return false;
    Curve *curve = curves[curveIndex];
    if (!automatedCurveIsConsistent(curve))
        return false;

    const int nodeCount =
        curve->splinePoints[curve->automaticStartSlice]
        ->count;
    for (int node = 0; node < nodeCount; node++)
    {
        if (!interpolateAutomatedCurveNode(curve, node))
            return false;
    }
    markCurveRangeDirty(project,
                        curve,
                        curve->automaticStartSlice,
                        curve->automaticEndSlice);
    return true;
}

bool fixAndInterpolateCurveNode(Project &project,
                                int curveIndex,
                                int sliceIndex,
                                int nodeIndex,
                                bool wholeCurve)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
        return false;
    Curve *curve = curves[curveIndex];
    const int storedSlice = sliceIndex * slices.zsparsity;
    if (!automatedCurveIsConsistent(curve)
            || storedSlice < curve->automaticStartSlice
            || storedSlice > curve->automaticEndSlice)
    {
        return false;
    }

    PointList *points = curve->splinePoints[storedSlice];
    if (nodeIndex < 0 || nodeIndex >= points->count)
        return false;

    if (wholeCurve)
    {
        points->fixed.fill(char(1), points->count);
        return recalculateAutomatedCurve(project, curveIndex);
    }

    points->fixed[nodeIndex] = 1;
    const bool result =
        interpolateAutomatedCurveNode(curve, nodeIndex);
    if (result)
    {
        markCurveRangeDirty(project,
                            curve,
                            curve->automaticStartSlice,
                            curve->automaticEndSlice);
    }
    return result;
}

bool releaseAutomatedCurveNode(Project &project,
                               int curveIndex,
                               int sliceIndex,
                               int nodeIndex,
                               bool wholeSlice,
                               QString *errorMessage)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    if (curveIndex < 0 || curveIndex >= curves.size())
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral("No curve is selected."));
        return false;
    }
    Curve *curve = curves[curveIndex];
    const int storedSlice = sliceIndex * slices.zsparsity;
    if (!automatedCurveIsConsistent(curve, errorMessage))
        return false;
    if (storedSlice <= curve->automaticStartSlice
            || storedSlice >= curve->automaticEndSlice)
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "Nodes on the first and last automatic "
                "slices must remain fixed."));
        return false;
    }

    PointList *points = curve->splinePoints[storedSlice];
    if (!wholeSlice
            && (nodeIndex < 0 || nodeIndex >= points->count))
    {
        setCurveAutomationError(
            errorMessage,
            QStringLiteral(
                "There is no curve node under the cursor."));
        return false;
    }

    if (wholeSlice)
    {
        points->fixed.fill(char(0), points->count);
        return recalculateAutomatedCurve(project, curveIndex);
    }

    points->fixed[nodeIndex] = 0;
    const bool result =
        interpolateAutomatedCurveNode(curve, nodeIndex);
    if (result)
    {
        markCurveRangeDirty(project,
                            curve,
                            curve->automaticStartSlice,
                            curve->automaticEndSlice);
    }
    return result;
}


void scanlineFill(Project &project, int c, CurveColours colours, QImage *thresh, class PointList *pointList)
{
    PixelBuffersLocker pixelsLocker(project);
    QVector<int> &segmentMapBuffer = project.segmentMap();
    QByteArray &maskBuffer = project.masks();
    const QList<Curve *> curves = project.curves();
    const QList<Mask *> maskSettings = project.maskSettings();
    const QList<Segment *> segments = project.segments();
    const ProjectGeometry geometry = project.geometry();
    //Direct conversion from VB

    Curve *cv = curves[c];
    int n, m, apos;
    QList <double> intersections;
    int intercount;
    double acth, r;
    bool fill;
    int nextiter;
    uchar *data = thresh->bits();

    uchar red = 0, g = 0, b = 0;
    if (colours == CurveColours::Curve || cv->segment == 0)
    {
        //use spline colours
        red = static_cast<uchar> (cv->colour[0]);
        g = static_cast<uchar> (cv->colour[1]);
        b = static_cast<uchar> (cv->colour[2]);
    }
    else if (colours == CurveColours::Segment)     //seg colours
    {
        red = static_cast<uchar>(segments[(cv->segment) - 1]->colour[0]);
        g = static_cast<uchar>(segments[(cv->segment) - 1]->colour[1]);
        b = static_cast<uchar>(segments[(cv->segment) - 1]->colour[2]);
    }

    if (pointList->count == 0) return;
    //This needs an explanation!
    //LpointList are the points plotted in the normal line mode
    // - forming a fairly closely packed set of straight lines defining the shape
    //For each horizontal scanline, we work out the points of intersection with each of these lines
    //and stick them in a list
    //The list is then sorted, giving a set of on-off points for each scanline
    //all pixels in the line are then read through (starting at first on-point) and points plotted
    //turning on/off plotting as we go

    //put wrap around point in
    pointList->x.append(pointList->x[0]);
    pointList->y.append(pointList->y[0]);
    pointList->count++;

    for (n = 0; n < geometry.fheight; n++)
    {
        //new scanline
        intersections.clear();
        acth = n + 0.499;  //this is line y: avoid hitting points exactly
        intercount = 0;
        for (m = 0; m < ((pointList->count) - 1); m++)
        {
            //for each point
            if (pointList->y[m] < acth)
            {
                if (pointList->y[m + 1] > acth)
                {
                    //yep
                    r = (acth - pointList->y[m]) / (pointList->y[m + 1] - pointList->y[m]);
                    intersections.append(r * (pointList->x[m + 1] - pointList->x[m]) + pointList->x[m]);
                    intercount++;
                }
            }
            else if (pointList->y[m] > acth)
            {
                if (pointList->y[m + 1] < acth)
                {
                    //yep again, same code
                    r = (acth - pointList->y[m]) / (pointList->y[m + 1] - pointList->y[m]);
                    intersections.append(r * (pointList->x[m + 1] - pointList->x[m]) + pointList->x[m]);
                    intercount++;
                }
            }
        }
        //sanity check
        if (intercount % 2 != 0)
        {
            reportProgramError(QStringLiteral("Filling a curve: a scan line crosses its edge an odd number of times. That line is left unfilled."));
            continue;
        }

        if (intercount > 0)
        {
            //there are intersections!
            //sort them into order - this is insertion sort algorithm

            std::sort(intersections.begin(), intersections.end());

            //and make sure they can't go off the left!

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
                        segmentMapBuffer[n * geometry.fwidth + m] = cv->segment - 1;
                        if (colours != CurveColours::None || cv->segment == 0)
                        {
                            //use spline colours
                            RED(data, apos) = red;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            Mask *pixelMask = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - n - 1) * geometry.fwidth + m])];
                            RED(data, apos) = static_cast<uchar>(pixelMask->foreColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(pixelMask->foreColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(pixelMask->foreColour[2]);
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

void scanlineFillOutput(Project &project, int c, uchar *data, class PointList *pointList, QList <bool> *useMasks, uchar setval, const QByteArray &maskBuffer)
{
    const ProjectGeometry geometry = project.geometry();
    Q_UNUSED(c);
    int n, m;
    QList <double> intersections;
    int intercount;
    double acth, r;
    bool fill;
    int nextiter;

    if (pointList->count == 0) return;

    //put wrap around point in
    pointList->x.append(pointList->x[0]);
    pointList->y.append(pointList->y[0]);
    pointList->count++;


    for (n = 0; n < geometry.fheight; n++)
    {
        //new scanline
        intersections.clear();
        acth = n + 0.499;  //this is line y: avoid hitting points exactly
        intercount = 0;
        for (m = 0; m < ((pointList->count) - 1); m++)
        {
            //for each point
            if (pointList->y[m] < acth)
            {
                if (pointList->y[m + 1] > acth)
                {
                    //yep
                    r = (acth - pointList->y[m]) / (pointList->y[m + 1] - pointList->y[m]);
                    intersections.append(r * (pointList->x[m + 1] - pointList->x[m]) + pointList->x[m]);
                    intercount++;
                }
            }
            else if (pointList->y[m] > acth)
            {
                if (pointList->y[m + 1] < acth)
                {
                    //yep again, same code
                    r = (acth - pointList->y[m]) / (pointList->y[m + 1] - pointList->y[m]);
                    intersections.append(r * (pointList->x[m + 1] - pointList->x[m]) + pointList->x[m]);
                    intercount++;
                }
            }
        }
        //sanity check
        if (intercount % 2 != 0)
        {
            reportProgramError(QStringLiteral("Filling a curve: a scan line crosses its edge an odd number of times. That line is left unfilled."));
            continue;
        }

        if (intercount > 0)
        {
            //there are intersections!
            //sort them into order - this is insertion sort algorithm

            std::sort(intersections.begin(), intersections.end());

            //and make sure they can't go off the left!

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
                        if ((*useMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - n) * geometry.fwidth + m])]) data[n * geometry.fwidth + m] = setval;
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
    data[offset] = setval;
}

void drawCurveOutput(Project &project, int c, int file, uchar *data, QList <bool> *useMasks, bool remove, const QByteArray &maskBuffer)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    //This modified from C++ drawCurve rather than VB drawCurveOutput

    double d, d2, dist, sm2;
    int sn, sm, sx, sy;
    class PointList pointList; //the list for filling
    file *= slices.zsparsity;

    uchar setval;
    if (remove) setval = 0;
    else setval = 255;

    Curve *cv = curves[c];

    PointList *p;

    if (cv->splinePoints[file]->count == 0) return; //nothing to see here!

    p = cv->splinePoints[file];
    if (cv->closed)
    {
        pointList.x.clear();
        pointList.y.clear();
        pointList.count = 0;
        for (sn = 0; sn < p->count; sn++)
        {
            //work out distance
            d = p->x[wrapSpline(sn, p->count)] - p->x[wrapSpline(sn + 1, p->count)];

            d2 = p->y[wrapSpline(sn, p->count)] - p->y[wrapSpline(sn + 1, p->count)];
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

                    sx = catmullRomSpline(sm2, p->x[wrapSpline(sn - 1, p->count)], p->x[wrapSpline(sn, p->count)],
                                          p->x[wrapSpline(sn + 1, p->count)], p->x[wrapSpline(sn + 2, p->count)]);
                    sy = catmullRomSpline(sm2, p->y[wrapSpline(sn - 1, p->count)], p->y[wrapSpline(sn, p->count)],
                                          p->y[wrapSpline(sn + 1, p->count)], p->y[wrapSpline(sn + 2, p->count)]);

                    if (cv->filled)   //store them for scanline stuff even if off edge
                    {
                        pointList.x.append(sx);
                        pointList.y.append(sy);
                    }
                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                        if ((*useMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - sy) * geometry.fwidth + sx])]) data[sy * geometry.fwidth + sx] = setval;
                }
            }
        }
        pointList.count = pointList.x.count();
        if (cv->filled) scanlineFillOutput(project, c, data, &pointList, useMasks, setval, maskBuffer);
    }
    else     //open
    {
        for (sn = 1; sn <= (p->count - 3); sn++)   //all the segments
        {
            //work out distance
            d = p->x[sn] - p->x[sn + 1];
            d2 = p->y[sn] - p->y[sn + 1];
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

                    sx = catmullRomSpline(sm2, p->x[sn - 1], p->x[sn], p->x[sn + 1], p->x[sn + 2]);
                    sy = catmullRomSpline(sm2, p->y[sn - 1], p->y[sn], p->y[sn + 1], p->y[sn + 2]);

                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                        if ((*useMasks)[static_cast<quint8>(maskBuffer[(geometry.fheight - 1 - sy) * geometry.fwidth + sx])]) data[sy * geometry.fwidth + sx] = setval;
                }
            }
        }
    }
}


void drawCurve(Project &project, int c, CurveColours colours, int file, QImage *thresh)
{
    PixelBuffersLocker pixelsLocker(project);
    QVector<int> &segmentMapBuffer = project.segmentMap();
    QByteArray &maskBuffer = project.masks();
    const QList<Curve *> curves = project.curves();
    const QList<Mask *> maskSettings = project.maskSettings();
    const QList<Segment *> segments = project.segments();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();


//Direct translation from old VB sub
    double d, d2, dist, sm2;
    int sn, sm, sx, sy, apos;
    uchar *data;
    class PointList pointList; //the list for filling

    if (thresh->width() == 0) return; //can get here with empty QImage apparently
    data = thresh->bits();
    Curve *cv = curves[c];
    file *= slices.zsparsity;

    uchar r = 0, g = 0, b = 0;
    if (colours == CurveColours::Curve || cv->segment == 0)   //curve mode
    {
        //use spline colours
        r = static_cast<uchar>(cv->colour[0]);
        g = static_cast<uchar>(cv->colour[1]);
        b = static_cast<uchar>(cv->colour[2]);
    }
    else if (colours == CurveColours::Segment)     //seg colours //seg mode or similar
    {
        r = static_cast<uchar>(segments[(cv->segment) - 1]->colour[0]);
        g = static_cast<uchar>(segments[(cv->segment) - 1]->colour[1]);
        b = static_cast<uchar>(segments[(cv->segment) - 1]->colour[2]);
    }

    PointList *p;

    if (cv->splinePoints[file]->count == 0)
    {
        return;   //nothing to see here!
    }

    if (cv->segment == 0 && (project.selectedCurve() != c || project.currentMode() != EditMode::Curve)) return; //not in a segment - don't draw


    p = cv->splinePoints[file];

    if (cv->closed)
    {

        pointList.x.clear();
        pointList.y.clear();
        pointList.count = 0;
        for (sn = 0; sn < p->count; sn++)
        {
            //work out distance
            d = p->x[wrapSpline(sn, p->count)] - p->x[wrapSpline(sn + 1, p->count)];

            d2 = p->y[wrapSpline(sn, p->count)] - p->y[wrapSpline(sn + 1, p->count)];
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

                    sx = catmullRomSpline(sm2, p->x[wrapSpline(sn - 1, p->count)], p->x[wrapSpline(sn, p->count)],
                                          p->x[wrapSpline(sn + 1, p->count)], p->x[wrapSpline(sn + 2, p->count)]);
                    sy = catmullRomSpline(sm2, p->y[wrapSpline(sn - 1, p->count)], p->y[wrapSpline(sn, p->count)],
                                          p->y[wrapSpline(sn + 1, p->count)], p->y[wrapSpline(sn + 2, p->count)]);

                    if (cv->filled)   //store them for scanline stuff even if off edge
                    {
                        pointList.x.append(sx);
                        pointList.y.append(sy);
                    }
                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                    {
                        segmentMapBuffer[sy * geometry.fwidth + sx] = cv->segment - 1;
                        apos = (sy) * geometry.fwidth * 4 + sx * 4; //offset for array

                        if (colours != CurveColours::None || cv->segment == 0)
                        {
                            //use spline or segment colours
                            RED(data, apos) = r;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            Mask *pixelMask = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - sy - 1) * geometry.fwidth + sx])];
                            RED(data, apos) = static_cast<uchar>(pixelMask->foreColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(pixelMask->foreColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(pixelMask->foreColour[2]);
                        }
                    }
                }
            }
        }
        pointList.count = pointList.x.count();
        if (cv->filled) scanlineFill(project, c, colours, thresh, &pointList);
    }
    else     //open
    {

        for (sn = 1; sn <= (p->count - 3); sn++)   //all the segments
        {
            //work out distance
            d = p->x[sn] - p->x[sn + 1];
            d2 = p->y[sn] - p->y[sn + 1];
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

                    sx = catmullRomSpline(sm2, p->x[sn - 1], p->x[sn], p->x[sn + 1], p->x[sn + 2]);
                    sy = catmullRomSpline(sm2, p->y[sn - 1], p->y[sn], p->y[sn + 1], p->y[sn + 2]);

                    if (sy >= 0 && sy < geometry.fheight && sx >= 0 && sx < geometry.fwidth)
                    {
                        apos = (sy) * geometry.fwidth * 4 + sx * 4; //offset for array
                        segmentMapBuffer[sy * geometry.fwidth + sx] = cv->segment - 1;

                        if (colours != CurveColours::None || cv->segment == 0)
                        {
                            //use spline colours
                            RED(data, apos) = r;
                            GREEN(data, apos) = g;
                            BLUE(data, apos) = b;
                        }
                        else     //mask colours
                        {
                            Mask *pixelMask = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - sy - 1) * geometry.fwidth + sx])];
                            RED(data, apos) = static_cast<uchar>(pixelMask->foreColour[0]);
                            GREEN(data, apos) = static_cast<uchar>(pixelMask->foreColour[1]);
                            BLUE(data, apos) = static_cast<uchar>(pixelMask->foreColour[2]);
                        }
                    }
                }
            }
        }
    }
}



/* Now some function relating to direct curve surfacing. Directly translated from the VB */

double getLinearSplineLength(Project &project, int scurve, int filenum, QList <double> *nodeSpacings)
{
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    //calc and return spline length ignoring curvature of segments
    double s1, s2;
    int i;

    double getLinearSplineLength = 0;
    if (curves[scurve]->closed)
    {
        for (i = 1; i < curves[scurve]->splinePoints[filenum * slices.zsparsity]->count; i++)
        {
            s1 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[i] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[i - 1];
            s2 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[i] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[i - 1];
            getLinearSplineLength += (*nodeSpacings)[i] = sqrt(s1 * s1 + s2 * s2);
        }
        //and the 'wrapround' one
        s1 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[i - 1] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[0];
        s2 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[i - 1] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[0];
        getLinearSplineLength += (*nodeSpacings)[0] = sqrt(s1 * s1 + s2 * s2);
    }
    else
    {
        for (i = 2; i < curves[scurve]->splinePoints[filenum * slices.zsparsity]->count - 1; i++)
        {
            s1 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[i] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->x[i - 1];
            s2 = curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[i] - curves[scurve]->splinePoints[filenum * slices.zsparsity]->y[i - 1];
            getLinearSplineLength += (*nodeSpacings)[i] = sqrt(s1 * s1 + s2 * s2);
        }
    }
    return getLinearSplineLength;
}

void workOutNewNodes(Project &project, int scurve, int filenum, double splineLength, QList <double> *nodeSpacings, int nodesToUse, QList <double> *nodeX, QList <double> *nodeY,
                     QList <double> *nodeNormX,
                     QList <double> *nodeNormY, int arrayBase)
{
    const ProjectOutputSettings output = project.outputSettings();
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    Q_UNUSED(nodeNormY);
    int nextpoint, i, v1, v2, v3, v4, currentpoint;
    double distIncrement, currentpos, ratiopos,  ratiopos2, ratiopos1, scaledown;

    scaledown = output.xyDownsample;
    //work out X and Y for specified number of nodes along line
    //note fudge to get round issues from false rounding
    distIncrement = (splineLength / static_cast<double>(nodesToUse - 1)) - 0.00000001;
    PointList *p = curves[scurve]->splinePoints[filenum * slices.zsparsity];

    currentpos = 0;
    if (curves[scurve]->closed)
    {
        currentpoint = 0;
        nextpoint = 1;

        for (i = 0; i < nodesToUse; i++)
        {
            if (currentpos < (*nodeSpacings)[nextpoint])
            {
                if (currentpoint == 0)
                {
                    v1 = p->count - 1;
                    v2 = 0;
                    v3 = 1;
                    v4 = 2;
                }
                else if ( currentpoint == (p->count - 1))
                {
                    v1 = p->count - 2;
                    v2 = p->count - 1;
                    v3 = 0;
                    v4 = 1;
                }
                else if (currentpoint == (p->count - 2))
                {
                    v1 = p->count - 3;
                    v2 = p->count - 2;
                    v3 = p->count - 1;
                    v4 = 0;
                }
                else
                {
                    v1 = currentpoint - 1;
                    v2 = currentpoint;
                    v3 = currentpoint + 1;
                    v4 = currentpoint + 2;
                }

                ratiopos = currentpos / (*nodeSpacings)[nextpoint];
                (*nodeX)[i + arrayBase] = dCatmullRomSpline(ratiopos, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown;
                (*nodeY)[i + arrayBase] = dCatmullRomSpline(ratiopos, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown;

                //and the gradient - store x increase and y increase in nodeNormX, nodeNormY
                ratiopos2 = ratiopos + 0.01;
                if (ratiopos2 > 1) ratiopos2 = 1;
                ratiopos1 = ratiopos2 - 0.02;
                (*nodeNormX)[i + arrayBase] = dCatmullRomSpline(ratiopos2, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown
                                              - dCatmullRomSpline(ratiopos1, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown;
                (*nodeNormX)[i + arrayBase] = dCatmullRomSpline(ratiopos2, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown
                                              - dCatmullRomSpline(ratiopos1, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown;

                if (i != nodesToUse - 1)   //skip for last iteration
                {
                    currentpos += distIncrement;
                    while (currentpos > (*nodeSpacings)[nextpoint])
                    {
                        currentpos -= (*nodeSpacings)[nextpoint];
                        currentpoint++;
                        nextpoint = currentpoint + 1;
                        if (nextpoint > (p->count - 1)) nextpoint = 0;
                    }
                }
            }
        }
    }
    else
    {
        currentpoint = 1;
        for (i = 0; i < nodesToUse; i++)
        {
            if (currentpos < (*nodeSpacings)[currentpoint + 1])
            {
                v1 = currentpoint - 1;
                v2 = currentpoint;
                v3 = currentpoint + 1;
                v4 = currentpoint + 2;
                ratiopos = currentpos / (*nodeSpacings)[currentpoint + 1];
                (*nodeX)[i + arrayBase] = dCatmullRomSpline(ratiopos, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown;
                (*nodeY)[i + arrayBase] = dCatmullRomSpline(ratiopos, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown;

                //and the gradient - store x increase and y increase in nodeNormX, nodeNormY
                ratiopos2 = ratiopos + 0.01;
                if (ratiopos2 > 1) ratiopos2 = 1;
                ratiopos1 = ratiopos2 - 0.02;
                (*nodeNormX)[i + arrayBase] = dCatmullRomSpline(ratiopos2, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown
                                              - dCatmullRomSpline(ratiopos1, p->x[v1], p->x[v2], p->x[v3], p->x[v4]) / scaledown;
                (*nodeNormX)[i + arrayBase] = dCatmullRomSpline(ratiopos2, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown
                                              - dCatmullRomSpline(ratiopos1, p->y[v1], p->y[v2], p->y[v3], p->y[v4]) / scaledown;


                if (i != nodesToUse - 1)   //skip for last iteration
                {
                    currentpos = currentpos + distIncrement;
                    while (currentpos > (*nodeSpacings)[currentpoint + 1])
                        currentpos = currentpos - (*nodeSpacings)[currentpoint++ + 1];
                }
            }
        }
    }
}

double getStretch(int index, QList <double> *stretches, int lastIndex)
{
    if (index < 0) return (*stretches)[0] - (*stretches)[1]  - (*stretches)[0];
    if (index > lastIndex) return (*stretches)[lastIndex] + (*stretches)[lastIndex] - (*stretches)[lastIndex - 1];
    return (*stretches)[index];
}


double getZpos(int index, QList <double> *stretches)
{
    index++;
    if (index >= (stretches->size() - 1))
    {
        if (index == (stretches->size() - 1)) return (*stretches)[index];
        else return 0;
    }

    return (((*stretches)[index] + (*stretches)[index + 1])) / 2;
}

void surfaceCurve(Project &project, int scurve, int firstfile, int lastfile, QList <double> *stretches, int resamps, QVector <double> *trigArray, int *trigCount)
{
    const ProjectOutputSettings output = project.outputSettings();
    const QList<Curve *> curves = project.curves();
    const ProjectSlices slices = project.slices();
    int n, i, m, nodesToUse, tpos = 0;
    double splineLength;

    //find the biggest spline count
    int max = 0;
    for (i = firstfile; i <= lastfile; i++) if (max < curves[scurve]->splinePoints[i * slices.zsparsity]->count) max = curves[scurve]->splinePoints[i * slices.zsparsity]->count;
    QList <double> nodeSpacings;
    for (i = 0; i < max; i++) nodeSpacings.append(0); //initialise to 0's
    //should produce nodespacings of correct size

    QList <double> nodeX;
    QList <double> nodeY;
    QList <double> nodeNormX;
    QList <double> nodeNormY;
    QList <double> nodeNormZ;
    QList <bool> present;

    double zposa, zposb;
    int nodeBase;
    bool running;
    double v1x, v1y, v1z, v3x, v3y, v3z, cx, cy, cz;

    int arrayIndex, tmp, nstep, nmin, nmax, lastIndex;
    bool flag;
    double xyResample;
    Q_UNUSED(xyResample);

    xyResample = output.xyDownsample;
    lastIndex = lastfile - firstfile;
    nodesToUse = resamps; //for now

    //set up full size for arrays
    //Qvector is a trick, as we can't initialise Qlists to a set size

    QVector <double> temp(nodesToUse * (lastfile - firstfile + 1));
    nodeX = QList<double>::fromVector(temp);
    nodeY = QList<double>::fromVector(temp);
    nodeNormX = QList<double>::fromVector(temp);
    nodeNormY = QList<double>::fromVector(temp);
    nodeNormZ = QList<double>::fromVector(temp);

    QVector <bool> temp2(lastfile - firstfile + 1);
    present = QList<bool>::fromVector(temp2);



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
    arrayIndex = 0;
    for (n = nmin; n != nmax; n += nstep)
    {
        present[arrayIndex] = false;
        if (curves[scurve]->splinePoints[n * slices.zsparsity]->count > 0)
        {
            present[arrayIndex] = true;
            splineLength = getLinearSplineLength(project, scurve, n, &nodeSpacings);  //needs fnum
            nodeBase = arrayIndex * nodesToUse;  //first position in nodeX/Y arrays
            workOutNewNodes (project, scurve, n, splineLength, &nodeSpacings, nodesToUse, &nodeX, &nodeY, &nodeNormX, &nodeNormY, nodeBase);
        }
        arrayIndex++;
    }

    //OK, now we work out normals for each node
    running = false;
    for (n = firstfile + 1; n <= lastfile; n++)
    {
        arrayIndex = n - firstfile - 1;
        if (present[arrayIndex])
        {
            flag = false;
            if (n != nmax)
                if (present[arrayIndex + 1])
                {
                    flag = true;
                    //there is one next too
                    if (running == false)
                        v1z = getZpos(arrayIndex + 1, stretches) - getZpos(arrayIndex, stretches);
                    else
                        v1z = getZpos(arrayIndex + 1, stretches) - getZpos(arrayIndex - 1, stretches);

                    for (m = 0; m < nodesToUse; m++)
                    {
                        if (running == false)
                        {
                            //first one - use vector from this to next
                            v1x = nodeX[(arrayIndex + 1) * nodesToUse + m] - nodeX[arrayIndex * nodesToUse + m];
                            v1y = nodeY[(arrayIndex + 1) * nodesToUse + m] - nodeY[arrayIndex * nodesToUse + m];
                        }
                        else
                        {
                            //from last to next
                            v1x = nodeX[(arrayIndex + 1) * nodesToUse + m] - nodeX[(arrayIndex - 1) * nodesToUse + m];
                            v1y = nodeY[(arrayIndex + 1) * nodesToUse + m] - nodeY[(arrayIndex - 1) * nodesToUse + m];
                        }
                        //now do x product
                        v3x = 0 - v1z * nodeNormY[arrayIndex * nodesToUse + m];
                        v3y = v1z * nodeNormX[arrayIndex * nodesToUse + m];
                        v3z = v1x * nodeNormY[arrayIndex * nodesToUse + m] - v1y * nodeNormX[arrayIndex * nodesToUse + m];

                        nodeNormX[arrayIndex * nodesToUse + m] = v3x;
                        nodeNormY[arrayIndex * nodesToUse + m] = v3y;
                        nodeNormZ[arrayIndex * nodesToUse + m] = v3z;
                    }
                    running = true;
                }

            if (flag == false)   //this is just an else for the double if
            {
                //this is the last of a run, so
                v1z = (*stretches)[arrayIndex] - getStretch(arrayIndex - 1, stretches, lastIndex);
                v1z = getZpos(arrayIndex, stretches) - getZpos(arrayIndex, stretches);
                if (running)
                {
                    for (m = 0; m < nodesToUse; m++)
                    {
                        v1x = nodeX[(arrayIndex) * nodesToUse + m] - nodeX[(arrayIndex - 1) * nodesToUse + m];
                        v1y = nodeY[(arrayIndex) * nodesToUse + m] - nodeY[(arrayIndex - 1) * nodesToUse + m];

                        //now do x product
                        v3x = 0 - v1z * nodeNormY[arrayIndex * nodesToUse + m];
                        v3y = v1z * nodeNormX[arrayIndex * nodesToUse + m];
                        v3z = v1x * nodeNormY[arrayIndex * nodesToUse + m] - v1y * nodeNormX[arrayIndex * nodesToUse + m];

                        nodeNormX[arrayIndex * nodesToUse + m] = v3x;
                        nodeNormY[arrayIndex * nodesToUse + m] = v3y;
                        nodeNormZ[arrayIndex * nodesToUse + m] = v3z;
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
        arrayIndex = n - firstfile;
        if (present[arrayIndex] && present[arrayIndex + 1])
        {
            //is this the start? If so a cap may be needed
            if (curves[scurve]->filled && curves[scurve]->closed && running == false)
            {
                //start cap
                //find centroid of all points on first curve, cx, cy
                cx = 0;
                cy = 0;
                for (m = 0; m < nodesToUse; m++)
                {
                    tmp = arrayIndex * nodesToUse + m;
                    cx += nodeX[tmp];
                    cy += nodeY[tmp];
                }
                cx /= nodesToUse;
                cy /= nodesToUse;
                cz = (getZpos(arrayIndex, stretches) + getZpos(arrayIndex - 1, stretches)) / 2;

                //now define a triangle strip with all a points as this
                trigArray->resize(*trigCount * 6 + (nodesToUse * 12) + 6); //resizes array
                //possible bug - do I need to initialise Tpos here?
                zposb = getZpos(arrayIndex, stretches);
                for (m = 0; m < nodesToUse; m++)
                {
                    tmp = arrayIndex * nodesToUse + m;
                    (*trigArray)[tpos] = 0;
                    (*trigArray)[tpos + 1] = 0;
                    (*trigArray)[tpos + 2] = 1;
                    (*trigArray)[tpos + 3] = cx;
                    (*trigArray)[tpos + 4] = cy;
                    (*trigArray)[tpos + 5] = cz;

                    tmp = (arrayIndex) * nodesToUse + m;
                    (*trigArray)[tpos + 6] = nodeNormX[tmp];
                    (*trigArray)[tpos + 7] = nodeNormY[tmp];
                    (*trigArray)[tpos + 8] = nodeNormZ[tmp];
                    (*trigArray)[tpos + 9] = nodeX[tmp];
                    (*trigArray)[tpos + 10] = nodeY[tmp];
                    (*trigArray)[tpos + 11] = zposb;
                    tpos += 12;
                }
                (*trigArray)[tpos] = 10000000; //termination code
                tpos += 6;
                *trigCount += nodesToUse * 2 + 1;
            }
            running = true;
            trigArray->resize(*trigCount * 6 + (nodesToUse * 12)  + 6);
            tpos = *trigCount * 6;
            zposa = getZpos(arrayIndex, stretches);
            zposb = getZpos(arrayIndex + 1, stretches);
            for (m = 0; m < nodesToUse; m++)
            {
                tmp = arrayIndex * nodesToUse + m;
                (*trigArray)[tpos] = nodeNormX[tmp];
                (*trigArray)[tpos + 1] = nodeNormY[tmp];
                (*trigArray)[tpos + 2] = nodeNormZ[tmp];
                (*trigArray)[tpos + 3] = nodeX[tmp];
                (*trigArray)[tpos + 4] = nodeY[tmp];
                (*trigArray)[tpos + 5] = zposa;

                tmp = (arrayIndex + 1) * nodesToUse + m;
                (*trigArray)[tpos + 6] = nodeNormX[tmp];
                (*trigArray)[tpos + 7] = nodeNormY[tmp];
                (*trigArray)[tpos + 8] = nodeNormZ[tmp];
                (*trigArray)[tpos + 9] = nodeX[tmp];
                (*trigArray)[tpos + 10] = nodeY[tmp];
                (*trigArray)[tpos + 11] = zposb;
                tpos += 12;
            }
            (*trigArray)[tpos] = 10000000; //termination code
            tpos += 6;
            *trigCount += nodesToUse * 2 + 1;
        }
        if ((! (present[arrayIndex] && present[arrayIndex + 1]) || n == lastfile - 1) && running)
        {
            if ( n == lastfile - 1 && present[arrayIndex] && present[arrayIndex + 1]) arrayIndex++;
            if ( curves[scurve]->filled && curves[scurve]->closed)
            {
                //end cap
                //find centroid of all points on last curve, cx, cy
                cx = 0;
                cy = 0;
                for (m = 0; m < nodesToUse; m++)
                {
                    tmp = arrayIndex * nodesToUse + m;
                    cx += nodeX[tmp];
                    cy += nodeY[tmp];
                }
                cx /= nodesToUse;
                cy /= nodesToUse;
                cz = (getZpos(arrayIndex, stretches) + getZpos(arrayIndex + 1, stretches)) / 2;
                //cz = getStretch(arrayIndex + 1, stretches, lastIndex)

                //now define a triangle strip with all a points as this
                trigArray->resize(*trigCount * 6 + (nodesToUse * 12) + 6);
                zposb = getZpos(arrayIndex, stretches);
                for (m = 0; m < nodesToUse; m++)
                {
                    (*trigArray)[tpos + 6] = 0;
                    (*trigArray)[tpos + 7] = 0;
                    (*trigArray)[tpos + 8] = -1;
                    (*trigArray)[tpos + 9] = cx;
                    (*trigArray)[tpos + 10] = cy;
                    (*trigArray)[tpos + 11] = cz;

                    tmp = (arrayIndex) * nodesToUse + m;
                    (*trigArray)[tpos + 0] = nodeNormX[tmp];
                    (*trigArray)[tpos + 1] = nodeNormY[tmp];
                    (*trigArray)[tpos + 2] = nodeNormZ[tmp];
                    (*trigArray)[tpos + 3] = nodeX[tmp];
                    (*trigArray)[tpos + 4] = nodeY[tmp];
                    (*trigArray)[tpos + 5] = zposb;
                    tpos += 12;
                }
                (*trigArray)[tpos] = 10000000; //termination code
                tpos += 6;
                trigCount += nodesToUse * 2 + 1;
            }
            running = false;
        }
    }
}

void populateTriangleList(Project &project, int outObject, int firstfile, int lastfile, QList<double> *stretches, int resamps, QVector<double> *trigArray, int *trigCount)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    int n;
    //ReDim OutTrigArray(0) As Double
    for (n = 0; n < outputObjects[outObject]->curveComponents.count(); n++)
        surfaceCurve (project, n, firstfile, lastfile, stretches, resamps, trigArray, trigCount);
}


int getGradientXPos(double pos, PointList *p)
{
    //get int and double parts of pos
    int intPart = static_cast<int>(pos);
    double doublePart = pos - static_cast<double>(intPart);
    if (doublePart < 0) doublePart = 0;
    if (doublePart > 1) doublePart = 1;

    int i0 = intPart - 1;
    if (i0 < 0) i0 += p->count;
    if (i0 >= p->count) i0 -= p->count;
    int i1 = intPart;
    if (i1 < 0) i1 += p->count;
    if (i1 >= p->count) i1 -= p->count;
    int i2 = intPart + 1;
    if (i2 < 0) i2 += p->count;
    if (i2 >= p->count) i2 -= p->count;
    int i3 = intPart + 2;
    if (i3 < 0) i3 += p->count;
    if (i3 >= p->count) i3 -= p->count;

    //points are, apparently, already in threshold space.
    return catmullRomSpline(doublePart, (*p).x[i0], (*p).x[i1], (*p).x[i2], (*p).x[i3]);

}


int getGradientYPos(double pos, PointList *p)
{
    //get int and double parts of pos
    int intPart = static_cast<int>(pos);
    double doublePart = pos - static_cast<double>(intPart);
    if (doublePart < 0) doublePart = 0;
    if (doublePart > 1) doublePart = 1;

    int i0 = intPart - 1;
    if (i0 < 0) i0 += p->count;
    if (i0 >= p->count) i0 -= p->count;
    int i1 = intPart;
    if (i1 < 0) i1 += p->count;
    if (i1 >= p->count) i1 -= p->count;
    int i2 = intPart + 1;
    if (i2 < 0) i2 += p->count;
    if (i2 >= p->count) i2 -= p->count;
    int i3 = intPart + 2;
    if (i3 < 0) i3 += p->count;
    if (i3 >= p->count) i3 -= p->count;

    return catmullRomSpline(doublePart, (*p).y[i0], (*p).y[i1], (*p).y[i2], (*p).y[i3]);

}


// for gradients system. Sample - in threshold image space - a series of positions
// Assumed lists are empty
void getPointsOnSpline(Project &project, int curveIndex, QList<int> *xPos, QList<int> *yPos)
{
    const QList<Curve *> curves = project.curves();
    xPos->clear();
    yPos->clear();

    Curve *cv = curves[curveIndex];
    // A curve keeps its points at working slice x z sampling
    PointList *p = cv->splinePoints[project.currentFile() * project.slices().zsparsity];

    // No nodes on this slice: no points (the spline helpers would index an empty list)
    if (p->count == 0) return;

    int pointCount = p->count;
    double posBase = 0;
    if (!cv->closed)
    {
        pointCount -= 3;
        posBase = 1;
    }
    double posAdd;

    const int gradientDensity = project.generationSettings().gradientDensity;
    int numberOfPoints = gradientDensity * pointCount + 1;
    if (gradientDensity == 0)
    {
        posAdd = 0;
        numberOfPoints = 1;
    }
    else
        posAdd = 1.0 / static_cast<double>(gradientDensity);

    for (int i = 0; i < numberOfPoints; i++)
    {

        xPos->append(getGradientXPos(posBase + i * posAdd, p));
        yPos->append(getGradientYPos(posBase + i * posAdd, p));
    }
}
