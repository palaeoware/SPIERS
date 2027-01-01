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

#ifndef CURVEOUTPUT_H
#define CURVEOUTPUT_H

#include <QByteArray>
#include <QList>

class PointList;

/// The point number @p a stands for on a closed curve of @p c points
extern int wrapSpline(int a, int c);
/// The Catmull-Rom spline through @p v2 and @p v3, @p x of the way between them
extern int catmullRomSpline(double x, double v1, double v2, double v3, double v4);

/// The same, not rounded to a whole pixel
extern double dCatmullRomSpline(double x, double v1, double v2, double v3, double v4);

/**
 *
 * Draws a curve on one slice into @p data (@p width x @p height bytes, top row first): 255, or 0 if @p remove, where
 * the mask in @p maskBuffer (bottom row first) is in @p useMasks. Uses nothing but what it is given, so any thread can
 * call it.
 *
 **/
extern void drawCurvePointsOutput(const PointList &points, bool closed, bool filled, int width, int height, uchar *data, const QList<bool> &useMasks, bool remove,
                                  const QByteArray &maskBuffer);

#endif // CURVEOUTPUT_H
