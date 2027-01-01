/**
 * @file
 * Header: Independent acceptance tests for the specified SliceSurfacer interface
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

#include "surfacing/marchingcubestables.h"
#include "surfacing/slicesurfacer.h"

#include <QByteArray>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <QPair>
#include <QRandomGenerator>
#include <QString>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QVector>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <memory>

namespace {

/**
 *
 * Literal snapshot of MarchingCubes::triTable from the committed algorithm.
 * The reference never reads the production tables or shares vertices while marching.
 *
 **/
static const int OLD_TRIANGLES[256][16] =
{
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 1, 9, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 8, 3, 9, 8, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, 1, 2, 10, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 2, 10, 0, 2, 9, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {2, 8, 3, 2, 10, 8, 10, 9, 8, -1, -1, -1, -1, -1, -1, -1},
    {3, 11, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 11, 2, 8, 11, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 9, 0, 2, 3, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 11, 2, 1, 9, 11, 9, 8, 11, -1, -1, -1, -1, -1, -1, -1},
    {3, 10, 1, 11, 10, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 10, 1, 0, 8, 10, 8, 11, 10, -1, -1, -1, -1, -1, -1, -1},
    {3, 9, 0, 3, 11, 9, 11, 10, 9, -1, -1, -1, -1, -1, -1, -1},
    {9, 8, 10, 10, 8, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 7, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 3, 0, 7, 3, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 1, 9, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 1, 9, 4, 7, 1, 7, 3, 1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 4, 7, 3, 0, 4, 1, 2, 10, -1, -1, -1, -1, -1, -1, -1},
    {9, 2, 10, 9, 0, 2, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1},
    {2, 10, 9, 2, 9, 7, 2, 7, 3, 7, 9, 4, -1, -1, -1, -1},
    {8, 4, 7, 3, 11, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {11, 4, 7, 11, 2, 4, 2, 0, 4, -1, -1, -1, -1, -1, -1, -1},
    {9, 0, 1, 8, 4, 7, 2, 3, 11, -1, -1, -1, -1, -1, -1, -1},
    {4, 7, 11, 9, 4, 11, 9, 11, 2, 9, 2, 1, -1, -1, -1, -1},
    {3, 10, 1, 3, 11, 10, 7, 8, 4, -1, -1, -1, -1, -1, -1, -1},
    {1, 11, 10, 1, 4, 11, 1, 0, 4, 7, 11, 4, -1, -1, -1, -1},
    {4, 7, 8, 9, 0, 11, 9, 11, 10, 11, 0, 3, -1, -1, -1, -1},
    {4, 7, 11, 4, 11, 9, 9, 11, 10, -1, -1, -1, -1, -1, -1, -1},
    {9, 5, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 5, 4, 0, 8, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 5, 4, 1, 5, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {8, 5, 4, 8, 3, 5, 3, 1, 5, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, 9, 5, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 0, 8, 1, 2, 10, 4, 9, 5, -1, -1, -1, -1, -1, -1, -1},
    {5, 2, 10, 5, 4, 2, 4, 0, 2, -1, -1, -1, -1, -1, -1, -1},
    {2, 10, 5, 3, 2, 5, 3, 5, 4, 3, 4, 8, -1, -1, -1, -1},
    {9, 5, 4, 2, 3, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 11, 2, 0, 8, 11, 4, 9, 5, -1, -1, -1, -1, -1, -1, -1},
    {0, 5, 4, 0, 1, 5, 2, 3, 11, -1, -1, -1, -1, -1, -1, -1},
    {2, 1, 5, 2, 5, 8, 2, 8, 11, 4, 8, 5, -1, -1, -1, -1},
    {10, 3, 11, 10, 1, 3, 9, 5, 4, -1, -1, -1, -1, -1, -1, -1},
    {4, 9, 5, 0, 8, 1, 8, 10, 1, 8, 11, 10, -1, -1, -1, -1},
    {5, 4, 0, 5, 0, 11, 5, 11, 10, 11, 0, 3, -1, -1, -1, -1},
    {5, 4, 8, 5, 8, 10, 10, 8, 11, -1, -1, -1, -1, -1, -1, -1},
    {9, 7, 8, 5, 7, 9, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 3, 0, 9, 5, 3, 5, 7, 3, -1, -1, -1, -1, -1, -1, -1},
    {0, 7, 8, 0, 1, 7, 1, 5, 7, -1, -1, -1, -1, -1, -1, -1},
    {1, 5, 3, 3, 5, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 7, 8, 9, 5, 7, 10, 1, 2, -1, -1, -1, -1, -1, -1, -1},
    {10, 1, 2, 9, 5, 0, 5, 3, 0, 5, 7, 3, -1, -1, -1, -1},
    {8, 0, 2, 8, 2, 5, 8, 5, 7, 10, 5, 2, -1, -1, -1, -1},
    {2, 10, 5, 2, 5, 3, 3, 5, 7, -1, -1, -1, -1, -1, -1, -1},
    {7, 9, 5, 7, 8, 9, 3, 11, 2, -1, -1, -1, -1, -1, -1, -1},
    {9, 5, 7, 9, 7, 2, 9, 2, 0, 2, 7, 11, -1, -1, -1, -1},
    {2, 3, 11, 0, 1, 8, 1, 7, 8, 1, 5, 7, -1, -1, -1, -1},
    {11, 2, 1, 11, 1, 7, 7, 1, 5, -1, -1, -1, -1, -1, -1, -1},
    {9, 5, 8, 8, 5, 7, 10, 1, 3, 10, 3, 11, -1, -1, -1, -1},
    {5, 7, 0, 5, 0, 9, 7, 11, 0, 1, 0, 10, 11, 10, 0, -1},
    {11, 10, 0, 11, 0, 3, 10, 5, 0, 8, 0, 7, 5, 7, 0, -1},
    {11, 10, 5, 7, 11, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {10, 6, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, 5, 10, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 0, 1, 5, 10, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 8, 3, 1, 9, 8, 5, 10, 6, -1, -1, -1, -1, -1, -1, -1},
    {1, 6, 5, 2, 6, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 6, 5, 1, 2, 6, 3, 0, 8, -1, -1, -1, -1, -1, -1, -1},
    {9, 6, 5, 9, 0, 6, 0, 2, 6, -1, -1, -1, -1, -1, -1, -1},
    {5, 9, 8, 5, 8, 2, 5, 2, 6, 3, 2, 8, -1, -1, -1, -1},
    {2, 3, 11, 10, 6, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {11, 0, 8, 11, 2, 0, 10, 6, 5, -1, -1, -1, -1, -1, -1, -1},
    {0, 1, 9, 2, 3, 11, 5, 10, 6, -1, -1, -1, -1, -1, -1, -1},
    {5, 10, 6, 1, 9, 2, 9, 11, 2, 9, 8, 11, -1, -1, -1, -1},
    {6, 3, 11, 6, 5, 3, 5, 1, 3, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 11, 0, 11, 5, 0, 5, 1, 5, 11, 6, -1, -1, -1, -1},
    {3, 11, 6, 0, 3, 6, 0, 6, 5, 0, 5, 9, -1, -1, -1, -1},
    {6, 5, 9, 6, 9, 11, 11, 9, 8, -1, -1, -1, -1, -1, -1, -1},
    {5, 10, 6, 4, 7, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 3, 0, 4, 7, 3, 6, 5, 10, -1, -1, -1, -1, -1, -1, -1},
    {1, 9, 0, 5, 10, 6, 8, 4, 7, -1, -1, -1, -1, -1, -1, -1},
    {10, 6, 5, 1, 9, 7, 1, 7, 3, 7, 9, 4, -1, -1, -1, -1},
    {6, 1, 2, 6, 5, 1, 4, 7, 8, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 5, 5, 2, 6, 3, 0, 4, 3, 4, 7, -1, -1, -1, -1},
    {8, 4, 7, 9, 0, 5, 0, 6, 5, 0, 2, 6, -1, -1, -1, -1},
    {7, 3, 9, 7, 9, 4, 3, 2, 9, 5, 9, 6, 2, 6, 9, -1},
    {3, 11, 2, 7, 8, 4, 10, 6, 5, -1, -1, -1, -1, -1, -1, -1},
    {5, 10, 6, 4, 7, 2, 4, 2, 0, 2, 7, 11, -1, -1, -1, -1},
    {0, 1, 9, 4, 7, 8, 2, 3, 11, 5, 10, 6, -1, -1, -1, -1},
    {9, 2, 1, 9, 11, 2, 9, 4, 11, 7, 11, 4, 5, 10, 6, -1},
    {8, 4, 7, 3, 11, 5, 3, 5, 1, 5, 11, 6, -1, -1, -1, -1},
    {5, 1, 11, 5, 11, 6, 1, 0, 11, 7, 11, 4, 0, 4, 11, -1},
    {0, 5, 9, 0, 6, 5, 0, 3, 6, 11, 6, 3, 8, 4, 7, -1},
    {6, 5, 9, 6, 9, 11, 4, 7, 9, 7, 11, 9, -1, -1, -1, -1},
    {10, 4, 9, 6, 4, 10, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 10, 6, 4, 9, 10, 0, 8, 3, -1, -1, -1, -1, -1, -1, -1},
    {10, 0, 1, 10, 6, 0, 6, 4, 0, -1, -1, -1, -1, -1, -1, -1},
    {8, 3, 1, 8, 1, 6, 8, 6, 4, 6, 1, 10, -1, -1, -1, -1},
    {1, 4, 9, 1, 2, 4, 2, 6, 4, -1, -1, -1, -1, -1, -1, -1},
    {3, 0, 8, 1, 2, 9, 2, 4, 9, 2, 6, 4, -1, -1, -1, -1},
    {0, 2, 4, 4, 2, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {8, 3, 2, 8, 2, 4, 4, 2, 6, -1, -1, -1, -1, -1, -1, -1},
    {10, 4, 9, 10, 6, 4, 11, 2, 3, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 2, 2, 8, 11, 4, 9, 10, 4, 10, 6, -1, -1, -1, -1},
    {3, 11, 2, 0, 1, 6, 0, 6, 4, 6, 1, 10, -1, -1, -1, -1},
    {6, 4, 1, 6, 1, 10, 4, 8, 1, 2, 1, 11, 8, 11, 1, -1},
    {9, 6, 4, 9, 3, 6, 9, 1, 3, 11, 6, 3, -1, -1, -1, -1},
    {8, 11, 1, 8, 1, 0, 11, 6, 1, 9, 1, 4, 6, 4, 1, -1},
    {3, 11, 6, 3, 6, 0, 0, 6, 4, -1, -1, -1, -1, -1, -1, -1},
    {6, 4, 8, 11, 6, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {7, 10, 6, 7, 8, 10, 8, 9, 10, -1, -1, -1, -1, -1, -1, -1},
    {0, 7, 3, 0, 10, 7, 0, 9, 10, 6, 7, 10, -1, -1, -1, -1},
    {10, 6, 7, 1, 10, 7, 1, 7, 8, 1, 8, 0, -1, -1, -1, -1},
    {10, 6, 7, 10, 7, 1, 1, 7, 3, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 6, 1, 6, 8, 1, 8, 9, 8, 6, 7, -1, -1, -1, -1},
    {2, 6, 9, 2, 9, 1, 6, 7, 9, 0, 9, 3, 7, 3, 9, -1},
    {7, 8, 0, 7, 0, 6, 6, 0, 2, -1, -1, -1, -1, -1, -1, -1},
    {7, 3, 2, 6, 7, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {2, 3, 11, 10, 6, 8, 10, 8, 9, 8, 6, 7, -1, -1, -1, -1},
    {2, 0, 7, 2, 7, 11, 0, 9, 7, 6, 7, 10, 9, 10, 7, -1},
    {1, 8, 0, 1, 7, 8, 1, 10, 7, 6, 7, 10, 2, 3, 11, -1},
    {11, 2, 1, 11, 1, 7, 10, 6, 1, 6, 7, 1, -1, -1, -1, -1},
    {8, 9, 6, 8, 6, 7, 9, 1, 6, 11, 6, 3, 1, 3, 6, -1},
    {0, 9, 1, 11, 6, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {7, 8, 0, 7, 0, 6, 3, 11, 0, 11, 6, 0, -1, -1, -1, -1},
    {7, 11, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {7, 6, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 0, 8, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 1, 9, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {8, 1, 9, 8, 3, 1, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1},
    {10, 1, 2, 6, 11, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, 3, 0, 8, 6, 11, 7, -1, -1, -1, -1, -1, -1, -1},
    {2, 9, 0, 2, 10, 9, 6, 11, 7, -1, -1, -1, -1, -1, -1, -1},
    {6, 11, 7, 2, 10, 3, 10, 8, 3, 10, 9, 8, -1, -1, -1, -1},
    {7, 2, 3, 6, 2, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {7, 0, 8, 7, 6, 0, 6, 2, 0, -1, -1, -1, -1, -1, -1, -1},
    {2, 7, 6, 2, 3, 7, 0, 1, 9, -1, -1, -1, -1, -1, -1, -1},
    {1, 6, 2, 1, 8, 6, 1, 9, 8, 8, 7, 6, -1, -1, -1, -1},
    {10, 7, 6, 10, 1, 7, 1, 3, 7, -1, -1, -1, -1, -1, -1, -1},
    {10, 7, 6, 1, 7, 10, 1, 8, 7, 1, 0, 8, -1, -1, -1, -1},
    {0, 3, 7, 0, 7, 10, 0, 10, 9, 6, 10, 7, -1, -1, -1, -1},
    {7, 6, 10, 7, 10, 8, 8, 10, 9, -1, -1, -1, -1, -1, -1, -1},
    {6, 8, 4, 11, 8, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 6, 11, 3, 0, 6, 0, 4, 6, -1, -1, -1, -1, -1, -1, -1},
    {8, 6, 11, 8, 4, 6, 9, 0, 1, -1, -1, -1, -1, -1, -1, -1},
    {9, 4, 6, 9, 6, 3, 9, 3, 1, 11, 3, 6, -1, -1, -1, -1},
    {6, 8, 4, 6, 11, 8, 2, 10, 1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, 3, 0, 11, 0, 6, 11, 0, 4, 6, -1, -1, -1, -1},
    {4, 11, 8, 4, 6, 11, 0, 2, 9, 2, 10, 9, -1, -1, -1, -1},
    {10, 9, 3, 10, 3, 2, 9, 4, 3, 11, 3, 6, 4, 6, 3, -1},
    {8, 2, 3, 8, 4, 2, 4, 6, 2, -1, -1, -1, -1, -1, -1, -1},
    {0, 4, 2, 4, 6, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 9, 0, 2, 3, 4, 2, 4, 6, 4, 3, 8, -1, -1, -1, -1},
    {1, 9, 4, 1, 4, 2, 2, 4, 6, -1, -1, -1, -1, -1, -1, -1},
    {8, 1, 3, 8, 6, 1, 8, 4, 6, 6, 10, 1, -1, -1, -1, -1},
    {10, 1, 0, 10, 0, 6, 6, 0, 4, -1, -1, -1, -1, -1, -1, -1},
    {4, 6, 3, 4, 3, 8, 6, 10, 3, 0, 3, 9, 10, 9, 3, -1},
    {10, 9, 4, 6, 10, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 9, 5, 7, 6, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, 4, 9, 5, 11, 7, 6, -1, -1, -1, -1, -1, -1, -1},
    {5, 0, 1, 5, 4, 0, 7, 6, 11, -1, -1, -1, -1, -1, -1, -1},
    {11, 7, 6, 8, 3, 4, 3, 5, 4, 3, 1, 5, -1, -1, -1, -1},
    {9, 5, 4, 10, 1, 2, 7, 6, 11, -1, -1, -1, -1, -1, -1, -1},
    {6, 11, 7, 1, 2, 10, 0, 8, 3, 4, 9, 5, -1, -1, -1, -1},
    {7, 6, 11, 5, 4, 10, 4, 2, 10, 4, 0, 2, -1, -1, -1, -1},
    {3, 4, 8, 3, 5, 4, 3, 2, 5, 10, 5, 2, 11, 7, 6, -1},
    {7, 2, 3, 7, 6, 2, 5, 4, 9, -1, -1, -1, -1, -1, -1, -1},
    {9, 5, 4, 0, 8, 6, 0, 6, 2, 6, 8, 7, -1, -1, -1, -1},
    {3, 6, 2, 3, 7, 6, 1, 5, 0, 5, 4, 0, -1, -1, -1, -1},
    {6, 2, 8, 6, 8, 7, 2, 1, 8, 4, 8, 5, 1, 5, 8, -1},
    {9, 5, 4, 10, 1, 6, 1, 7, 6, 1, 3, 7, -1, -1, -1, -1},
    {1, 6, 10, 1, 7, 6, 1, 0, 7, 8, 7, 0, 9, 5, 4, -1},
    {4, 0, 10, 4, 10, 5, 0, 3, 10, 6, 10, 7, 3, 7, 10, -1},
    {7, 6, 10, 7, 10, 8, 5, 4, 10, 4, 8, 10, -1, -1, -1, -1},
    {6, 9, 5, 6, 11, 9, 11, 8, 9, -1, -1, -1, -1, -1, -1, -1},
    {3, 6, 11, 0, 6, 3, 0, 5, 6, 0, 9, 5, -1, -1, -1, -1},
    {0, 11, 8, 0, 5, 11, 0, 1, 5, 5, 6, 11, -1, -1, -1, -1},
    {6, 11, 3, 6, 3, 5, 5, 3, 1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 10, 9, 5, 11, 9, 11, 8, 11, 5, 6, -1, -1, -1, -1},
    {0, 11, 3, 0, 6, 11, 0, 9, 6, 5, 6, 9, 1, 2, 10, -1},
    {11, 8, 5, 11, 5, 6, 8, 0, 5, 10, 5, 2, 0, 2, 5, -1},
    {6, 11, 3, 6, 3, 5, 2, 10, 3, 10, 5, 3, -1, -1, -1, -1},
    {5, 8, 9, 5, 2, 8, 5, 6, 2, 3, 8, 2, -1, -1, -1, -1},
    {9, 5, 6, 9, 6, 0, 0, 6, 2, -1, -1, -1, -1, -1, -1, -1},
    {1, 5, 8, 1, 8, 0, 5, 6, 8, 3, 8, 2, 6, 2, 8, -1},
    {1, 5, 6, 2, 1, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 3, 6, 1, 6, 10, 3, 8, 6, 5, 6, 9, 8, 9, 6, -1},
    {10, 1, 0, 10, 0, 6, 9, 5, 0, 5, 6, 0, -1, -1, -1, -1},
    {0, 3, 8, 5, 6, 10, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {10, 5, 6, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {11, 5, 10, 7, 5, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {11, 5, 10, 11, 7, 5, 8, 3, 0, -1, -1, -1, -1, -1, -1, -1},
    {5, 11, 7, 5, 10, 11, 1, 9, 0, -1, -1, -1, -1, -1, -1, -1},
    {10, 7, 5, 10, 11, 7, 9, 8, 1, 8, 3, 1, -1, -1, -1, -1},
    {11, 1, 2, 11, 7, 1, 7, 5, 1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, 1, 2, 7, 1, 7, 5, 7, 2, 11, -1, -1, -1, -1},
    {9, 7, 5, 9, 2, 7, 9, 0, 2, 2, 11, 7, -1, -1, -1, -1},
    {7, 5, 2, 7, 2, 11, 5, 9, 2, 3, 2, 8, 9, 8, 2, -1},
    {2, 5, 10, 2, 3, 5, 3, 7, 5, -1, -1, -1, -1, -1, -1, -1},
    {8, 2, 0, 8, 5, 2, 8, 7, 5, 10, 2, 5, -1, -1, -1, -1},
    {9, 0, 1, 5, 10, 3, 5, 3, 7, 3, 10, 2, -1, -1, -1, -1},
    {9, 8, 2, 9, 2, 1, 8, 7, 2, 10, 2, 5, 7, 5, 2, -1},
    {1, 3, 5, 3, 7, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 7, 0, 7, 1, 1, 7, 5, -1, -1, -1, -1, -1, -1, -1},
    {9, 0, 3, 9, 3, 5, 5, 3, 7, -1, -1, -1, -1, -1, -1, -1},
    {9, 8, 7, 5, 9, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {5, 8, 4, 5, 10, 8, 10, 11, 8, -1, -1, -1, -1, -1, -1, -1},
    {5, 0, 4, 5, 11, 0, 5, 10, 11, 11, 3, 0, -1, -1, -1, -1},
    {0, 1, 9, 8, 4, 10, 8, 10, 11, 10, 4, 5, -1, -1, -1, -1},
    {10, 11, 4, 10, 4, 5, 11, 3, 4, 9, 4, 1, 3, 1, 4, -1},
    {2, 5, 1, 2, 8, 5, 2, 11, 8, 4, 5, 8, -1, -1, -1, -1},
    {0, 4, 11, 0, 11, 3, 4, 5, 11, 2, 11, 1, 5, 1, 11, -1},
    {0, 2, 5, 0, 5, 9, 2, 11, 5, 4, 5, 8, 11, 8, 5, -1},
    {9, 4, 5, 2, 11, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {2, 5, 10, 3, 5, 2, 3, 4, 5, 3, 8, 4, -1, -1, -1, -1},
    {5, 10, 2, 5, 2, 4, 4, 2, 0, -1, -1, -1, -1, -1, -1, -1},
    {3, 10, 2, 3, 5, 10, 3, 8, 5, 4, 5, 8, 0, 1, 9, -1},
    {5, 10, 2, 5, 2, 4, 1, 9, 2, 9, 4, 2, -1, -1, -1, -1},
    {8, 4, 5, 8, 5, 3, 3, 5, 1, -1, -1, -1, -1, -1, -1, -1},
    {0, 4, 5, 1, 0, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {8, 4, 5, 8, 5, 3, 9, 0, 5, 0, 3, 5, -1, -1, -1, -1},
    {9, 4, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 11, 7, 4, 9, 11, 9, 10, 11, -1, -1, -1, -1, -1, -1, -1},
    {0, 8, 3, 4, 9, 7, 9, 11, 7, 9, 10, 11, -1, -1, -1, -1},
    {1, 10, 11, 1, 11, 4, 1, 4, 0, 7, 4, 11, -1, -1, -1, -1},
    {3, 1, 4, 3, 4, 8, 1, 10, 4, 7, 4, 11, 10, 11, 4, -1},
    {4, 11, 7, 9, 11, 4, 9, 2, 11, 9, 1, 2, -1, -1, -1, -1},
    {9, 7, 4, 9, 11, 7, 9, 1, 11, 2, 11, 1, 0, 8, 3, -1},
    {11, 7, 4, 11, 4, 2, 2, 4, 0, -1, -1, -1, -1, -1, -1, -1},
    {11, 7, 4, 11, 4, 2, 8, 3, 4, 3, 2, 4, -1, -1, -1, -1},
    {2, 9, 10, 2, 7, 9, 2, 3, 7, 7, 4, 9, -1, -1, -1, -1},
    {9, 10, 7, 9, 7, 4, 10, 2, 7, 8, 7, 0, 2, 0, 7, -1},
    {3, 7, 10, 3, 10, 2, 7, 4, 10, 1, 10, 0, 4, 0, 10, -1},
    {1, 10, 2, 8, 7, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 9, 1, 4, 1, 7, 7, 1, 3, -1, -1, -1, -1, -1, -1, -1},
    {4, 9, 1, 4, 1, 7, 0, 8, 1, 8, 7, 1, -1, -1, -1, -1},
    {4, 0, 3, 7, 4, 3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 8, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {9, 10, 8, 10, 11, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 0, 9, 3, 9, 11, 11, 9, 10, -1, -1, -1, -1, -1, -1, -1},
    {0, 1, 10, 0, 10, 8, 8, 10, 11, -1, -1, -1, -1, -1, -1, -1},
    {3, 1, 10, 11, 3, 10, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 2, 11, 1, 11, 9, 9, 11, 8, -1, -1, -1, -1, -1, -1, -1},
    {3, 0, 9, 3, 9, 11, 1, 2, 9, 2, 11, 9, -1, -1, -1, -1},
    {0, 2, 11, 8, 0, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {3, 2, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {2, 3, 8, 2, 8, 10, 10, 8, 9, -1, -1, -1, -1, -1, -1, -1},
    {9, 10, 2, 0, 9, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {2, 3, 8, 2, 8, 10, 0, 1, 8, 1, 10, 8, -1, -1, -1, -1},
    {1, 10, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {1, 3, 8, 9, 1, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 9, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {0, 3, 8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}
};

static const int EDGE_OFFSETS[12][3] =
{
    {1, 0, 0}, {2, -1, 0}, {1, -2, 0}, {0, -1, 0},
    {1, 0, 2}, {2, -1, 2}, {1, -2, 2}, {0, -1, 2},
    {0, 0, 1}, {2, 0, 1}, {2, -2, 1}, {0, -2, 1}
};

static const int CORNERS[8][3] =
{
    {0, 1, 0}, {1, 1, 0}, {1, 0, 0}, {0, 0, 0},
    {0, 1, 1}, {1, 1, 1}, {1, 0, 1}, {0, 0, 1}
};

using Point = std::array<int, 3>;
using Triangle = std::array<Point, 3>;

struct Volume
{
    QString name;
    int width;
    int height;
    int slices;
    QVector<QByteArray> pixels;

    Volume(const QString &description, int widthValue, int heightValue, int sliceValue)
        : name(description), width(widthValue), height(heightValue), slices(sliceValue),
          pixels(sliceValue, QByteArray(widthValue * heightValue, '\0'))
    {
    }

    unsigned char at(int x, int y, int z) const
    {
        return static_cast<unsigned char>(pixels[z][y * width + x]);
    }

    void set(int x, int y, int z, unsigned char value)
    {
        pixels[z][y * width + x] = static_cast<char>(value);
    }
};

struct Mesh
{
    QVector<Triangle> triangles;
    QMap<Point, int> positions;
    qint64 voxels = 0;
};

struct Result
{
    QVector<SurfaceSlab> slabs;
    qint64 triangles = 0;
    qint64 voxels = 0;
};

/**
 *
 * Restore the process-wide pool even if a QVERIFY returns early.
 *
 **/
class PoolLimit
{
public:
    explicit PoolLimit(int threads) : m_previous(QThreadPool::globalInstance()->maxThreadCount())
    {
        QThreadPool::globalInstance()->setMaxThreadCount(threads);
    }

    ~PoolLimit()
    {
        QThreadPool::globalInstance()->waitForDone();
        QThreadPool::globalInstance()->setMaxThreadCount(m_previous);
    }

private:
    int m_previous;
};

Triangle canonicalTriangle(const Triangle &triangle)
{
    // Only cyclic rotations preserve facing. Sorting the corners would hide reversals.
    const Triangle second = {triangle[1], triangle[2], triangle[0]};
    const Triangle third = {triangle[2], triangle[0], triangle[1]};
    return std::min(triangle, std::min(second, third));
}

int cubeCase(const Volume &volume, int x, int y, int z)
{
    int result = 0;
    for (int corner = 0; corner < 8; ++corner)
    {
        if (volume.at(x + CORNERS[corner][0], y - 1 + CORNERS[corner][1], z + CORNERS[corner][2]) != 0)
        {
            result |= 1 << corner;
        }
    }
    return result;
}

Mesh referenceMesh(const Volume &volume, std::array<bool, 256> *seen = nullptr)
{
    Mesh mesh;
    for (int z = 0; z < volume.slices - 1; ++z)
    {
        for (unsigned char value : volume.pixels[z])
        {
            mesh.voxels += value != 0;
        }
        for (int y = 1; y < volume.height; ++y)
        {
            for (int x = 0; x < volume.width - 1; ++x)
            {
                const int index = cubeCase(volume, x, y, z);
                if (seen)
                {
                    (*seen)[index] = true;
                }
                for (int entry = 0; entry < 16 && OLD_TRIANGLES[index][entry] != -1; entry += 3)
                {
                    Triangle triangle;
                    for (int corner = 0; corner < 3; ++corner)
                    {
                        const int *offset = EDGE_OFFSETS[OLD_TRIANGLES[index][entry + corner]];
                        triangle[corner] = {2 * x + offset[0], 2 * y + offset[1], 2 * z + offset[2]};
                        mesh.positions[triangle[corner]] = 1;
                    }
                    mesh.triangles.append(canonicalTriangle(triangle));
                }
            }
        }
    }
    std::sort(mesh.triangles.begin(), mesh.triangles.end());
    return mesh;
}

SliceSurfacer::SliceLoader loaderFor(const Volume &volume)
{
    return [&volume](int slice, unsigned char *pixels)
    {
        std::memcpy(pixels, volume.pixels[slice].constData(), static_cast<size_t>(volume.width * volume.height));
        return true;
    };
}

Result runSurface(const Volume &volume, int batch = 1)
{
    SliceSurfacer surfacer(volume.width, volume.height, volume.slices);
    surfacer.setSlicesPerBatch(batch);
    surfacer.surface(loaderFor(volume));
    Result result;
    result.triangles = surfacer.triangleCount();
    result.voxels = surfacer.voxelCount();
    result.slabs = surfacer.takeSlabs();
    return result;
}

Point positionAt(const SurfaceSlab &slab, int vertex)
{
    return {slab.vertices[3 * vertex], slab.vertices[3 * vertex + 1], slab.vertices[3 * vertex + 2]};
}

/**
 *
 * Validate all ranges before decoding, so malformed results fail without unsafe indexing.
 * Count use by owned vertex, including incoming references from the preceding slab.
 *
 **/
QString inspectStructure(const Volume &volume, const Result &result, Mesh *decoded = nullptr)
{
    if (result.slabs.size() != volume.slices)
    {
        return QStringLiteral("slab count %1, expected %2").arg(result.slabs.size()).arg(volume.slices);
    }
    Mesh mesh;
    QVector<QVector<int>> used;
    qint64 triangleCount = 0;
    for (int slabIndex = 0; slabIndex < volume.slices; ++slabIndex)
    {
        const SurfaceSlab &slab = result.slabs[slabIndex];
        if (slab.vertices.size() % 3 != 0 || slab.triangles.size() % 3 != 0
            || slab.vertexCount() != slab.vertices.size() / 3 || slab.triangleCount() != slab.triangles.size() / 3)
        {
            return QStringLiteral("slab %1: malformed arrays or count accessors").arg(slabIndex);
        }
        if (slab.inPlaneVertexCount < 0 || slab.inPlaneVertexCount > slab.vertexCount())
        {
            return QStringLiteral("slab %1: invalid in-plane count").arg(slabIndex);
        }
        used.append(QVector<int>(slab.vertexCount(), 0));
        for (int vertex = 0; vertex < slab.vertexCount(); ++vertex)
        {
            const Point point = positionAt(slab, vertex);
            const int expectedZ = 2 * slabIndex + (vertex >= slab.inPlaneVertexCount ? 1 : 0);
            if (point[2] != expectedZ || point[0] < 0 || point[0] > 2 * (volume.width - 1)
                || point[1] < 0 || point[1] > 2 * (volume.height - 1) || point[2] > 2 * (volume.slices - 1))
            {
                return QStringLiteral("slab %1 vertex %2: ownership/order/bounds").arg(slabIndex).arg(vertex);
            }
            if (++mesh.positions[point] != 1)
            {
                return QStringLiteral("slab %1 vertex %2: duplicate position").arg(slabIndex).arg(vertex);
            }
        }
        triangleCount += slab.triangleCount();
    }
    if (!result.slabs.last().triangles.isEmpty())
    {
        return QStringLiteral("last slab contains triangles");
    }
    for (int slabIndex = 0; slabIndex < volume.slices; ++slabIndex)
    {
        const SurfaceSlab &slab = result.slabs[slabIndex];
        for (int entry = 0; entry < slab.triangles.size(); entry += 3)
        {
            Triangle triangle;
            for (int corner = 0; corner < 3; ++corner)
            {
                const int reference = slab.triangles[entry + corner];
                const int owner = slabIndex + (reference < 0 ? 1 : 0);
                const int vertex = reference < 0 ? ~reference : reference;
                if (owner >= result.slabs.size() || vertex < 0 || vertex >= result.slabs[owner].vertexCount())
                {
                    return QStringLiteral("slab %1 triangle entry %2: reference %3 out of range").arg(slabIndex).arg(entry + corner).arg(reference);
                }
                if (reference < 0 && vertex >= result.slabs[owner].inPlaneVertexCount)
                {
                    return QStringLiteral("slab %1: next-slab reference is not in-plane").arg(slabIndex);
                }
                ++used[owner][vertex];
                triangle[corner] = positionAt(result.slabs[owner], vertex);
            }
            mesh.triangles.append(canonicalTriangle(triangle));
        }
    }
    for (int slabIndex = 0; slabIndex < used.size(); ++slabIndex)
    {
        for (int vertex = 0; vertex < used[slabIndex].size(); ++vertex)
        {
            if (used[slabIndex][vertex] == 0)
            {
                return QStringLiteral("slab %1 vertex %2: unused").arg(slabIndex).arg(vertex);
            }
        }
    }
    if (triangleCount != result.triangles)
    {
        return QStringLiteral("aggregate triangle count differs from accessor");
    }
    std::sort(mesh.triangles.begin(), mesh.triangles.end());
    if (decoded)
    {
        *decoded = mesh;
    }
    return QString();
}

QString compareReference(const Volume &volume, const Result &result, std::array<bool, 256> *seen = nullptr)
{
    Mesh actual;
    const QString error = inspectStructure(volume, result, &actual);
    if (!error.isEmpty())
    {
        return error;
    }
    const Mesh expected = referenceMesh(volume, seen);
    if (result.voxels != expected.voxels)
    {
        return QStringLiteral("voxel count %1, expected %2").arg(result.voxels).arg(expected.voxels);
    }
    if (result.triangles != expected.triangles.size())
    {
        return QStringLiteral("triangle count %1, expected %2").arg(result.triangles).arg(expected.triangles.size());
    }
    if (actual.positions != expected.positions)
    {
        return QStringLiteral("vertex position set/count differs: actual %1, expected %2").arg(actual.positions.size()).arg(expected.positions.size());
    }
    if (actual.triangles != expected.triangles)
    {
        return QStringLiteral("oriented triangle multiset differs (rotation allowed, reflection forbidden)");
    }
    return QString();
}

bool sameSlab(const SurfaceSlab &left, const SurfaceSlab &right)
{
    return left.vertices == right.vertices && left.triangles == right.triangles && left.inPlaneVertexCount == right.inPlaneVertexCount;
}

QString compareSlabs(const QVector<SurfaceSlab> &left, const QVector<SurfaceSlab> &right)
{
    if (left.size() != right.size())
    {
        return QStringLiteral("different slab counts");
    }
    for (int slab = 0; slab < left.size(); ++slab)
    {
        if (!sameSlab(left[slab], right[slab]))
        {
            return QStringLiteral("slab %1 differs number for number").arg(slab);
        }
    }
    return QString();
}

Volume noise(int width, int height, int slices, int density, quint32 seed)
{
    Volume volume(QStringLiteral("noise %1x%2x%3 density=%4 seed=%5").arg(width).arg(height).arg(slices).arg(density).arg(seed), width, height, slices);
    QRandomGenerator random(seed);
    for (int z = 0; z < slices; ++z)
    {
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                if (random.bounded(100) < density)
                {
                    volume.set(x, y, z, static_cast<unsigned char>(1 + random.bounded(255)));
                }
            }
        }
    }
    return volume;
}

Volume blob(int size)
{
    Volume volume(QStringLiteral("closed sphere size=%1").arg(size), size, size, size);
    const int centre = size / 2;
    const int radius = centre - 2;
    for (int z = 1; z < size - 1; ++z)
    {
        for (int y = 1; y < size - 1; ++y)
        {
            for (int x = 1; x < size - 1; ++x)
            {
                const int distance = (x - centre) * (x - centre) + (y - centre) * (y - centre) + (z - centre) * (z - centre);
                if (distance <= radius * radius)
                {
                    volume.set(x, y, z, 17);
                }
            }
        }
    }
    return volume;
}

QVector<Volume> testVolumes()
{
    QVector<Volume> volumes;
    for (int width : {2, 3, 63, 64, 65, 127, 128, 129, 130})
    {
        for (int density : {5, 45, 95})
        {
            const quint32 seed = 0x531000U + static_cast<quint32>(width * 100 + density);
            volumes.append(noise(width, 7, 6, density, seed));
            volumes.append(noise(5, width, 2, density, seed + 1));
            volumes.append(noise(width, 2, 5, density, seed + 2));
        }
    }
    volumes.append(blob(13));
    volumes.append(blob(20));
    volumes.append(Volume(QStringLiteral("all empty 65x9x8"), 65, 9, 8));
    Volume full(QStringLiteral("all full byte=1 64x9x5"), 64, 9, 5);
    for (QByteArray &slice : full.pixels)
    {
        slice.fill('\1');
    }
    volumes.append(full);
    Volume gaps = noise(65, 8, 11, 65, 0x6a902U);
    gaps.name += QStringLiteral(" gaps=0,3,4,5,10");
    for (int slice : {0, 3, 4, 5, 10})
    {
        gaps.pixels[slice].fill('\0');
    }
    volumes.append(gaps);
    for (int corner = 0; corner < 8; ++corner)
    {
        Volume single(QStringLiteral("single boundary corner=%1").arg(corner), 7, 5, 4);
        single.set((corner & 1) ? 6 : 0, (corner & 2) ? 4 : 0, (corner & 4) ? 3 : 0, static_cast<unsigned char>(1 + corner * 31));
        volumes.append(single);
    }
    return volumes;
}

/**
 *
 * Six times signed volume in integer half-pixel coordinates: no tolerance needed.
 * Count directed edge multiplicities rather than assuming each edge occurs only once.
 *
 **/
qint64 signedVolumeSix(const Mesh &mesh)
{
    qint64 total = 0;
    for (const Triangle &triangle : mesh.triangles)
    {
        const Point &first = triangle[0];
        const Point &second = triangle[1];
        const Point &third = triangle[2];
        total += qint64(first[0]) * (qint64(second[1]) * third[2] - qint64(second[2]) * third[1])
                 + qint64(first[1]) * (qint64(second[2]) * third[0] - qint64(second[0]) * third[2])
                 + qint64(first[2]) * (qint64(second[0]) * third[1] - qint64(second[1]) * third[0]);
    }
    return total;
}

QString closedEdges(const Mesh &mesh)
{
    QMap<std::array<Point, 2>, int> edges;
    for (const Triangle &triangle : mesh.triangles)
    {
        for (int corner = 0; corner < 3; ++corner)
        {
            ++edges[{triangle[corner], triangle[(corner + 1) % 3]}];
        }
    }
    for (auto edge = edges.cbegin(); edge != edges.cend(); ++edge)
    {
        const std::array<Point, 2> reverse = {edge.key()[1], edge.key()[0]};
        if (edge.key()[0] == edge.key()[1] || edges.value(reverse) != edge.value())
        {
            const Point &start = edge.key()[0];
            return QStringLiteral("edge at (%1,%2,%3): forward multiplicity %4, reverse %5")
                .arg(start[0]).arg(start[1]).arg(start[2]).arg(edge.value()).arg(edges.value(reverse));
        }
    }
    return QString();
}

}

class SurfacingTest : public QObject
{
    Q_OBJECT

private slots:
    void triangleTableMatchesCommittedLiteral();
    void allCubeCasesMatchReference();
    void variedVolumesMatchReference();
    void slabsHaveValidOwnershipAndReferences();
    void batchesThreadsAndRepeatsAreDeterministic();
    void sliceEditsAreLocalAndSpliceable();
    void closedVolumesHaveOppositeEdgesAndConsistentSign();
    void loaderAndProgressHonourContract();
    void degenerateSizesDoNotLoad();
    void surfaceReplacesResultAndTakeEmptiesIt();
};

void SurfacingTest::triangleTableMatchesCommittedLiteral()
{
    for (int index = 0; index < 256; ++index)
    {
        for (int entry = 0; entry < 16; ++entry)
        {
            const QString context = QStringLiteral("triangle table case=%1 entry=%2").arg(index).arg(entry);
            QVERIFY2(MARCHING_CUBES_TRIANGLES[index][entry] == OLD_TRIANGLES[index][entry], qPrintable(context));
        }
    }
}

void SurfacingTest::allCubeCasesMatchReference()
{
    PoolLimit pool(2);
    std::array<bool, 256> seen = {};
    for (int index = 0; index < 256; ++index)
    {
        Volume volume(QStringLiteral("explicit cube case=%1").arg(index), 2, 2, 2);
        for (int corner = 0; corner < 8; ++corner)
        {
            if (index & (1 << corner))
            {
                volume.set(CORNERS[corner][0], CORNERS[corner][1], CORNERS[corner][2], static_cast<unsigned char>(1 + corner * 33));
            }
        }
        QCOMPARE(cubeCase(volume, 0, 1, 0), index);
        const QString error = compareReference(volume, runSurface(volume), &seen);
        QVERIFY2(error.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + error));
    }
    QCOMPARE(std::count(seen.cbegin(), seen.cend(), true), 256);
}

void SurfacingTest::variedVolumesMatchReference()
{
    PoolLimit pool(4);
    for (const Volume &volume : testVolumes())
    {
        const QString error = compareReference(volume, runSurface(volume, 2));
        QVERIFY2(error.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + error));
    }
}

void SurfacingTest::slabsHaveValidOwnershipAndReferences()
{
    PoolLimit pool(4);
    for (const Volume &volume : testVolumes())
    {
        const QString error = inspectStructure(volume, runSurface(volume, 7));
        QVERIFY2(error.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + error));
    }
}

void SurfacingTest::batchesThreadsAndRepeatsAreDeterministic()
{
    const QVector<Volume> volumes = {noise(65, 9, 11, 47, 0xd371U), blob(13), noise(3, 2, 2, 50, 0xd372U)};
    PoolLimit restore(1);
    for (const Volume &volume : volumes)
    {
        const Result baseline = runSurface(volume);
        const QString referenceError = compareReference(volume, baseline);
        QVERIFY2(referenceError.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + referenceError));
        for (int threads : {1, 2, 8})
        {
            QThreadPool::globalInstance()->setMaxThreadCount(threads);
            for (int batch : {1, 2, 7, volume.slices, volume.slices + 13, 0, -7})
            {
                for (int repeat = 0; repeat < 2; ++repeat)
                {
                    const Result actual = runSurface(volume, batch);
                    const QString context = volume.name + QStringLiteral(" threads=%1 batch=%2 repeat=%3: ").arg(threads).arg(batch).arg(repeat);
                    const QString error = compareSlabs(baseline.slabs, actual.slabs);
                    QVERIFY2(error.isEmpty(), qPrintable(context + error));
                    QVERIFY2(actual.triangles == baseline.triangles && actual.voxels == baseline.voxels, qPrintable(context + QStringLiteral("counts differ")));
                }
            }
        }
        // Exercise the default batch choice independently of its unspecified value.
        SliceSurfacer defaultBatch(volume.width, volume.height, volume.slices);
        defaultBatch.surface(loaderFor(volume));
        const QString error = compareSlabs(baseline.slabs, defaultBatch.takeSlabs());
        QVERIFY2(error.isEmpty(), qPrintable(volume.name + QStringLiteral(" default batch: ") + error));
    }
}

void SurfacingTest::sliceEditsAreLocalAndSpliceable()
{
    PoolLimit pool(4);
    const Volume original = noise(65, 8, 9, 41, 0x10ca1U);
    const Result baseline = runSurface(original, 2);
    QVERIFY2(inspectStructure(original, baseline).isEmpty(), qPrintable(original.name));
    for (int slice = 0; slice < original.slices; ++slice)
    {
        for (int round = 0; round < 3; ++round)
        {
            Volume edited = original;
            const quint32 seed = 0x10ca2U + static_cast<quint32>(slice * 31 + round);
            QRandomGenerator random(seed);
            // Independent edits from the baseline include borders and appearance/disappearance of vertices.
            for (int pixel = 0; pixel < edited.width * edited.height; ++pixel)
            {
                if (random.bounded(100) < 35)
                {
                    edited.pixels[slice][pixel] = edited.pixels[slice][pixel] ? '\0' : '\7';
                }
            }
            const QString context = original.name + QStringLiteral(" edit slice=%1 round=%2 seed=%3: ").arg(slice).arg(round).arg(seed);
            const Result changed = runSurface(edited, 7);
            const QString error = compareReference(edited, changed);
            QVERIFY2(error.isEmpty(), qPrintable(context + error));
            QCOMPARE(changed.slabs.size(), baseline.slabs.size());
            QVector<SurfaceSlab> spliced = baseline.slabs;
            for (int slab = 0; slab < original.slices; ++slab)
            {
                if (slab == slice || slab == slice - 1)
                {
                    spliced[slab] = changed.slabs[slab];
                }
                else
                {
                    QVERIFY2(sameSlab(baseline.slabs[slab], changed.slabs[slab]), qPrintable(context + QStringLiteral("nonlocal slab=%1 changed").arg(slab)));
                }
            }
            if (slice > 0)
            {
                const SurfaceSlab &before = baseline.slabs[slice - 1];
                const SurfaceSlab &after = changed.slabs[slice - 1];
                QVERIFY2(before.inPlaneVertexCount == after.inPlaneVertexCount
                         && before.vertices.mid(0, 3 * before.inPlaneVertexCount) == after.vertices.mid(0, 3 * after.inPlaneVertexCount),
                         qPrintable(context + QStringLiteral("preceding slab in-plane part changed")));
            }
            const QString spliceError = compareSlabs(spliced, changed.slabs);
            QVERIFY2(spliceError.isEmpty(), qPrintable(context + QStringLiteral("splice: ") + spliceError));
        }
    }
}

void SurfacingTest::closedVolumesHaveOppositeEdgesAndConsistentSign()
{
    PoolLimit pool(4);
    Volume single(QStringLiteral("closed single voxel"), 5, 5, 5);
    single.set(2, 2, 2, 1);
    const qint64 oldVolume = signedVolumeSix(referenceMesh(single));
    QVERIFY(oldVolume != 0);
    qInfo("Committed table single-voxel signed-volume sign: %s", oldVolume > 0 ? "positive" : "negative");
    QVector<Volume> volumes = {single, blob(23)};
    Volume random = noise(9, 10, 8, 43, 0xc105edU);
    for (int z = 0; z < random.slices; ++z)
    {
        for (int y = 0; y < random.height; ++y)
        {
            for (int x = 0; x < random.width; ++x)
            {
                if (x == 0 || y == 0 || z == 0 || x == random.width - 1 || y == random.height - 1 || z == random.slices - 1)
                {
                    random.set(x, y, z, 0);
                }
            }
        }
    }
    volumes.append(random);
    for (const Volume &volume : volumes)
    {
        Mesh actual;
        const Result result = runSurface(volume, 2);
        const QString structureError = inspectStructure(volume, result, &actual);
        QVERIFY2(structureError.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + structureError));
        const QString edgeError = closedEdges(actual);
        QVERIFY2(edgeError.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + edgeError));
        const qint64 actualVolume = signedVolumeSix(actual);
        QVERIFY2(actualVolume != 0 && (actualVolume > 0) == (oldVolume > 0), qPrintable(volume.name + QStringLiteral(": signed volume disagrees with old table")));
        const QString referenceError = compareReference(volume, result);
        QVERIFY2(referenceError.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + referenceError));
    }
}

void SurfacingTest::loaderAndProgressHonourContract()
{
    PoolLimit pool(8);
    Volume volume = noise(65, 9, 19, 53, 0x10ade2U);
    for (int slice : {0, 3, 4, 10, 18})
    {
        volume.pixels[slice].fill('\0');
    }
    const Result baseline = runSurface(volume, 2);
    const QString baselineError = compareReference(volume, baseline);
    QVERIFY2(baselineError.isEmpty(), qPrintable(volume.name + QStringLiteral(": ") + baselineError));
    for (bool reportEmpty : {false, true})
    {
        const QString context = volume.name + QStringLiteral(" reportEmpty=%1: ").arg(reportEmpty);
        std::unique_ptr<std::atomic<int>[]> calls(new std::atomic<int>[volume.slices]);
        for (int slice = 0; slice < volume.slices; ++slice)
        {
            calls[slice].store(0);
        }
        std::atomic<bool> invalidSlice{false};
        std::atomic<bool> dirtyBuffer{false};
        std::atomic<bool> wrongThread{false};
        QMutex progressMutex;
        QVector<QPair<int, qint64>> progress;
        QThread *callingThread = QThread::currentThread();
        SliceSurfacer surfacer(volume.width, volume.height, volume.slices);
        surfacer.setSlicesPerBatch(2);
        surfacer.surface([&](int slice, unsigned char *pixels)
        {
            // No Qt Test macros on worker threads; all shared audit state is atomic.
            if (slice < 0 || slice >= volume.slices)
            {
                invalidSlice.store(true);
                return false;
            }
            calls[slice].fetch_add(1);
            for (int pixel = 0; pixel < volume.width * volume.height; ++pixel)
            {
                if (pixels[pixel] != 0)
                {
                    dirtyBuffer.store(true);
                }
            }
            const QByteArray &source = volume.pixels.at(slice);
            const bool empty = std::all_of(source.cbegin(), source.cend(), [](char value)
            {
                return value == 0;
            });
            if (empty && reportEmpty)
            {
                // A false return makes every byte irrelevant, including deliberately dirty bytes.
                std::memset(pixels, 0xa5, static_cast<size_t>(source.size()));
                return false;
            }
            // Sparse writes also depend on the promised initial zero fill.
            for (int pixel = 0; pixel < source.size(); ++pixel)
            {
                if (source[pixel] != 0)
                {
                    pixels[pixel] = static_cast<unsigned char>(source[pixel]);
                }
            }
            return true;
        }, [&](int slicesDone, qint64 triangles)
        {
            if (QThread::currentThread() != callingThread)
            {
                wrongThread.store(true);
            }
            QMutexLocker<QMutex> lock(&progressMutex);
            progress.append(qMakePair(slicesDone, triangles));
        });
        QVERIFY2(!invalidSlice.load(), qPrintable(context + QStringLiteral("out-of-range loader call")));
        QVERIFY2(!dirtyBuffer.load(), qPrintable(context + QStringLiteral("loader buffer was not zeroed")));
        QVERIFY2(!wrongThread.load(), qPrintable(context + QStringLiteral("progress on wrong thread")));
        for (int slice = 0; slice < volume.slices; ++slice)
        {
            QVERIFY2(calls[slice].load() == 1, qPrintable(context + QStringLiteral("slice %1 called %2 times").arg(slice).arg(calls[slice].load())));
        }
        QVERIFY2(!progress.isEmpty(), qPrintable(context + QStringLiteral("missing progress")));
        int previousSlices = -1;
        qint64 previousTriangles = -1;
        for (const auto &sample : progress)
        {
            // 'Rising' is interpreted as nondecreasing; notification frequency is unspecified.
            QVERIFY2(sample.first >= 0 && sample.first >= previousSlices && sample.first <= volume.slices,
                     qPrintable(context + QStringLiteral("slice progress regressed/out of range")));
            QVERIFY2(sample.second >= 0 && sample.second >= previousTriangles && sample.second <= baseline.triangles,
                     qPrintable(context + QStringLiteral("triangle progress regressed/out of range")));
            previousSlices = sample.first;
            previousTriangles = sample.second;
        }
        QCOMPARE(progress.last().first, volume.slices);
        QCOMPARE(progress.last().second, baseline.triangles);
        QCOMPARE(surfacer.triangleCount(), baseline.triangles);
        QCOMPARE(surfacer.voxelCount(), baseline.voxels);
        const QString error = compareSlabs(baseline.slabs, surfacer.takeSlabs());
        QVERIFY2(error.isEmpty(), qPrintable(context + error));
    }
}

void SurfacingTest::degenerateSizesDoNotLoad()
{
    for (int axis = 0; axis < 3; ++axis)
    {
        for (int invalid : {-7, -1, 0, 1})
        {
            std::array<int, 3> dimensions = {4, 5, 6};
            dimensions[axis] = invalid;
            const QString context = QStringLiteral("degenerate %1x%2x%3").arg(dimensions[0]).arg(dimensions[1]).arg(dimensions[2]);
            SliceSurfacer surfacer(dimensions[0], dimensions[1], dimensions[2]);
            std::atomic<int> calls{0};
            for (int repeat = 0; repeat < 2; ++repeat)
            {
                surfacer.surface([&](int, unsigned char *)
                {
                    calls.fetch_add(1);
                    return false;
                });
                QVERIFY2(calls.load() == 0, qPrintable(context + QStringLiteral(": loader called")));
                QVERIFY2(surfacer.triangleCount() == 0 && surfacer.voxelCount() == 0, qPrintable(context + QStringLiteral(": nonzero counts")));
                QVERIFY2(surfacer.takeSlabs().isEmpty(), qPrintable(context + QStringLiteral(": slabs returned")));
                QVERIFY2(surfacer.takeSlabs().isEmpty(), qPrintable(context + QStringLiteral(": second take not empty")));
            }
        }
    }
}

void SurfacingTest::surfaceReplacesResultAndTakeEmptiesIt()
{
    PoolLimit pool(4);
    const Volume first = noise(17, 9, 7, 35, 0x2ca11U);
    const Volume second = noise(17, 9, 7, 79, 0x2ca12U);
    const Volume empty(QStringLiteral("replacement empty"), 17, 9, 7);
    SliceSurfacer surfacer(first.width, first.height, first.slices);
    QVERIFY(surfacer.takeSlabs().isEmpty());
    surfacer.surface(loaderFor(first));
    // Replace an untaken result, rather than testing only reuse after a take.
    surfacer.surface(loaderFor(second));
    Result replaced;
    replaced.triangles = surfacer.triangleCount();
    replaced.voxels = surfacer.voxelCount();
    replaced.slabs = surfacer.takeSlabs();
    const QString replaceError = compareReference(second, replaced);
    QVERIFY2(replaceError.isEmpty(), qPrintable(second.name + QStringLiteral(": ") + replaceError));
    // Post-take counter values are unspecified; emptiness is checked by taking again.
    QVERIFY(surfacer.takeSlabs().isEmpty());
    QVERIFY(surfacer.takeSlabs().isEmpty());
    surfacer.surface(loaderFor(first));
    Result reused;
    reused.triangles = surfacer.triangleCount();
    reused.voxels = surfacer.voxelCount();
    reused.slabs = surfacer.takeSlabs();
    const QString reuseError = compareReference(first, reused);
    QVERIFY2(reuseError.isEmpty(), qPrintable(first.name + QStringLiteral(": ") + reuseError));
    // Preserve the handed-over arrays while the original object is reused.
    const QString retainedError = compareReference(second, replaced);
    QVERIFY2(retainedError.isEmpty(), qPrintable(QStringLiteral("taken result changed on reuse: ") + retainedError));
    surfacer.surface(loaderFor(first));
    surfacer.surface(loaderFor(empty));
    QCOMPARE(surfacer.triangleCount(), qint64(0));
    QCOMPARE(surfacer.voxelCount(), qint64(0));
    Result cleared;
    cleared.slabs = surfacer.takeSlabs();
    const QString clearError = compareReference(empty, cleared);
    QVERIFY2(clearError.isEmpty(), qPrintable(clearError));
    QVERIFY(surfacer.takeSlabs().isEmpty());
}

QTEST_GUILESS_MAIN(SurfacingTest)
#include "tst_surfacing.moc"
