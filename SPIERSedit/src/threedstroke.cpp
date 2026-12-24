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

/**
 *
 * Calls @p function(row, length, position) for each row of the record's buffers within its
 * area, in the stored order (masks, locks, then each segment's grey), where @p position is
 * the row's offset in the stored data. Masks (1 byte a pixel) and locks (2) are stored
 * bottom row first, as the brushes write them; grey rows top first. With @p writing the
 * buffers are made writable (a grey image is detached from the cache's copy) and marked
 * changed. Call with the pixel buffers lock held.
 *
 **/
template <typename RowFunction>
static void forEachStoredRow(const ThreeDStrokeSlice &record, bool writing, RowFunction function)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    const QRect &area = record.area;
    if (area.isEmpty()) return;
    qsizetype position = 0;
    auto rows = [&function, &area, &geometry, &position](uchar *buffer, qsizetype stride, int bytesPerPixel, bool bottomUp)
    {
        const qsizetype length = static_cast<qsizetype>(area.width()) * bytesPerPixel;
        for (int y = area.top(); y <= area.bottom(); y++)
        {
            const qsizetype row = bottomUp ? geometry.fheight - 1 - y : y;
            function(buffer + row * stride + static_cast<qsizetype>(area.left()) * bytesPerPixel, length, position);
            position += length;
        }
    };
    if (record.masks)
    {
        QByteArray &masks = requireProject()->masks();
        rows(writing ? reinterpret_cast<uchar *>(masks.data()) : const_cast<uchar *>(reinterpret_cast<const uchar *>(masks.constData())), geometry.fwidth, 1, true);
        if (writing) requireProject()->setMasksDirty(true);
    }
    if (record.locks)
    {
        QByteArray &locks = requireProject()->locks();
        rows(writing ? reinterpret_cast<uchar *>(locks.data()) : const_cast<uchar *>(reinterpret_cast<const uchar *>(locks.constData())), geometry.fwidth * 2, 2, true);
        if (writing) requireProject()->setLocksDirty(true);
    }
    const QList<Segment *> segments = requireProject()->segments();
    for (int segment : record.segments)
    {
        QImage *grey = requireProject()->greyArrays()[segment];
        rows(writing ? grey->bits() : const_cast<uchar *>(grey->constBits()), grey->bytesPerLine(), 1, false);
        if (writing) segments[segment]->Dirty = true;
    }
}

QByteArray ThreeDStroke::pack(const ThreeDStrokeSlice &record)
{
    PixelBuffersLocker pixelsLocker;
    QByteArray data;
    forEachStoredRow(record, false, [&data](const uchar *row, qsizetype length, qsizetype)
    {
        data.append(reinterpret_cast<const char *>(row), length);
    });
    return data;
}

void ThreeDStroke::unpack(const ThreeDStrokeSlice &record, const QByteArray &data)
{
    PixelBuffersLocker pixelsLocker;
    forEachStoredRow(record, true, [&data](uchar *row, qsizetype length, qsizetype position)
    {
        std::memcpy(row, data.constData() + position, length);
    });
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
    const qsizetype size = qMin(now.size(), before.size());
    QByteArray changes(now.size(), '\0');
    QByteArray oldValues(now.size(), '\0');
    // Plain pointers: QByteArray's non-const operator[] checks for sharing on every byte
    const char *nowData = now.constData();
    const char *beforeData = before.constData();
    char *changeData = changes.data();
    char *oldData = oldValues.data();
    for (qsizetype i = 0; i < size; i++)
    {
        const char change = static_cast<char>(beforeData[i] ^ nowData[i]);
        if (change != 0)
        {
            changed = true;
            changeData[i] = change;
            oldData[i] = beforeData[i];
        }
    }
    record->changes = qCompress(changes);
    record->oldValues = qCompress(oldValues);
    record->before.clear();
    return changed;
}

void ThreeDStroke::restore(const ThreeDStrokeSlice &record, bool after)
{
    PixelBuffersLocker pixelsLocker;
    const QByteArray changes = qUncompress(record.changes);
    const QByteArray oldValues = qUncompress(record.oldValues);
    const char *change = changes.constData();
    const char *old = oldValues.constData();
    const qsizetype stored = qMin(changes.size(), oldValues.size());
    // Straight into the editor's buffers, row by row, with plain pointers (no copy of the stored part)
    forEachStoredRow(record, true, [change, old, stored, after](uchar *row, qsizetype length, qsizetype position)
    {
        const qsizetype end = qMin(position + length, stored);
        for (qsizetype i = position; i < end; i++)
        {
            if (change[i] != 0)
            {
                row[i - position] = static_cast<uchar>(after ? old[i] ^ change[i] : old[i]);
            }
        }
    });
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
