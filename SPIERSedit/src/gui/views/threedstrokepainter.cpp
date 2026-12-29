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
#include "app/workprogress.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/paintbrush.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "processing/display.h"
#include "processing/generationmethod.h"
#include "project/projectmanager.h"
#include "project/segment.h"

#include <QElapsedTimer>
#include <QFuture>
#include <QRect>
#include <QtConcurrent/QtConcurrentRun>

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
    PixelBuffersLocker pixelsLocker(*requireProject());
    m_active = true;
    m_button = button;
    m_path.clear();
    requireProject()->dirtyPixels().fill(0);
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true), 0);
    prepareSlice(&m_lceSample, &m_locks);
    const ProjectGeometry geometry = requireProject()->geometry();
    m_currentSliceBefore = ThreeDStroke::capture(*requireProject(), requireProject()->currentFile(), QRect(0, 0, geometry.fwidth, geometry.fheight));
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
        for (int file = current + direction; file >= 0 && file < slices.files.count(); file += direction) //as replay()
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
    const ThreeDStrokeSlice record = ThreeDStroke::describe(*requireProject(), requireProject()->currentFile(), ThreeDStroke::pathArea(*requireProject(), path));
    const qint64 bytesPerPixel = (record.masks ? 1 : 0) + (record.locks ? 2 : 0) + record.segments.count();
    return 2 * static_cast<qint64>(otherSlicesReached()) * record.area.width() * record.area.height() * bytesPerPixel;
}

void ThreeDStrokePainter::prepareSlice(QVector<uchar> *lceSample, QByteArray *locks)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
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
    *locks = DoMaskLocking(*requireProject());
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

bool ThreeDStrokePainter::replay(WorkProgress &progress, const QList<QPoint> &path, StrokeButton button, const ThreeDStrokeSlice *currentSliceBefore,
                                 QList<ThreeDStrokeSlice> *changes, bool keepRecords)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QVector<uchar> LCE_sample; /// Recalc in LCE generation: each slice's grey sample
    const ProjectSlices slices = requireProject()->slices();
    const QRect area = ThreeDStroke::pathArea(*requireProject(), path);
    QList<ThreeDStrokeSlice> painted; //each slice painted here, before and after
    // Compressing each record is pure data work: it runs on the pool threads while the loop goes on
    QList<QFuture<ThreeDStrokeChanges>> compressing; //one for each record in painted

    // While the loop below runs, the editor's buffers hold other slices: the
    // undo, autosave and screen update timers must not read them
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    // and the 3D preview's rebuild waits, rather than holding the slice cache that each save needs
    EditorWorkScope editorWork(*requireProject());

    // Each mode loads only the buffers its brush reads and writes; the slices
    // are saved through saveChangedSliceData, which writes only what is dirty
    auto loadForBrush = [](int file)
    {
        const int segmentCount = requireProject()->segmentCount();
        switch (requireProject()->currentMode())
        {
        case EditMode::Brighten:
            for (int n = 0; n < segmentCount; n++) loadSegmentImage(*requireProject(), file, n);
            break;
        case EditMode::Mask:
            loadMasks(*requireProject(), file);
            break;
        case EditMode::Lock:
            loadLocks(*requireProject(), file);
            break;
        case EditMode::Segment:
        {
            // The segment brush reads and writes the masks and locks only when it applies them;
            // when it does not, the buffers keep another slice's, unchanged, and are not saved
            const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
            for (int n = 0; n < segmentCount; n++) loadSegmentImage(*requireProject(), file, n);
            if (brushSettings.segmentAppliesMasks) loadMasks(*requireProject(), file);
            if (brushSettings.segmentAppliesLocks) loadLocks(*requireProject(), file);
            break;
        }
        default: //recalc reads the colour data too
            loadSliceData(*requireProject(), file);
            break;
        }
    };
    QElapsedTimer sinceEvents; //not started: the first slice processes events, which shows the dialog

    progress.begin(QStringLiteral("Applying 3D brush..."), true);
    int count = 0;
    double BaseOffset = slices.stretches[requireProject()->currentFile()];
    //the slices the loop below visits: forwards, then backwards, each up to the
    //last slice the brush reaches
    int sliceTotal = 0;
    for (int direction : {1, -1})
    {
        for (int file = direction == 1 ? requireProject()->currentFile() : requireProject()->currentFile() - 1;
                file >= 0 && file < slices.files.count(); file += direction)
        {
            if (!guiState().brush().threeDBrushReaches(qAbs(slices.stretches[file] - BaseOffset),
                                                         PaintBrush::shapeFor(requireProject()->brushSettings().square, true)))
            {
                break;
            }
            sliceTotal++;
        }
    }
    // Whether the brush paints any pixel on a slice: the loop's own test (the brush sized for the slice).
    // It leaves the brush sized for that slice, as the loop sizes it again anyway
    auto brushReaches = [&slices, BaseOffset](int file)
    {
        guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true),
                                  qAbs(slices.stretches[file] - BaseOffset));
        return guiState().brush().PixelCount > 0;
    };
    progress.setSteps(qMax(1, sliceTotal));
    int wfile = requireProject()->currentFile();

    bool forwards = true;
    bool done = false;
    do
    {
        // Each slice starts unpainted: brighten adds only what a pixel has not had yet in this stroke, so a
        // record shared by all slices left every slice but the first unchanged
        requireProject()->dirtyPixels().fill(0);
        guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true),
                                  qAbs(slices.stretches[wfile] - BaseOffset));

        if (wfile != requireProject()->currentFile() || !currentSliceBefore)
        {
            ThreeDStrokeSlice record;
            if (keepRecords) record = ThreeDStroke::capture(*requireProject(), wfile, area);
            QByteArray sliceLocks;
            prepareSlice(&LCE_sample, &sliceLocks);
            for (const QPoint &point : path)
            {
                paintPoint(point.x(), point.y(), button, &LCE_sample, &sliceLocks);
            }
            ThreeDStrokeChanges uncompressed;
            if (keepRecords && ThreeDStroke::recordChanges(*requireProject(), &record, &uncompressed))
            {
                painted.append(record);
                compressing.append(QtConcurrent::run(&ThreeDStroke::compress, uncompressed));
            }
        }
        progress.setStep(count++);
        if (!sinceEvents.isValid() || sinceEvents.elapsed() >= 50) //keep the dialog painted without paying for it on every slice
        {
            progress.stopRequested();
            sinceEvents.restart();
        }
        saveChangedSliceData(*requireProject(), wfile);
        if (progress.stopWasRequested()) //stop with this slice saved; the current slice is reloaded below
        {
            done = true;
            goto past;
        }
        //attempt to load next file in sequence
        if (guiState().brush().PixelCount == 0)
        {
            if (forwards)
            {
                forwards = false;    //switch direction - or stop!
                wfile = requireProject()->currentFile() - 1;
                goto past;
            }
            else
            {
                done = true;
                goto past;
            }
        }

        if (forwards) wfile++;
        else wfile--;
        if (wfile >= slices.files.count() || wfile < 0)
        {
            if (forwards)
            {
                forwards = false;
                wfile = requireProject()->currentFile() - 1;
            }
            else done = true;
        }
