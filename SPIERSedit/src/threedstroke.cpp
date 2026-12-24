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
#include "fileio.h"
#include "guistate.h"
#include "mainwindow.h"
#include "paintbrush.h"
#include "projectmanager.h"
#include "slowworkprogress.h"
#include "globals.h"

#include <cstring>

bool ThreeDStroke::active() const
{
    return m_active;
}

StrokeButton ThreeDStroke::button() const
{
    return m_button;
}

const QList<QPoint> &ThreeDStroke::path() const
{
    return m_path;
}

void ThreeDStroke::begin(StrokeButton button)
{
    PixelBuffersLocker pixelsLocker;
    m_active = true;
    m_button = button;
    m_path.clear();
    requireProject()->dirtyPixels().fill(0);
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true), 0);
    prepareSlice(&m_lceSample, &m_locks);
    const ProjectGeometry geometry = requireProject()->geometry();
    m_currentSliceBefore = capture(requireProject()->currentFile(), QRect(0, 0, geometry.fwidth, geometry.fheight));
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
    m_button = StrokeButton::None;
    m_path.clear();
    m_lceSample.clear();
    m_locks.clear();
    m_currentSliceBefore = ThreeDStrokeSlice();
}

const ThreeDStrokeSlice &ThreeDStroke::currentSliceBefore() const
{
    return m_currentSliceBefore;
}

QRect ThreeDStroke::pathArea(const QList<QPoint> &path)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    const int reach = requireProject()->brushSettings().size + 1;
    QRect area;
    for (const QPoint &point : path)
    {
        // The brushes work in working pixels: the cursor position divided by the colour scale
        const QPoint pixel(point.x() / geometry.colMonoScale, point.y() / geometry.colMonoScale);
        area |= QRect(pixel.x() - reach, pixel.y() - reach, 2 * reach + 1, 2 * reach + 1);
    }
    return area.intersected(QRect(0, 0, geometry.fwidth, geometry.fheight));
}

ThreeDStrokeSlice ThreeDStroke::capture(int slice, const QRect &area)
{
    ThreeDStrokeSlice record = describe(slice, area);
    record.before = pack(record);
    return record;
}

int ThreeDStroke::otherSlicesReached()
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

qint64 ThreeDStroke::estimateUndoBytes(const QList<QPoint> &path)
{
    const ThreeDStrokeSlice record = describe(requireProject()->currentFile(), pathArea(path));
    const qint64 bytesPerPixel = (record.masks ? 1 : 0) + (record.locks ? 2 : 0) + record.segments.count();
    return 2 * static_cast<qint64>(otherSlicesReached()) * record.area.width() * record.area.height() * bytesPerPixel;
}

ThreeDStrokeSlice ThreeDStroke::describe(int slice, const QRect &area)
{
    ThreeDStrokeSlice record;
    record.slice = slice;
    record.area = area;
    // The buffers each mode writes
    switch (requireProject()->currentMode())
    {
    case EditMode::Brighten: //brighten: the current segment
        record.segments.append(requireProject()->currentSegment());
        break;
    case EditMode::Mask:
        record.masks = true;
        break;
    case EditMode::Lock:
        record.locks = true;
        break;
    case EditMode::Segment: //segment: every segment, and the masks and locks when it applies them
        record.masks = true;
        record.locks = true;
        for (int i = 0; i < requireProject()->segmentCount(); i++) record.segments.append(i);
        break;
    case EditMode::Recalc: //recalc: the current segment, or every activated one
        for (int i = 0; i < requireProject()->segmentCount(); i++) record.segments.append(i);
        break;
    default:
        break;
    }
    return record;
}

QByteArray ThreeDStroke::pack(const ThreeDStrokeSlice &record)
{
    PixelBuffersLocker pixelsLocker;
    const ProjectGeometry geometry = requireProject()->geometry();
    const QRect &area = record.area;
    QByteArray data;
    if (area.isEmpty()) return data;
    // Masks (1 byte a pixel) and locks (2) are stored bottom row first, as the brushes write them; grey rows top first
    auto appendRows = [&data, &area, &geometry](const uchar *buffer, int stride, int bytesPerPixel, bool bottomUp)
    {
        for (int y = area.top(); y <= area.bottom(); y++)
        {
            const int row = bottomUp ? geometry.fheight - 1 - y : y;
            data.append(reinterpret_cast<const char *>(buffer + row * stride + area.left() * bytesPerPixel), area.width() * bytesPerPixel);
        }
    };
    if (record.masks) appendRows(reinterpret_cast<const uchar *>(requireProject()->masks().constData()), geometry.fwidth, 1, true);
    if (record.locks) appendRows(reinterpret_cast<const uchar *>(requireProject()->locks().constData()), geometry.fwidth * 2, 2, true);
    for (int segment : record.segments)
    {
        const QImage *grey = requireProject()->greyArrays()[segment];
        appendRows(grey->constBits(), static_cast<int>(grey->bytesPerLine()), 1, false);
    }
    return data;
}

