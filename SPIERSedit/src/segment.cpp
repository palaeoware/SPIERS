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

#include "projectmanager.h"
#include "segment.h"

#include <QRandomGenerator>
#include <climits>
#include <cmath>

Segment::Segment(QString name)
{
    Id = requireProject()->newSegmentId();
    Name = name;
    quint64 n = static_cast<quint64>(50.0 * static_cast<double>(QRandomGenerator::global()->generate()));
    Colour[0] = 128 + int(static_cast<double>(126) * sin(static_cast<double>(n)));
    Colour[1] = 128 + int(static_cast<double>(126) * cos(static_cast<double>(n)));
    Colour[2] = 128 + int(static_cast<double>(127) * (static_cast<double>(QRandomGenerator::global()->generate()) / static_cast<double>(UINT_MAX)));

    LinPercent[0] = 100;
    LinPercent[1] = 100;
    LinPercent[2] = 100;
    LinGlobal = 100;
    LinInvert = false;

    // No polynomial has been fitted yet: zero the constants so they are not
    // left uninitialised and then written to the .spe file.
    PolyKall = 0.0;
    for (int i = 0; i < 10; i++)
    {
        PolyRedConsts[i] = 0.0;
        PolyGreenConsts[i] = 0.0;
        PolyBlueConsts[i] = 0.0;
    }
    PolyOrder = 4;
    PolySparse = 1;
    PolyRetries = 10;
    PolyConverge = 4;
    PolyContrast = 3;

    NeighbourBright = 1.0;
    NeighbourSparse = 1;
    NeighbourSingle = false;

    PolyScale = -1.0;

    RangeBase = 0;
    RangeTop = 255;
    RangeGradient = 1.0;
    RangeCenter = 1.0;

    Dirty = false;
    UndoDirty = false;
    ListOrder = requireProject()->segments().count();
    Locked = false;
    widgetitem = nullptr;
    Activated = true;
}
