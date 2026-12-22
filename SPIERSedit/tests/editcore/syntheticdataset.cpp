/**
 * @file
 * Source: Deterministic synthetic image stacks for the SPIERSedit test harness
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

#include "syntheticdataset.h"

#include <QDir>
#include <QImage>
#include <QtGlobal>

namespace {

/**
 *
 * Small xorshift generator. Used instead of rand() or QRandomGenerator so the
 * images do not depend on the C runtime or Qt version.
 *
 **/
class XorShift
{
public:
    explicit XorShift(quint32 seed) : m_state(seed == 0 ? 0x9E3779B9u : seed)
    {
    }

    quint32 next()
    {
        m_state ^= m_state << 13;
        m_state ^= m_state >> 17;
        m_state ^= m_state << 5;
        return m_state;
    }

private:
    quint32 m_state; /// Current generator state
};

int clampByte(int value)
{
    return qBound(0, value, 255);
}

}

QStringList writeSyntheticDataset(const QString &directory, const DatasetSpec &spec)
{
    QDir dir(directory);
    if (!dir.exists() && !QDir().mkpath(directory))
    {
        return QStringList();
    }

    QStringList paths;
    const double centreX = spec.width * 0.42;
    const double centreY = spec.height * 0.55;
    const double centreZ = (spec.slices - 1) * 0.5;
    const double radius = qMin(spec.width, spec.height) * 0.28;

    for (int z = 0; z < spec.slices; z++)
    {
        XorShift random(static_cast<quint32>(spec.seed * 7919 + z * 104729 + 1));
        QImage image(spec.width, spec.height, QImage::Format_RGB32);

        // The box drifts one pixel per slice so neighbouring slices differ.
        const int boxLeft = spec.width * 6 / 10 + z % 3;
        const int boxRight = boxLeft + spec.width / 5;
        const int boxTop = spec.height / 6;
        const int boxBottom = boxTop + spec.height / 4;
        const int rodX = spec.width / 6 + z / 2;

        for (int y = 0; y < spec.height; y++)
        {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < spec.width; x++)
            {
                int red = 30 + (x * 60) / spec.width;
                int green = 25 + (y * 50) / spec.height;
                int blue = 40 + ((x + y + z) % 16);

                const double dx = x - centreX;
                const double dy = y - centreY;
                const double dz = (z - centreZ) * 2.0;
                const double distance = dx * dx + dy * dy + dz * dz;
                if (distance < radius * radius)
                {
                    const int boost = static_cast<int>(180.0 * (1.0 - distance / (radius * radius)));
                    red += 60 + boost;
                    green += 30 + boost / 2;
                    blue += 20 + boost / 3;
                }

                if (x >= boxLeft && x < boxRight && y >= boxTop && y < boxBottom)
                {
                    red = 120;
                    green = 150;
                    blue = 110;
                }

                if (x == rodX || x == rodX + 1)
                {
                    red /= 3;
                    green /= 3;
                    blue /= 3;
                }

                const int noise = static_cast<int>(random.next() % 9) - 4;
                line[x] = qRgb(clampByte(red + noise), clampByte(green + noise), clampByte(blue + noise));
            }
        }

        if (spec.greyscale)
        {
            image = image.convertToFormat(QImage::Format_Grayscale8);
        }

        const QString path = dir.absoluteFilePath(QStringLiteral("slice_%1.png").arg(z, 3, 10, QLatin1Char('0')));
        if (!image.save(path, "PNG"))
        {
            return QStringList();
        }
        paths.append(path);
    }
    return paths;
}
