/**
 * @file
 * Header: Drawing curves into output slices, from values alone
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

#include "processing/curveoutput.h"
#include "app/failurereport.h"
#include "project/pointlist.h"

#include <algorithm>
#include <math.h>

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

static void scanlineFillOutput(int width, int height, uchar *data, PointList *pointList, const QList<bool> &useMasks, uchar setval, const QByteArray &maskBuffer)
{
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


    for (n = 0; n < height; n++)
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
            for (m = qRound(intersections[0]); m < width; m++)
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
                        if (useMasks[static_cast<quint8>(maskBuffer[(height - 1 - n) * width + m])]) data[n * width + m] = setval;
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


void drawCurvePointsOutput(const PointList &points, bool closed, bool filled, int width, int height, uchar *data, const QList<bool> &useMasks, bool remove, const QByteArray &maskBuffer)
{
    //This modified from C++ drawCurve rather than VB drawCurveOutput

    double d, d2, dist, sm2;
    int sn, sm, sx, sy;
    PointList pointList; //the list for filling

    uchar setval;
    if (remove) setval = 0;
    else setval = 255;

    if (points.count == 0) return; //nothing to see here!

    const PointList *p = &points;
    if (closed)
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

                    if (filled)   //store them for scanline stuff even if off edge
                    {
                        pointList.x.append(sx);
                        pointList.y.append(sy);
                    }
                    if (sy >= 0 && sy < height && sx >= 0 && sx < width)
                        if (useMasks[static_cast<quint8>(maskBuffer[(height - 1 - sy) * width + sx])]) data[sy * width + sx] = setval;
                }
            }
        }
        pointList.count = pointList.x.count();
        if (filled) scanlineFillOutput(width, height, data, &pointList, useMasks, setval, maskBuffer);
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

                    if (sy >= 0 && sy < height && sx >= 0 && sx < width)
                        if (useMasks[static_cast<quint8>(maskBuffer[(height - 1 - sy) * width + sx])]) data[sy * width + sx] = setval;
                }
            }
        }
    }
}
