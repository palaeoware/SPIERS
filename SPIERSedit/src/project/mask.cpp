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

#include "project/mask.h"
#include "project/projectmanager.h"

#include <QRandomGenerator>
#include <climits>
#include <cmath>

Mask::Mask(Project &project, QString name)
{
    id = project.newMaskId();
    this->name = name;

    quint64 n = static_cast<quint64>(50.0 * static_cast<double>(QRandomGenerator::global()->generate()));

    foreColour[0] = 128 + static_cast<int>(static_cast<double>(126) * sin(static_cast<double>(n)));
    foreColour[1] = 128 + static_cast<int>(static_cast<double>(126) * cos(static_cast<double>(n)));
    foreColour[2] = 128 + static_cast<int>(static_cast<double>(127) * (static_cast<double>(QRandomGenerator::global()->generate()) / static_cast<double>(UINT_MAX)));

    contrast = 2;

    for (int m = 0; m < 3; m++)
    {
        backColour[m] = foreColour[m] / 3;
    }

    show = true;
    write = true;
    lock = false;
    listOrder = project.maskSettings().count();
}
