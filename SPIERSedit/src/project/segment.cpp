/**
 * @file
 * Source: Segment, one segment of the project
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

#include "project/projectmanager.h"
#include "project/segment.h"

#include <QRandomGenerator>
#include <climits>
#include <cmath>

Segment::Segment(Project &project, QString name)
{
    id = project.newSegmentId();
    this->name = name;
    quint64 n = static_cast<quint64>(50.0 * static_cast<double>(QRandomGenerator::global()->generate()));
    colour[0] = 128 + int(static_cast<double>(126) * sin(static_cast<double>(n)));
    colour[1] = 128 + int(static_cast<double>(126) * cos(static_cast<double>(n)));
    colour[2] = 128 + int(static_cast<double>(127) * (static_cast<double>(QRandomGenerator::global()->generate()) / static_cast<double>(UINT_MAX)));

    linPercent[0] = 100;
    linPercent[1] = 100;
    linPercent[2] = 100;
    linGlobal = 100;
    linInvert = false;

    // No polynomial has been fitted yet: zero the constants so they are not
    // left uninitialised and then written to the .spe file.
    polyKall = 0.0;
    for (int i = 0; i < 10; i++)
    {
        polyRedConsts[i] = 0.0;
        polyGreenConsts[i] = 0.0;
        polyBlueConsts[i] = 0.0;
    }
    polyOrder = 4;
    polySparse = 1;
    polyRetries = 10;
    polyConverge = 4;
    polyContrast = 3;

    neighbourBright = 1.0;
    neighbourSparse = 1;
    neighbourSingle = false;

    polyScale = -1.0;

    rangeBase = 0;
    rangeTop = 255;
    rangeGradient = 1.0;
    rangeCenter = 1.0;

    dirty = false;
    undoDirty = false;
    listOrder = project.segments().count();
    locked = false;
    activated = true;
}
