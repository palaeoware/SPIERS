/**
 * @file
 * Header: Works out what each output object holds on a slice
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

#include "io/slicecomposer.h"
#include "app/globals.h"
#include "processing/curveoutput.h"

#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>

SliceComposer::SliceComposer(const ProjectGeometry &geometry, const ProjectOutputSettings &output, const QList<bool> &activated)
    : m_geometry(geometry), m_output(output), m_activated(activated), m_slices(output.zDownsample)
{
}

int SliceComposer::width() const
{
    return m_geometry.fwidth / m_output.xyDownsample;
}

int SliceComposer::height() const
{
    return m_geometry.fheight / m_output.xyDownsample;
}

void SliceComposer::setWorkingSlice(int place, const QList<QImage> &segmentImages, const QByteArray &masks, const QList<ComposerCurve> &curves)
{
    const int width = m_geometry.fwidth;
    const int height = m_geometry.fheight;
    WorkingSlice &slice = m_slices[place];
    slice.masks = masks;
    slice.curves = curves;
    slice.winners.resize(static_cast<qsizetype>(width) * height);

    // Rows apart, on all cores: every object then only looks the winner up
    quint16 *winners = slice.winners.data();
    QList<int> rows(height);
    for (int y = 0; y < height; y++) rows[y] = y;
    QtConcurrent::blockingMap(rows, [&](int y)
    {
        quint16 *winner = winners + static_cast<qsizetype>(y) * width;
        QByteArray best(width, static_cast<char>(128));
        uchar *highest = reinterpret_cast<uchar *>(best.data());
        std::fill(winner, winner + width, quint16(0));
        for (int segment = 0; segment < segmentImages.count() && segment < m_activated.count(); segment++)
        {
            const QImage &image = segmentImages.at(segment);
            if (!m_activated.at(segment) || y >= image.height() || image.width() < width || image.depth() != 8) continue;
            const uchar *values = image.constScanLine(y);
            for (int x = 0; x < width; x++)
            {
                if (values[x] >= highest[x])
                {
                    highest[x] = values[x];
                    winner[x] = static_cast<quint16>(segment + 1);
                }
            }
        }
    });
}

/**
 *
 * Marks (255) the voxels of @p part on each working slice in @p voxels:
 * working pixels, top row first, one working slice after another.
 *
 **/
void SliceComposer::addPart(const ComposerPart &part, QByteArray &voxels) const
{
    const int width = m_geometry.fwidth;
    const int height = m_geometry.fheight;
    const qsizetype area = static_cast<qsizetype>(width) * height;

    QList<bool> useMasks(256, false); // a pixel's mask number is one byte
    for (int mask : part.masks) if (mask >= 0 && mask < 256) useMasks[mask] = true;
    QList<bool> useSegments(m_activated.count() + 1, false); // by winner: 0 is no segment
    for (int segment : part.segments) if (segment >= 0 && segment < m_activated.count()) useSegments[segment + 1] = true;
    const bool *maskUsed = useMasks.constData();
    const bool *segmentUsed = useSegments.constData();

    for (int place = 0; place < m_slices.count(); place++)
    {
        const WorkingSlice &slice = m_slices.at(place);
        if (slice.masks.size() < area) continue; // never set
        uchar *out = reinterpret_cast<uchar *>(voxels.data()) + place * area;
        for (int y = 0; y < height; y++)
        {
            const uchar *masks = reinterpret_cast<const uchar *>(slice.masks.constData()) + (height - 1 - y) * static_cast<qsizetype>(width);
            const quint16 *winners = slice.winners.constData() + y * static_cast<qsizetype>(width);
            uchar *row = out + y * static_cast<qsizetype>(width);
            for (int x = 0; x < width; x++) if (maskUsed[masks[x]] && segmentUsed[winners[x]]) row[x] = 255;
        }
        for (const ComposerCurve &curve : slice.curves)
        {
            const bool isShown = curve.segment >= 0 && curve.segment < m_activated.count() && m_activated.at(curve.segment) && useSegments.at(curve.segment + 1);
            drawCurvePointsOutput(curve.points, curve.closed, curve.filled, width, height, out, useMasks, !isShown, slice.masks);
        }
    }
}

