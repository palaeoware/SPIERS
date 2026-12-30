/**
 * @file
 * Header: Curves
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

#ifndef __CURVES_H__
#define __CURVES_H__

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QVector>

#include <functional>

class Project;

//maybe oneday make this modifyable?
#define TRIANGLE_DENSITY 100

extern void addNode(Project &project);
/// Removes the node of the selected curve nearest the mouse on the current slice. With only four
/// nodes left it removes them all if @p confirmRemoveAllPoints returns true, and none otherwise.
extern void killNode(Project &project, const std::function<bool()> &confirmRemoveAllPoints);
extern int findClosestNode(Project &project, double x, double y);
extern bool automateCurve(Project &project,
                          int curveIndex,
                          int firstSlice,
                          int lastSlice,
                          int sourceSlice,
                          QString *errorMessage = nullptr);
extern void deautomateCurve(Project &project, int curveIndex);
extern bool fixAndInterpolateCurveNode(Project &project,
                                       int curveIndex,
                                       int sliceIndex,
                                       int nodeIndex,
                                       bool wholeCurve);
extern bool releaseAutomatedCurveNode(Project &project,
                                      int curveIndex,
                                      int sliceIndex,
                                      int nodeIndex,
                                      bool wholeSlice,
                                      QString *errorMessage = nullptr);
extern bool recalculateAutomatedCurve(Project &project, int curveIndex);
/**
 *
 * How drawCurve() colours a curve in the slice view. A curve not in a segment
 * always takes its own colour. (These were the plain ints 0 to 2.)
 *
 **/
enum class CurveColours
{
    Segment = 0, /// The colour of the curve's segment (segment and similar modes)
    Curve = 1,   /// The curve's own colour (curve mode)
    None = 2     /// No colour: only the segment map is written (mask mode, merged masks)
};
extern void drawCurve(Project &project, int c, CurveColours colours, int file, QImage *thresh);
/// Draw curve c of the given file into fullarray, where the mask in maskBuffer (the
/// current slice's masks, read only) is in useMasks. Takes no lock and calls no pixel
/// buffer accessor, so the SPV exporter can call it from its worker threads: the caller
/// holds the pixel buffers lock and passes the buffer in.
extern void drawCurveOutput(Project &project, int c, int file, uchar *fullarray, QList <bool> *useMasks, bool remove, const QByteArray &maskBuffer);
extern void populateTriangleList(Project &project, int outObject, int firstfile, int lastfile, QList<double> *stretches, int resamps, QVector<double> *trigArray, int *trigCount);
extern void getPointsOnSpline(Project &project, int curveIndex, QList<int> *xPos, QList<int> *yPos);
#endif // __CURVES_H__
