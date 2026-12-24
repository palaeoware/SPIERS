/**
 * @file
 * Header: Points of a curve on one slice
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

#ifndef POINTLIST_H
#define POINTLIST_H

#include <QByteArray>
#include <QList>

/**
 *
 * The points of one curve on one stored slice. It holds only Qt Core types,
 * so the undo history (built without widgets in tests/projectunit) can keep
 * copies of it.
 *
 **/
class PointList
{
public:
    QList<double> X;                        /// X coordinates
    QList<double> Y;                        /// Y coordinates
    QByteArray Fixed;                       /// Per-node automatic-interpolation keyframes
    int Count = 0;                          /// Number of points

    /// Same points, keyframes and count. Copies share their lists, and QList compares shared data at once
    bool operator==(const PointList &other) const
    {
        return Count == other.Count && X == other.X && Y == other.Y && Fixed == other.Fixed;
    }
    bool operator!=(const PointList &other) const
    {
        return !(*this == other);
    }
};

#endif // POINTLIST_H