/**
 *
 * Joins each block of working pixels into one output voxel, filled if at least
 * pixelSensitivity of its pixels are.
 *
 **/
QByteArray SliceComposer::downsampled(const QByteArray &voxels) const
{
    const int step = m_output.xyDownsample;
    const qsizetype area = static_cast<qsizetype>(m_geometry.fwidth) * m_geometry.fheight;
    const int outWidth = width();
    const int outHeight = height();
    QByteArray result(static_cast<qsizetype>(outWidth) * outHeight, '\0');
    char *out = result.data();
    QList<int> counts(outWidth);
    for (int row = 0; row < outHeight; row++)
    {
        counts.fill(0);
        for (int place = 0; place < m_output.zDownsample; place++)
        {
            for (int y = row * step; y < (row + 1) * step; y++)
            {
                const char *in = voxels.constData() + place * area + static_cast<qsizetype>(y) * m_geometry.fwidth;
                for (int x = 0; x < outWidth * step; x++) if (in[x]) counts[x / step]++;
            }
        }
        // One pixel is enough at a sensitivity of 1 or less
        for (int x = 0; x < outWidth; x++) if (counts.at(x) > 0 && counts.at(x) >= m_output.pixelSensitivity) out[static_cast<qsizetype>(row) * outWidth + x] = static_cast<char>(255);
    }
    return result;
}

ComposedSlice SliceComposer::compose(const QList<ComposerPart> &parts, int compressionLevel) const
{
    const qsizetype workingSize = static_cast<qsizetype>(m_geometry.fwidth) * m_geometry.fheight * m_output.zDownsample;
    QByteArray voxels(workingSize, '\0');
    for (int i = 0; i < parts.count(); i++)
    {
        if (i == 0)
        {
            addPart(parts.at(i), voxels);
            continue;
        }
        // Apart from the others: a curve drawn out of one member must not erase another
        QByteArray member(workingSize, '\0');
        addPart(parts.at(i), member);
        char *all = voxels.data();
        const char *more = member.constData();
        for (qsizetype n = 0; n < workingSize; n++) all[n] |= more[n];
    }
    if (m_output.xyDownsample * m_output.zDownsample > 1) voxels = downsampled(voxels);

    const int outWidth = width();
    const int outHeight = height();
    ComposedSlice composed;
    composed.isMade = true;
    if (outWidth < 1 || outHeight < 1) return composed;

    // A blank border, so that surfaces are closed. The last row but one is blanked where the last should be: exports have always been so
    uchar *out = reinterpret_cast<uchar *>(voxels.data());
    int edge = 0;
    for (int x = 0; x < outWidth; x++) out[edge++] = 0;
    for (int y = 1; y < outHeight - 2; y++)
    {
        out[edge] = 0;
        edge += outWidth;
        out[edge - 1] = 0;
    }
    for (int x = 0; x < outWidth && edge < voxels.size(); x++) out[edge++] = 0;

    // Squares that hold voxels, and their neighbours: the viewer looks no further
    const int gridWidth = outWidth / GRID_SCALE + 1;
    const int gridHeight = outHeight / GRID_SCALE + 1;
    QByteArray grid(static_cast<qsizetype>(gridWidth) * gridHeight, '\0');
    bool isEmpty = true;
    for (int y = 0; y < outHeight; y++)
    {
        const uchar *row = out + static_cast<qsizetype>(y) * outWidth;
        for (int x = 0; x < outWidth; x++)
        {
            if (!row[x]) continue;
            isEmpty = false;
            const int column = x / GRID_SCALE;
            const int line = y / GRID_SCALE;
            for (int j = qMax(0, line - 1); j <= qMin(gridHeight - 1, line + 1); j++)
                for (int i = qMax(0, column - 1); i <= qMin(gridWidth - 1, column + 1); i++) grid[j * static_cast<qsizetype>(gridWidth) + i] = static_cast<char>(255);
            x = (column + 1) * GRID_SCALE - 1; // the rest of this square's row adds nothing
        }
    }
    if (isEmpty) return composed;

    composed.data = qCompress(voxels, compressionLevel);
    composed.grid = grid;
    return composed;
}
