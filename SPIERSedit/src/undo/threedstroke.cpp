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

#include "project/segment.h"
#include "undo/threedstroke.h"

#include "processing/display.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "app/guistate.h"
#include "project/projectmanager.h"
#include "app/globals.h"

#include <QThread>
#include <QtConcurrent/QtConcurrentMap>

#include <cstring>

static constexpr int DECOMPRESS_BATCH = 8; /// Most 3D stroke records Undo or Redo decompresses at once

QRect ThreeDStroke::pathArea(Project &project, const QList<QPoint> &path)
{
    const ProjectGeometry geometry = project.geometry();
    const int reach = project.brushSettings().size + 1;
    QRect area;
    for (const QPoint &point : path)
    {
        // The brushes work in working pixels: the cursor position divided by the colour scale
        const QPoint pixel(point.x() / geometry.colMonoScale, point.y() / geometry.colMonoScale);
        area |= QRect(pixel.x() - reach, pixel.y() - reach, 2 * reach + 1, 2 * reach + 1);
    }
    return area.intersected(QRect(0, 0, geometry.fwidth, geometry.fheight));
}

ThreeDStrokeSlice ThreeDStroke::capture(Project &project, int slice, const QRect &area)
{
    ThreeDStrokeSlice record = describe(project, slice, area);
    record.before = pack(project, record);
    return record;
}

