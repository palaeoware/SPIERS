/**
 * @file
 * Header: One output slice of one object, as SPV files hold it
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

#ifndef COMPOSEDSLICE_H
#define COMPOSEDSLICE_H

#include <QByteArray>

/**
 *
 * One output slice of one object: its voxels and which squares of the slice may hold any, as SPV files and the link to
 * SPIERSview carry them.
 *
 **/
struct ComposedSlice
{
    bool isMade = false; /// False: not worked out yet, or out of date
    QByteArray data;     /// The voxels (qCompress()); empty if the slice holds none
    QByteArray grid;     /// A byte for each GRID_SCALE square: 255 if it or a neighbour holds voxels; empty with the data
};

#endif // COMPOSEDSLICE_H