void ThreeDStroke::unpack(const ThreeDStrokeSlice &record, const QByteArray &data)
{
    PixelBuffersLocker pixelsLocker;
    const ProjectGeometry geometry = requireProject()->geometry();
    const QRect &area = record.area;
    if (area.isEmpty()) return;
    int position = 0;
    auto takeRows = [&data, &area, &geometry, &position](uchar *buffer, int stride, int bytesPerPixel, bool bottomUp)
    {
        for (int y = area.top(); y <= area.bottom(); y++)
        {
            const int row = bottomUp ? geometry.fheight - 1 - y : y;
            std::memcpy(buffer + row * stride + area.left() * bytesPerPixel, data.constData() + position, area.width() * bytesPerPixel);
            position += area.width() * bytesPerPixel;
        }
    };
    if (record.masks)
    {
        takeRows(reinterpret_cast<uchar *>(requireProject()->masks().data()), geometry.fwidth, 1, true);
        requireProject()->setMasksDirty(true);
    }
    if (record.locks)
    {
        takeRows(reinterpret_cast<uchar *>(requireProject()->locks().data()), geometry.fwidth * 2, 2, true);
        requireProject()->setLocksDirty(true);
    }
    const QList<Segment *> segments = requireProject()->segments();
    for (int segment : record.segments)
    {
        QImage *grey = requireProject()->greyArrays()[segment];
        takeRows(grey->bits(), static_cast<int>(grey->bytesPerLine()), 1, false);
        segments[segment]->Dirty = true;
    }
}

void ThreeDStroke::applyToSlices(const QList<ThreeDStrokeSlice> &records, bool after)
{
    PixelBuffersLocker pixelsLocker;
    if (records.isEmpty()) return;
    // While other slices are in the editor's buffers the timers must not read them, and the 3D preview waits
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    EditorWorkScope editorWork;
    const int current = requireProject()->currentFile();
    // Usually quick, but slices not in the cache are read from disk: a dialog shows after a second
    SlowWorkProgress progress(QStringLiteral("%1 the 3D stroke on %2 other slices...").arg(after ? QStringLiteral("Redoing") : QStringLiteral("Undoing")).arg(records.count()),
                              static_cast<int>(records.count()));
    WriteAllData(current);
    for (int i = 0; i < records.count(); i++)
    {
        const ThreeDStrokeSlice &record = records[i];
        progress.setProgress(i);
        loadSlice(record);
        restore(record, after);
        WriteAllData(record.slice);
    }
    progress.setProgress(static_cast<int>(records.count()));
    LoadAllData(current);
    guiState().setTimersPaused(timersWerePaused);
}

bool ThreeDStroke::recordChanges(ThreeDStrokeSlice *record)
{
    bool changed = false;
    const QByteArray now = pack(*record);
    const QByteArray &before = record->before;
    QByteArray changes(now.size(), '\0');
    QByteArray oldValues(now.size(), '\0');
    for (qsizetype i = 0; i < now.size() && i < before.size(); i++)
    {
        const char change = static_cast<char>(before[i] ^ now[i]);
        if (change != 0)
        {
            changed = true;
            changes[i] = change;
            oldValues[i] = before[i];
        }
    }
    record->changes = qCompress(changes);
    record->oldValues = qCompress(oldValues);
    record->before.clear();
    return changed;
}

void ThreeDStroke::restore(const ThreeDStrokeSlice &record, bool after)
{
    const QByteArray changes = qUncompress(record.changes);
    const QByteArray oldValues = qUncompress(record.oldValues);
    QByteArray data = pack(record);
    for (qsizetype i = 0; i < data.size() && i < changes.size(); i++)
    {
        if (changes[i] != 0)
        {
            data[i] = after ? static_cast<char>(oldValues[i] ^ changes[i]) : oldValues[i];
        }
    }
    unpack(record, data);
}

qint64 ThreeDStroke::storedSize(const ThreeDStrokeSlice &record)
{
    return record.before.size() + record.changes.size() + record.oldValues.size();
}

void ThreeDStroke::loadSlice(const ThreeDStrokeSlice &record)
{
    if (record.masks) LoadMasks(record.slice);
    if (record.locks) LoadLocks(record.slice);
    for (int segment : record.segments) LoadGreyData(record.slice, segment);
}

void ThreeDStroke::prepareSlice(QVector<uchar> *lceSample, QByteArray *locks)
{
    PixelBuffersLocker pixelsLocker;
    if (requireProject()->currentMode() != EditMode::Recalc)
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

void ThreeDStroke::paintPoint(int x, int y, StrokeButton button, QVector<uchar> *lceSample, QByteArray *locks)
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