ThreeDStrokeSlice ThreeDStroke::describe(Project &project, int slice, const QRect &area)
{
    ThreeDStrokeSlice record;
    record.slice = slice;
    record.area = area;
    // The buffers each mode writes
    switch (project.currentMode())
    {
    case EditMode::Brighten: //brighten: the current segment
        record.segments.append(project.currentSegment());
        break;
    case EditMode::Mask:
        record.masks = true;
        break;
    case EditMode::Lock:
        record.locks = true;
        break;
    case EditMode::Segment: //segment: every segment, and the masks and locks when it applies them
        record.masks = project.brushSettings().segmentAppliesMasks;
        record.locks = project.brushSettings().segmentAppliesLocks;
        for (int i = 0; i < project.segmentCount(); i++) record.segments.append(i);
        break;
    case EditMode::Recalc: //recalc: the current segment, or every activated one
        for (int i = 0; i < project.segmentCount(); i++) record.segments.append(i);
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
 * changed. With @p parts (one entry for each buffer, in the stored order) a buffer whose
 * entry is false is skipped. Call with the pixel buffers lock held.
 *
 **/
template <typename RowFunction>
static void forEachStoredRow(Project &project, const ThreeDStrokeSlice &record, bool writing, RowFunction function, const QList<bool> *parts = nullptr)
{
    const ProjectGeometry geometry = project.geometry();
    const QRect &area = record.area;
    if (area.isEmpty()) return;
    qsizetype position = 0;
    int part = 0;
    // A part left out (see ThreeDStroke::changedParts()) is skipped: its buffer is not touched
    auto included = [parts, &part]()
    {
        return parts == nullptr || parts->value(part++, true);
    };
    auto rows = [&function, &area, &geometry, &position](uchar *buffer, qsizetype stride, int bytesPerPixel, bool bottomUp, bool use)
    {
        const qsizetype length = static_cast<qsizetype>(area.width()) * bytesPerPixel;
        if (!use)
        {
            position += length * area.height();
            return;
        }
        for (int y = area.top(); y <= area.bottom(); y++)
        {
            const qsizetype row = bottomUp ? geometry.fheight - 1 - y : y;
            function(buffer + row * stride + static_cast<qsizetype>(area.left()) * bytesPerPixel, length, position);
            position += length;
        }
    };
    if (record.masks)
    {
        const bool use = included();
        QByteArray &masks = project.masks();
        rows(writing && use ? reinterpret_cast<uchar *>(masks.data()) : const_cast<uchar *>(reinterpret_cast<const uchar *>(masks.constData())), geometry.fwidth, 1, true, use);
        if (writing && use) project.setMasksDirty(true);
    }
    if (record.locks)
    {
        const bool use = included();
        QByteArray &locks = project.locks();
        rows(writing && use ? reinterpret_cast<uchar *>(locks.data()) : const_cast<uchar *>(reinterpret_cast<const uchar *>(locks.constData())), geometry.fwidth * 2, 2, true, use);
        if (writing && use) project.setLocksDirty(true);
    }
    const QList<Segment *> segments = project.segments();
    for (int segment : record.segments)
    {
        const bool use = included();
        QImage *grey = project.greyArrays()[segment];
        rows(writing && use ? grey->bits() : const_cast<uchar *>(grey->constBits()), grey->bytesPerLine(), 1, false, use);
        if (writing && use) segments[segment]->Dirty = true;
    }
}

QByteArray ThreeDStroke::pack(Project &project, const ThreeDStrokeSlice &record)
{
    PixelBuffersLocker pixelsLocker(project);
    QByteArray data;
    forEachStoredRow(project, record, false, [&data](const uchar *row, qsizetype length, qsizetype)
    {
        data.append(reinterpret_cast<const char *>(row), length);
    });
    return data;
}

void ThreeDStroke::unpack(Project &project, const ThreeDStrokeSlice &record, const QByteArray &data)
{
    PixelBuffersLocker pixelsLocker(project);
    forEachStoredRow(project, record, true, [&data](uchar *row, qsizetype length, qsizetype position)
    {
        std::memcpy(row, data.constData() + position, length);
    });
}

void ThreeDStroke::applyToSlices(Project &project, const QList<ThreeDStrokeSlice> &records, bool after, const std::function<void(int)> &progress)
{
    PixelBuffersLocker pixelsLocker(project);
    if (records.isEmpty()) return;
    // While other slices are in the editor's buffers the timers must not read them, and the 3D preview waits
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    EditorWorkScope editorWork(project);
    const int current = project.currentFile();
    saveChangedSliceData(project, current);
    // Decompressing touches no project data, so a batch of records is decompressed at once on the
    // pool threads; the batch limits the memory held (two buffers the size of each record's area)
    const int batchSize = qBound(1, QThread::idealThreadCount(), DECOMPRESS_BATCH);
    for (int start = 0; start < records.count(); start += batchSize)
    {
        const QList<ThreeDStrokeSlice> batch = records.mid(start, batchSize);
        const QList<ThreeDStrokeChanges> decompressed = QtConcurrent::blockingMapped<QList<ThreeDStrokeChanges>>(batch, &ThreeDStroke::decompress);
        for (int i = 0; i < batch.count(); i++)
        {
            const ThreeDStrokeSlice &record = batch[i];
            progress(start + i);
            // Only the buffers the stroke changed on this slice are loaded, restored and saved: the
            // others keep another slice's data meanwhile, but are not marked changed, so nothing
            // writes them, and the current slice is loaded again below
            const QList<bool> parts = changedParts(record, decompressed[i]);
            loadSlice(project, record, &parts);
            restore(project, record, decompressed[i], after, &parts);
            saveChangedSliceData(project, record.slice);
        }
    }
    progress(static_cast<int>(records.count()));
    loadSliceData(project, current);
    guiState().setTimersPaused(timersWerePaused);
}

bool ThreeDStroke::recordChanges(Project &project, ThreeDStrokeSlice *record, ThreeDStrokeChanges *uncompressed)
{
    bool changed = false;
    const QByteArray now = pack(project, *record);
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
    record->before.clear();
    if (uncompressed)
    {
        uncompressed->changes = changes;
        uncompressed->oldValues = oldValues;
        return changed;
    }
    ThreeDStrokeChanges uncompressedChanges;
    uncompressedChanges.changes = changes;
    uncompressedChanges.oldValues = oldValues;
    const ThreeDStrokeChanges compressed = compress(uncompressedChanges);
    record->changes = compressed.changes;
    record->oldValues = compressed.oldValues;
    return changed;
}

ThreeDStrokeChanges ThreeDStroke::compress(const ThreeDStrokeChanges &uncompressed)
{
    ThreeDStrokeChanges result;
    result.changes = qCompress(uncompressed.changes);
    result.oldValues = qCompress(uncompressed.oldValues);
    return result;
}

bool ThreeDStroke::mergeRecords(QList<ThreeDStrokeSlice> *into, const QList<ThreeDStrokeSlice> &more)
{
    // Checked first, so a failure changes nothing
    QList<int> matches;
    for (const ThreeDStrokeSlice &record : more)
    {
        int match = -1;
        for (int i = 0; i < into->count(); i++)
        {
            if (into->at(i).slice == record.slice) match = i;
        }
        if (match >= 0)
        {
            const ThreeDStrokeSlice &first = into->at(match);
            if (first.area != record.area || first.masks != record.masks || first.locks != record.locks || first.segments != record.segments) return false;
        }
        matches.append(match);
    }
    for (int r = 0; r < more.count(); r++)
    {
        if (matches.at(r) < 0)
        {
            into->append(more.at(r));
            continue;
        }
        ThreeDStrokeSlice &first = (*into)[matches.at(r)];
        const ThreeDStrokeChanges earlier = decompress(first);
        const ThreeDStrokeChanges later = decompress(more.at(r));
        const qsizetype size = qMin(earlier.changes.size(), later.changes.size());
        ThreeDStrokeChanges combined;
        combined.changes = QByteArray(size, '\0');
        combined.oldValues = QByteArray(size, '\0');
        const char *change1 = earlier.changes.constData();
        const char *old1 = earlier.oldValues.constData();
        const char *change2 = later.changes.constData();
        const char *old2 = later.oldValues.constData();
        char *change = combined.changes.data();
        char *old = combined.oldValues.data();
        for (qsizetype i = 0; i < size; i++)
        {
            // Before the first XOR after the second; the old value is the first's where it changed the byte, else
            // the second's (the byte was then as before the first); zero where the two cancel out
            change[i] = static_cast<char>(change1[i] ^ change2[i]);
            if (change[i] != 0) old[i] = change1[i] != 0 ? old1[i] : old2[i];
        }
        const ThreeDStrokeChanges compressed = compress(combined);
        first.changes = compressed.changes;
        first.oldValues = compressed.oldValues;
    }
    return true;
}

ThreeDStrokeChanges ThreeDStroke::decompress(const ThreeDStrokeSlice &record)
{
    ThreeDStrokeChanges result;
    result.changes = qUncompress(record.changes);
    result.oldValues = qUncompress(record.oldValues);
    return result;
}

QList<bool> ThreeDStroke::changedParts(const ThreeDStrokeSlice &record, const ThreeDStrokeChanges &changes)
{
    QList<bool> parts;
    const qsizetype pixels = static_cast<qsizetype>(record.area.width()) * record.area.height();
    QList<qsizetype> sizes;
    if (record.masks) sizes.append(pixels);
    if (record.locks) sizes.append(2 * pixels);
    for (qsizetype i = 0; i < record.segments.count(); i++) sizes.append(pixels);
    const char *change = changes.changes.constData();
    const qsizetype stored = changes.changes.size();
    qsizetype position = 0;
    for (qsizetype size : std::as_const(sizes))
    {
        bool changed = false;
        for (qsizetype i = position; i < qMin(position + size, stored) && !changed; i++)
        {
            changed = change[i] != 0;
        }
        parts.append(changed);
        position += size;
    }
    return parts;
}

void ThreeDStroke::restore(Project &project, const ThreeDStrokeSlice &record, bool after)
{
    const ThreeDStrokeChanges changes = decompress(record);
    restore(project, record, changes, after, nullptr);
}

void ThreeDStroke::restore(Project &project, const ThreeDStrokeSlice &record, const ThreeDStrokeChanges &changes, bool after, const QList<bool> *parts)
{
    PixelBuffersLocker pixelsLocker(project);
    const char *change = changes.changes.constData();
    const char *old = changes.oldValues.constData();
    const qsizetype stored = qMin(changes.changes.size(), changes.oldValues.size());
    // Straight into the editor's buffers, row by row, with plain pointers (no copy of the stored part)
    forEachStoredRow(project, record, true, [change, old, stored, after](uchar *row, qsizetype length, qsizetype position)
    {
        const qsizetype end = qMin(position + length, stored);
        for (qsizetype i = position; i < end; i++)
        {
            if (change[i] != 0)
            {
                row[i - position] = static_cast<uchar>(after ? old[i] ^ change[i] : old[i]);
            }
        }
    }, parts);
}

qint64 ThreeDStroke::storedSize(const ThreeDStrokeSlice &record)
{
    return record.before.size() + record.changes.size() + record.oldValues.size();
}

void ThreeDStroke::loadSlice(Project &project, const ThreeDStrokeSlice &record, const QList<bool> *parts)
{
    int part = 0;
    auto included = [parts, &part]()
    {
        return parts == nullptr || parts->value(part++, true);
    };
    if (record.masks && included()) loadMasks(project, record.slice);
    if (record.locks && included()) loadLocks(project, record.slice);
    for (int segment : record.segments)
    {
        if (included()) loadSegmentImage(project, record.slice, segment);
    }
}
