/**
 * @file
 * Header: Marching cubes look-up tables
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

#ifndef MARCHINGCUBESTABLES_H
#define MARCHINGCUBESTABLES_H

/// The edges of a cell the surface crosses, one bit an edge, for each of the 256 cases
extern const int MARCHING_CUBES_EDGES[256];

/// The triangles of each case: three edges each, ending at -1. Their order sets which way the triangles face
extern const int MARCHING_CUBES_TRIANGLES[256][16];

#endif // MARCHINGCUBESTABLES_H
