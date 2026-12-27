/**
 * @file
 * Source: 3D brush stroke painting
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

#include "gui/views/threedstrokepainter.h"

#include "app/globals.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/paintbrush.h"
#include "processing/display.h"
#include "processing/generationmethod.h"
#include "project/projectmanager.h"
#include "project/segment.h"

#include <cstring>

bool ThreeDStrokePainter::active() const
{
    return m_active;
}

StrokeButton ThreeDStrokePainter::button() const
{
    return m_button;
}

const QList<QPoint> &ThreeDStrokePainter::path() const
{
    return m_path;
}

void ThreeDStrokePainter::begin(StrokeButton button)
{
    PixelBuffersLocker pixelsLocker;
    m_active = true;
    m_button = button;
    m_path.clear();
    requireProject()->dirtyPixels().fill(0);
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true), 0);
    prepareSlice(&m_lceSample, &m_locks);
    const ProjectGeometry geometry = requireProject()->geometry();
    m_currentSliceBefore = ThreeDStroke::capture(requireProject()->currentFile(), QRect(0, 0, geometry.fwidth, geometry.fheight));
}

bool ThreeDStrokePainter::addPoint(int x, int y)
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

void ThreeDStrokePainter::end()
{
    m_active = false;
    m_button = StrokeButton::None;
    m_path.clear();
    m_lceSample.clear();
    m_locks.clear();
    m_currentSliceBefore = ThreeDStrokeSlice();
}

const ThreeDStrokeSlice &ThreeDStrokePainter::currentSliceBefore() const
{
    return m_currentSliceBefore;
}

int ThreeDStrokePainter::otherSlicesReached()
{
    const ProjectSlices slices = requireProject()->slices();
    const int current = requireProject()->currentFile();
    int reached = 0;
    for (int direction : {1, -1})
    {
        for (int file = current + direction; file >= 0 && file < slices.files.count(); file += direction) //as Apply3DStroke()
        {
            if (!guiState().brush().threeDBrushReaches(qAbs(slices.stretches[file] - slices.stretches[current]),
                                                         PaintBrush::shapeFor(requireProject()->brushSettings().square, true))) break;
            reached++;
        }
    }
    return reached;
}

qint64 ThreeDStrokePainter::estimateUndoBytes(const QList<QPoint> &path)
{
    const ThreeDStrokeSlice record = ThreeDStroke::describe(requireProject()->currentFile(), ThreeDStroke::pathArea(path));
    const qint64 bytesPerPixel = (record.masks ? 1 : 0) + (record.locks ? 2 : 0) + record.segments.count();
    return 2 * static_cast<qint64>(otherSlicesReached()) * record.area.width() * record.area.height() * bytesPerPixel;
}

void ThreeDStrokePainter::prepareSlice(QVector<uchar> *lceSample, QByteArray *locks)
{
    PixelBuffersLocker pixelsLocker;
    if (requireProject()->currentMode() != EditMode::Recalc)
    {
        return;
    }
    const ProjectGeometry geometry = requireProject()->geometry();
    if (g_mainWindow->generationPanel->method() == GenerationMethod::LCE) //LCE mode: the grey sample of the slice
    {
        lceSample->resize(geometry.fwidth4 * geometry.fheight);
        std::memcpy(lceSample->data(), requireProject()->greyArrays()[requireProject()->currentSegment()]->bits(), geometry.fwidth4 * geometry.fheight);
    }
    //recalc reads a lock entry for every brushed pixel, in every mode
    *locks = DoMaskLocking();
}

void ThreeDStrokePainter::paintPoint(int x, int y, StrokeButton button, QVector<uchar> *lceSample, QByteArray *locks)
{
    PaintBrush &brush = guiState().brush();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    switch (requireProject()->currentMode())
    {
    case EditMode::Brighten:
        brush.brighten(x, y, requireProject()->currentSegment(), button == StrokeButton::Left ? brushSettings.brightenUp : 0 - brushSettings.brightenDown);
        break;
    case EditMode::Mask:
        brush.mask(x, y, button == StrokeButton::Left ? requireProject()->selectedMask() : requireProject()->selectedRightMask());
        break;
    case EditMode::Lock:
        brush.lock(x, y, button == StrokeButton::Left ? 255 : 0);
        break;
    case EditMode::Segment:
        brush.segment(x, y, button == StrokeButton::Left ? 255 : 0);
        break;
    case EditMode::Recalc:
    {
        if (g_mainWindow->generationPanel->method() != GenerationMethod::Range || requireProject()->generationSettings().rangeSelectedOnly)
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