past:
        if (wfile < 0) //turned back from the first slice: there is nothing behind it
        {
            done = true;
        }
        // A slice the brush does not reach is not loaded (it used to be loaded, painted with
        // nothing and saved unchanged): going forwards, turn back; going back, stop
        if (done == false && !brushReaches(wfile))
        {
            if (forwards)
            {
                forwards = false;
                wfile = requireProject()->currentFile() - 1;
                if (wfile < 0 || !brushReaches(wfile)) done = true;
            }
            else
            {
                done = true;
            }
        }
        if (done == false) //should be able to load next file
            loadForBrush(wfile);
    }
    while (done == false);
    for (int i = 0; i < painted.count(); i++) //the records are complete once compressed
    {
        const ThreeDStrokeChanges compressed = compressing[i].result();
        painted[i].changes = compressed.changes;
        painted[i].oldValues = compressed.oldValues;
    }

    const bool cancelled = progress.stopWasRequested();
    if (cancelled) //put back every slice the stroke changed
    {
        for (const ThreeDStrokeSlice &record : std::as_const(painted))
        {
            ThreeDStroke::loadSlice(*requireProject(), record);
            ThreeDStroke::restore(*requireProject(), record, false);
            saveChangedSliceData(*requireProject(), record.slice);
        }
    }
    progress.end();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    if (cancelled && currentSliceBefore && keepRecords) //and the current slice as it was before the drag
    {
        ThreeDStroke::unpack(*requireProject(), *currentSliceBefore, currentSliceBefore->before);
        saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    }
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true), 0);
    guiState().setTimersPaused(timersWerePaused);
    if (changes && !cancelled)
    {
        for (const ThreeDStrokeSlice &record : std::as_const(painted))
        {
            if (record.slice != requireProject()->currentFile()) changes->append(record);
        }
    }
    return !cancelled;
}
