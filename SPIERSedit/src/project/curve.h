/**
 * @file
 * Header: Curve, one curve of the project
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

#ifndef CURVE_H
#define CURVE_H

#include "project/pointlist.h"

#include <QList>
#include <QString>

class Project;

/**
 * @brief The Curve class — annotation curve (spline) across slices
 */
class Curve
{
public:
    Curve(Project &project, QString name);
    ~Curve();
    /**
     *
     * A curve linked to a segment draws into that segment on the slices it
     * has points on: marks those slices of @p project changed (for redrawing)
     * when the curve is added or removed. Does nothing for an unlinked curve.
     * The destructor marks nothing: whoever removes a curve calls this.
     *
     **/
    void markSegmentSlicesChanged(Project *project) const;

    int id;                                 /// Run-time identity (Project::newCurveId()), not saved: the undo history finds the curve by it
    QString name;
    int colour[3];                          /// RGB color
    bool closed;                            /// Closed curve
    bool filled;                            /// Filled region
    int segment;                            /// Associated segment (segment+1; 0 = none)
    bool automaticallyInterpolated;         /// Uses per-node interpolation keyframes
    int automaticStartSlice;                /// First managed SplinePoints index
    int automaticEndSlice;                  /// Last managed SplinePoints index
    QList<PointList *> splinePoints;        /// Points on each file/slice
    int listOrder;                          /// Display list position
};

#endif // CURVE_H
