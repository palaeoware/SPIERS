/**
 * @file
 * Source: Curve, one curve of the project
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

#include "curve.h"
#include "projectmanager.h"

#include <QRandomGenerator>
#include <climits>
#include <cmath>

Curve::Curve(QString name)
{
    const ProjectSlices slices = requireProject()->slices();
    Id = requireProject()->newCurveId();
    Name = name;
    quint64 n = static_cast<quint64>(50.0 * static_cast<double>(QRandomGenerator::global()->generate()));
    Colour[0] = 128 + int(static_cast<double>(126) * sin(static_cast<double>(n)));
    Colour[1] = 128 + int(static_cast<double>(126) * cos(static_cast<double>(n)));
    Colour[2] = 128 + int(static_cast<double>(127) * (static_cast<double>(QRandomGenerator::global()->generate()) / static_cast<double>(UINT_MAX)));

    Closed = false;
    Filled = false;
    Segment = 0;
    AutomaticallyInterpolated = false;
    AutomaticStartSlice = -1;
    AutomaticEndSlice = -1;

    for (int i = 0; i < slices.fullFiles.count(); i++)
    {
        SplinePoints.append(new PointList());
    }
    ListOrder = requireProject()->curves().count();
    widgetitem = nullptr;
}

Curve::~Curve()
{
    qDeleteAll(SplinePoints.begin(), SplinePoints.end());
}

void Curve::markSegmentSlicesChanged(Project *project) const
{
    if (Segment == 0) return;
    const ProjectSlices slices = project->slices();
    for (int slice = 0; slice < slices.files.count(); slice++)
    {
        const int stored = slice * slices.zsparsity;
        if (stored < SplinePoints.count() && SplinePoints[stored]->Count > 0) project->setFileDirty(slice, true);
    }
}
