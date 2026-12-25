/**
 * @file
 * Source: Mask, one mask of the project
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

#include "mask.h"
#include "projectmanager.h"

#include <QRandomGenerator>
#include <climits>
#include <cmath>

Mask::Mask(QString name)
{
    Id = requireProject()->newMaskId();
    Name = name;

    quint64 n = static_cast<quint64>(50.0 * static_cast<double>(QRandomGenerator::global()->generate()));

    ForeColour[0] = 128 + static_cast<int>(static_cast<double>(126) * sin(static_cast<double>(n)));
    ForeColour[1] = 128 + static_cast<int>(static_cast<double>(126) * cos(static_cast<double>(n)));
    ForeColour[2] = 128 + static_cast<int>(static_cast<double>(127) * (static_cast<double>(QRandomGenerator::global()->generate()) / static_cast<double>(UINT_MAX)));

    Contrast = 2;

    for (int m = 0; m < 3; m++)
    {
        BackColour[m] = ForeColour[m] / 3;
    }

    Show = true;
    Write = true;
    Lock = false;
    widgetitem = nullptr;
    ListOrder = requireProject()->maskSettings().count();
}
