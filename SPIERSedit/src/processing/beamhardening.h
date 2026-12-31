/**
 * @file
 * Header: Beamhardening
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
#ifndef BEAMHARDENING_H
#define BEAMHARDENING_H

#include "project/project.h"

#include <QImage>
#include <QList>
#include <QString>

#include <functional>

class BeamHardening
{
public:
    BeamHardening();
    /// Samples the locked pixels of @p selectedSlices (ascending) around (cX, cY); @p showText shows what it is doing and the result
    void measure(Project &project, const QList<int> &selectedSlices, int cX, int cY, const std::function<void(const QString &)> &showText, int radius);
    int getCorrectionAtWorkingImageCoordinates(int x, int y, const ProjectGeometry &geometry);
    bool hasSample();
    void setParams(int x, int y, int radius, int adjust);
private:
    int *sampleBuffer, *sampleCountBuffer;
    int sampleBufferSize;
    long sample(Project &project, int file, int centerX, int centerY);
    bool isLocked(int x, int y, const ProjectGeometry &geometry, const QByteArray &lockBuffer);
    int cx = 0;             /// Centre x
    int cy = 0;             /// Centre y
    int rad = 0;            /// Radius
    int adj = 0;            /// Adjustment
};

#endif // BEAMHARDENING_H
