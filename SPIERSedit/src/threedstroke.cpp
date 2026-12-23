/**
 * @file
 * Source: 3D Brush Stroke
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "threedstroke.h"

#include "display.h"
#include "guistate.h"
#include "mainwindow.h"
#include "paintbrush.h"
#include "projectmanager.h"
#include "globals.h"

#include <cstring>

bool ThreeDStroke::active() const
{
    return m_active;
}

int ThreeDStroke::button() const
{
    return m_button;
}

const QList<QPoint> &ThreeDStroke::path() const
{
    return m_path;
}

void ThreeDStroke::begin(int button)
{
    PixelBuffersLocker pixelsLocker;
    m_active = true;
    m_button = button;
    m_path.clear();
    requireProject()->dirtyPixels().fill(0);
    guiState().brush().resize(requireProject()->brushSettings().size, 2, 0);
    prepareSlice(&m_lceSample, &m_locks);
}

bool ThreeDStroke::addPoint(int x, int y)
{
    const QPoint point(x, y);
    if (!m_path.isEmpty() && m_path.last() == point)
    {
        return false;
    }
    m_path.append(point);
    paintPoint(x, y, m_button, &m_lceSample, &m_locks);
    return true;
}

void ThreeDStroke::end()
{
    m_active = false;
    m_button = 0;
    m_path.clear();
    m_lceSample.clear();
    m_locks.clear();
}

void ThreeDStroke::prepareSlice(QVector<uchar> *lceSample, QByteArray *locks)
{
    PixelBuffersLocker pixelsLocker;
    if (requireProject()->currentMode() != 5)
    {
        return;
    }
    const ProjectGeometry geometry = requireProject()->geometry();
    if (g_mainWindow->tabWidget->currentIndex() == 3) //LCE mode: the grey sample of the slice
    {
        lceSample->resize(geometry.fwidth4 * geometry.fheight);
        std::memcpy(lceSample->data(), requireProject()->greyArrays()[requireProject()->currentSegment()]->bits(), geometry.fwidth4 * geometry.fheight);
    }
    //recalc reads a lock entry for every brushed pixel, in every mode
    *locks = DoMaskLocking();
}

void ThreeDStroke::paintPoint(int x, int y, int button, QVector<uchar> *lceSample, QByteArray *locks)
{
    PaintBrush &brush = guiState().brush();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    switch (requireProject()->currentMode())
    {
    case 0: //brighten
        brush.brighten(x, y, requireProject()->currentSegment(), button == 1 ? brushSettings.brightenUp : 0 - brushSettings.brightenDown);
        break;
    case 1: //masks
        brush.mask(x, y, button == 1 ? requireProject()->selectedMask() : requireProject()->selectedRightMask());
        break;
    case 3: //lock
        brush.lock(x, y, button == 1 ? 255 : 0);
        break;
    case 4: //segment
        brush.segment(x, y, button == 1 ? 255 : 0);
        break;
    case 5: //recalc
    {
        const int tab = g_mainWindow->tabWidget->currentIndex();
        if (tab < 2 || requireProject()->generationSettings().rangeSelectedOnly || tab > 2)
        {
            brush.recalc(x, y, requireProject()->currentSegment(), lceSample, locks);
        }
        else //range generation: all activated segments
        {
            const QList<Segment *> segments = requireProject()->segments();
            for (int i = 0; i < segments.count(); i++)
            {
                if (segments[i]->Activated)
                {
                    brush.recalc(x, y, i, lceSample, locks);
                }
            }
        }
        break;
    }
    default:
        break;
    }
}
