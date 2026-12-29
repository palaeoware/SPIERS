/**
 * @file
 * Source: Stress tests for background threads that read the project globals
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

#include "app/appsettings.h"
#include "app/guistate.h"
#include "gui/views/paintbrush.h"
#include "editcoretests.h"
#include "io/slices/slicefiles.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/previewwidget.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "gui/dialogs/settingsdialog.h"
#include "project/slicewriter.h"
#include "statedump.h"
#include "testharness.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>
#include <QThread>

namespace {

const int PREVIEW_TIMEOUT_MS = 60000;

/// Number of stress rounds; raise with SPIERS_STRESS_ROUNDS for a longer soak
int stressRounds()
{
    const int requested = qEnvironmentVariableIntValue("SPIERS_STRESS_ROUNDS");
    return requested > 0 ? requested : 3;
}

bool concurrencyProject(const QString &name, QString *error)
{
    DatasetSpec spec;
    spec.name = name;
    spec.width = 98;
    spec.height = 75;
    spec.slices = 16;
    spec.seed = 404;
    if (!Harness::createProject(spec, 1, error))
    {
        return false;
    }
    Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
    Harness::pressGenerate(0);
    return Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
}

/**
 *
 * A fixed sequence of edits over several slices. Run once with the preview
 * idle and once with it rebuilding: the files written must be identical.
 *
 **/
void runEditScript(bool withPreviewBuilds)
{
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    for (int step = 0; step < 24; step++)
    {
        if (withPreviewBuilds && step % 4 == 0)
        {
            Harness::window()->previewWidget3D->forceRebuild();
        }
        Harness::gotoSlice((step * 5) % requireProject()->slices().fileCount);
        guiState().brush().mask(10 + step * 3, 20 + step, 1);
        guiState().brush().lock(70 - step, 40, step % 2 == 0 ? 255 : 0);
        QCoreApplication::processEvents();
    }
    Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
}

/**
 *
 * Brighten strokes on one slice, without changing slice. With preview builds
 * running, the strokes land while the builder works through the other slices.
 *
 **/
QStringList runBrightenScript(bool withPreviewBuilds)
{
    Harness::gotoSlice(5);
    Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    Harness::endStroke();
    for (int step = 0; step < 40; step++)
    {
        if (withPreviewBuilds && step % 4 == 0)
        {
            Harness::window()->previewWidget3D->forceRebuild();
        }
        if (withPreviewBuilds)
        {
            // Let the builder run without handling its queued signals, as when
            // the user is mid-stroke: it gets through some or all of the slices first.
            QThread::msleep(static_cast<unsigned long>((step / 4) % 4) * 10);
        }
        guiState().brush().brighten(10 + step * 2, 15 + step, 0, step % 2 == 0 ? 30 : -20);
        Harness::endStroke();
        Harness::processEvents(2);
    }
    Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
    Harness::window()->preview3DAutoRenderChk->setChecked(false);

    // Every slice as the editor sees it: a stroke that went to the wrong slice
    // shows up in that slice's cached grey data even before it is written out.
    QStringList fingerprints;
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        fingerprints.append(QStringLiteral("slice %1 %2").arg(slice).arg(Harness::currentSliceFingerprint()));
    }
    Harness::window()->preview3DAutoRenderChk->setChecked(true);
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    return fingerprints;
}

}

void TestConcurrency::initTestCase()
{
    QString error;
    QVERIFY2(concurrencyProject(QStringLiteral("concurrency"), &error), qPrintable(error));
    m_root = Harness::projectRoot();

    // Baseline: each slice's in-memory buffers with nothing running in the background.
    m_sliceBaseline.clear();
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
        m_sliceBaseline.append(Harness::currentSliceFingerprint());
    }
    Harness::gotoSlice(0);
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
}

void TestConcurrency::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

/**
 *
 * The preview builder loads every slice into the shared grey array and mask buffers
 * while it works. Once it has finished, the editor's own slice must be back
 * exactly as it was.
 *
 **/
void TestConcurrency::previewBuildLeavesEditorBuffersIntact()
{
    const int slices[] = {0, 7, 15};
    for (int slice : slices)
    {
        Harness::gotoSlice(slice);
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
        QCOMPARE(Harness::currentSliceFingerprint(), m_sliceBaseline.at(slice));

        Harness::window()->previewWidget3D->forceRebuild();
        // Guard against a silent pass: no GL context or a hidden 3D dock means no build thread at all.
        QVERIFY2(!Harness::window()->previewWidget3D->findChildren<QThread *>().isEmpty(),
                 "the 3D preview did not start a build thread, so this test checks nothing");
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
        QCOMPARE(Harness::currentSliceFingerprint(), m_sliceBaseline.at(slice));
    }
}

/**
 *
 * Painting comes first: while the editor is in a stroke (a 3D brush, or the
 * mouse held down), a preview rebuild reads no slices and so never holds the
 * slice cache the editor needs. It can still be cancelled meanwhile, and it
 * finishes once the stroke ends.
 *
 **/
void TestConcurrency::previewRebuildWaitsWhileEditing()
{
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
    const QString sliceBefore = Harness::currentSliceFingerprint();
    PreviewWidget *preview = Harness::window()->previewWidget3D;
    auto building = [preview]
    {
        const QList<QThread *> threads = preview->findChildren<QThread *>();
        for (QThread *thread : threads)
        {
            if (thread->isRunning())
            {
                return true;
            }
        }
        return false;
    };

    requireProject()->beginEditorWork();
    QVERIFY(requireProject()->editorBusy());
    preview->forceRebuild();
    QVERIFY2(building(), "the 3D preview did not start a build thread, so this test checks nothing");
    // Long enough for several whole builds of this project
    QTest::qWait(1500);
    const bool stillWaiting = building();

    QElapsedTimer cancel;
    cancel.start();
    preview->forceRebuild();
    const qint64 cancelMilliseconds = cancel.elapsed();
    requireProject()->endEditorWork();
    QVERIFY(!requireProject()->editorBusy());

    QVERIFY2(stillWaiting, "the preview rebuild ran while the editor was busy");
    QVERIFY2(cancelMilliseconds < 1000, qPrintable(QStringLiteral("cancelling a waiting rebuild took %1 ms").arg(cancelMilliseconds)));
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
    QCOMPARE(Harness::currentSliceFingerprint(), sliceBefore);

    // A mouse stroke: busy from press to release, and a press after a lost release starts afresh
    requireProject()->setMouseStrokeActive(true);
    QVERIFY(requireProject()->editorBusy());
    requireProject()->setMouseStrokeActive(true);
    requireProject()->setMouseStrokeActive(false);
    QVERIFY(!requireProject()->editorBusy());
}

namespace
{

/// True while a 3D preview build thread is running
bool previewBuilding()
{
    const QList<QThread *> threads = Harness::window()->previewWidget3D->findChildren<QThread *>();
    for (QThread *thread : threads)
    {
        if (thread->isRunning())
        {
            return true;
        }
    }
    return false;
}

}

/**
 *
 * At High priority (Advanced prefs) the rebuild does not wait for painting.
 * Raising the priority applies to a rebuild already waiting, too.
 *
 **/
void TestConcurrency::previewPriorityHighKeepsBuilding()
{
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
    PreviewWidget *preview = Harness::window()->previewWidget3D;
    requireProject()->beginEditorWork();

    appSettings().setPreviewPriority(0);
    preview->forceRebuild();
    QVERIFY2(previewBuilding(), "the 3D preview did not start a build thread, so this test checks nothing");
    QTest::qWait(500);
    const bool waitedAtLow = previewBuilding();

    appSettings().setPreviewPriority(2);
    preview->applyBuildPriority();
    const bool finishedAtHigh = Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);

    preview->forceRebuild();
    const bool newBuildFinishedAtHigh = Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);

    requireProject()->endEditorWork();
    appSettings().setPreviewPriority(0);
    preview->applyBuildPriority();
    QVERIFY(waitedAtLow);
    QVERIFY2(finishedAtHigh, "raising the priority did not release a waiting rebuild");
    QVERIFY2(newBuildFinishedAtHigh, "a rebuild at High priority waited for the editor");
}

/**
 *
 * The setting in Advanced prefs: the dialog shows the current value, OK
 * stores the new one, and it is saved with the other settings.
 *
 **/
void TestConcurrency::previewPrioritySetting()
{
    appSettings().setPreviewPriority(0);
    {
        SettingsDialog dialog;
        QCOMPARE(dialog.PreviewPriorityCombo->count(), 3);
        QCOMPARE(dialog.PreviewPriorityCombo->currentIndex(), 0);
        dialog.PreviewPriorityCombo->setCurrentIndex(1);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    QCOMPARE(appSettings().previewPriority(), 1);

    appSettings().setPreviewPriority(2);
    WriteSuperGlobals();
    appSettings().setPreviewPriority(0);
    ReadSuperGlobals();
    const int reread = appSettings().previewPriority();

    appSettings().setPreviewPriority(0);
    WriteSuperGlobals();
    Harness::applyDeterministicPreferences();
    QCOMPARE(reread, 2);
}

/**
 *
 * Moving between slices while preview builds run: every slice the editor
 * lands on must hold the same data as in the quiet baseline.
 *
 **/
void TestConcurrency::navigationDuringPreviewBuilds()
{
    QStringList mismatches;
    const int rounds = stressRounds();
    for (int round = 0; round < rounds; round++)
    {
        Harness::window()->previewWidget3D->forceRebuild();
        for (int step = 0; step < requireProject()->slices().fileCount; step++)
        {
            const int slice = (step * 7 + round) % requireProject()->slices().fileCount;
            Harness::gotoSlice(slice);
            const QString fingerprint = Harness::currentSliceFingerprint();
            if (fingerprint != m_sliceBaseline.at(slice))
            {
                mismatches.append(QStringLiteral("round %1 slice %2").arg(round).arg(slice));
            }
        }
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
    }
    QVERIFY2(mismatches.isEmpty(), qPrintable(QStringLiteral("slice data differed from baseline: ") + mismatches.join(QStringLiteral(", "))));
}

/**
 *
 * The same edit script on two identical projects, one with preview builds
 * running throughout. Every working file must end up the same.
 *
 **/
void TestConcurrency::editingDuringPreviewBuilds()
{
    QString error;
    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_edit_quiet"), &error), qPrintable(error));
    Harness::window()->preview3DAutoRenderChk->setChecked(false);
    runEditScript(false);
    const QStringList quiet = dumpWorkingFiles(Harness::projectRoot());
    Harness::window()->preview3DAutoRenderChk->setChecked(true);

    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_edit_busy"), &error), qPrintable(error));
    runEditScript(true);
    const QStringList busy = dumpWorkingFiles(Harness::projectRoot());

    QCOMPARE(busy.count(), quiet.count());
    for (int i = 0; i < busy.count(); i++)
    {
        QCOMPARE(busy.at(i), quiet.at(i));
    }
}

/**
 *
 * Starting a new, differently sized project while a preview build of the old
 * one is still running. The build thread reads the file count, fwidth, the
 * grey arrays and the segments; the new project must come up exactly as it
 * does with nothing running.
 *
 **/
void TestConcurrency::projectSwitchDuringPreviewBuild()
{
    QString error;
    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_switch_from"), &error), qPrintable(error));

    DatasetSpec target;
    target.name = QStringLiteral("concurrency_switch_to");
    target.width = 64;
    target.height = 52;
    target.slices = 7;
    target.seed = 99;

    // Quiet reference: the target project created with no preview build running.
    QVERIFY2(Harness::createProject(target, 1, &error), qPrintable(error));
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
    const QStringList quietState = dumpProjectState(Harness::projectRoot());
    const QStringList quietFiles = dumpWorkingFiles(Harness::projectRoot());

    const int rounds = stressRounds();
    for (int round = 0; round < rounds; round++)
    {
        QVERIFY2(concurrencyProject(QStringLiteral("concurrency_switch_from"), &error), qPrintable(error));
        Harness::window()->previewWidget3D->forceRebuild();
        QVERIFY2(!Harness::window()->previewWidget3D->findChildren<QThread *>().isEmpty(),
                 "the 3D preview did not start a build thread, so this test checks nothing");

        // No waiting: switch while the old project's build is in flight.
        QVERIFY2(Harness::createProject(target, 1, &error), qPrintable(error));
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));

        const QStringList busyState = dumpProjectState(Harness::projectRoot());
        const QStringList busyFiles = dumpWorkingFiles(Harness::projectRoot());
        QCOMPARE(busyState.count(), quietState.count());
        for (int i = 0; i < quietState.count(); i++)
        {
            QCOMPARE(busyState.at(i), quietState.at(i));
        }
        QCOMPARE(busyFiles, quietFiles);
    }
    VERIFY_GOLDEN(QStringLiteral("concurrency_switch_state"), quietState);
}

/**
 *
 * Deleting a segment while a preview build is running. The build captured the
 * segment count when it started; deleting shrinks the segment and grey-array
 * lists, so each slice must use the counts it actually sees, and the deletion
 * must not run between the build's reads.
 *
 **/
void TestConcurrency::segmentDeleteDuringPreviewBuild()
{
    QString error;
    const int rounds = stressRounds();
    for (int round = 0; round < rounds; round++)
    {
        QVERIFY2(concurrencyProject(QStringLiteral("concurrency_segment_delete_%1").arg(round), &error), qPrintable(error));
        Harness::invokeWindowSlot("on_SegmentAdd_pressed");
        Harness::invokeWindowSlot("on_SegmentAdd_pressed");
        Harness::fixRandomColours();
        QCOMPARE(requireProject()->segmentCount(), 3);
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));

        Harness::window()->previewWidget3D->forceRebuild();
        QVERIFY2(!Harness::window()->previewWidget3D->findChildren<QThread *>().isEmpty(),
                 "the 3D preview did not start a build thread, so this test checks nothing");

        // No waiting: delete the last segment while the build is in flight.
        const QList<Segment *> segments = requireProject()->segments();
        for (int i = 0; i < segments.count(); i++)
        {
            Harness::window()->segmentsPanel->item(i)->setSelected(i == 2);
        }
        Harness::invokeWindowSlot("on_SegmentDelete_pressed");
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
        QCOMPARE(requireProject()->segmentCount(), 2);
        QCOMPARE(requireProject()->segments().count(), 2);
        PixelBuffersLocker pixelsLocker(*requireProject());
        QCOMPARE(requireProject()->greyArrays().count(), 2);
    }
}

/**
 *
 * Painting grey data on the current slice while preview builds run. The
 * builder must never point the editor's grey arrays at another slice, so the
 * strokes must land on the current slice only and every working file must
 * match a run with no builds.
 *
 **/
void TestConcurrency::paintingDuringPreviewBuilds()
{
    QString error;
    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_paint_quiet"), &error), qPrintable(error));
    Harness::window()->preview3DAutoRenderChk->setChecked(false);
    QStringList quiet = runBrightenScript(false);
    quiet += dumpWorkingFiles(Harness::projectRoot());
    Harness::window()->preview3DAutoRenderChk->setChecked(true);

    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_paint_busy"), &error), qPrintable(error));
    QStringList busy = runBrightenScript(true);
    busy += dumpWorkingFiles(Harness::projectRoot());

    QCOMPARE(busy.count(), quiet.count());
    QStringList mismatches;
    for (int i = 0; i < busy.count(); i++)
    {
        if (busy.at(i) != quiet.at(i))
        {
            mismatches.append(busy.at(i).left(40));
        }
    }
    QVERIFY2(mismatches.isEmpty(), qPrintable(QStringLiteral("working files differ: ") + mismatches.join(QStringLiteral(", "))));
}

/**
 *
 * What the preview builder draws for every slice, in both render modes and
 * at two sampling steps, with masks on some slices and an unsaved stroke on
 * the current one. Run on the GUI thread so the result is deterministic.
 *
 **/
void TestConcurrency::previewWorkerSlices()
{
    QString error;
    QVERIFY2(concurrencyProject(QStringLiteral("concurrency_worker_slices"), &error), qPrintable(error));
    Harness::invokeWindowSlot("on_SegmentAdd_pressed");
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    const int maskedSlices[] = {2, 9};
    for (int slice : maskedSlices)
    {
        Harness::gotoSlice(slice);
        guiState().brush().mask(30, 30, 1);
    }
    Harness::gotoSlice(5);
    guiState().brush().mask(60, 40, 1); // not in the cache yet: the builder must use the in-memory snapshot
    QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));

    const ProjectGeometry geometry = requireProject()->geometry();
    const int fileCount = requireProject()->slices().fileCount;
    const int segmentCount = requireProject()->segmentCount();
    const PreviewWidget::RenderMode modes[] = {PreviewWidget::RenderMode::SegmentMode, PreviewWidget::RenderMode::OutputMode};
    const int steps[] = {1, 3};
    PixelBuffersLocker pixelsLocker(*requireProject());
    QList<QImage> greySnapshot;
    for (QImage *grey : requireProject()->greyArrays())
    {
        greySnapshot.append(grey != nullptr ? *grey : QImage());
    }
    QStringList lines;
    for (PreviewWidget::RenderMode mode : modes)
    {
        for (int step : steps)
        {
            PreviewBuilderWorker worker(ProjectManager::current(), 1, fileCount, segmentCount,
                                        geometry.fwidth, geometry.fheight, mode,
                                        requireProject()->currentFile(), requireProject()->masks(), greySnapshot,
                                        0, fileCount - 1, step, 1);
            QSignalSpy spy(&worker, &PreviewBuilderWorker::sliceReady);
            worker.process();
            QCOMPARE(spy.count(), fileCount);
            for (const QList<QVariant> &arguments : spy)
            {
                lines.append(QStringLiteral("Preview[mode %1, step %2][%3] = %4")
                             .arg(static_cast<int>(mode)).arg(step).arg(arguments.at(1).toInt())
                             .arg(shortHash(arguments.at(2).toByteArray())));
            }
        }
    }
    VERIFY_GOLDEN(QStringLiteral("concurrency_preview_worker_slices"), lines);
}

/**
 *
 * Changing slice saves the slice left behind, but the files are written in
 * the background: with every write slowed down to 200 ms, five slice changes
 * that each save a slice take far less than the 1 s the writes need.
 *
 **/
void TestConcurrency::sliceSavesDoNotWaitForTheDisk()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    writer.flush();
    writer.setWriteDelay(200);
    guiState().brush().resize(4, PaintBrush::Shape::Round, 0);

    QElapsedTimer timer;
    timer.start();
    for (int slice = 2; slice <= 6; slice++)
    {
        Harness::gotoSlice(slice);
        guiState().brush().lock(30, 30, 255);
        Harness::endStroke();
    }
    Harness::gotoSlice(7);
    const qint64 elapsed = timer.elapsed();
    const int pending = writer.pendingCount();

    writer.setWriteDelay(0);
    writer.flush();
    for (int slice = 2; slice <= 6; slice++)
    {
        Harness::gotoSlice(slice);
        guiState().brush().lock(30, 30, 0);
        Harness::endStroke();
    }
    Harness::gotoSlice(0);
    writer.flush();
    QCOMPARE(writer.failedWrites(), 0);

    QVERIFY2(pending > 0, "no slice write was still queued, so nothing ran in the background");
    QVERIFY2(elapsed < 600, qPrintable(QStringLiteral("five slice changes took %1 ms: they waited for the disk").arg(elapsed)));
}

/**
 *
 * A slice whose files are still queued, and which is no longer in the slice
 * cache (a one-slice cache, and with "Tune cache for rendering" the locks are
 * never cached), is read back from the queue, not from the stale files.
 *
 **/
void TestConcurrency::readsSeeQueuedSliceWrites()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    writer.flush();
    const int savedCacheMemory = appSettings().cacheMemoryMB();
    const bool savedRenderCache = appSettings().renderCache();
    appSettings().setCacheMemoryMB(0);
    appSettings().setRenderCache(true);
    clearSliceCache(*requireProject());
    writer.setWriteDelay(300);

    Harness::gotoSlice(3);
    requireProject()->setCurrentSegment(0);
    guiState().brush().resize(5, PaintBrush::Shape::Round, 0);
    guiState().brush().lock(40, 30, 255);
    guiState().brush().mask(40, 30, requireProject()->maxUsedMask());
    guiState().brush().brighten(40, 30, 0, 60);
    Harness::endStroke();
    const QString painted = Harness::currentSliceFingerprint();

    Harness::gotoSlice(4);          // queues slice 3's files; the cache now holds slice 4 only
    const int pendingAtRead = writer.pendingCount();
    Harness::gotoSlice(3);
    const QString readBack = Harness::currentSliceFingerprint();

    writer.setWriteDelay(0);
    writer.flush();
    Harness::gotoSlice(0);
    const QString onDisk = [&]
    {
        clearSliceCache(*requireProject());
        Harness::gotoSlice(3);
        return Harness::currentSliceFingerprint();
    }();
    appSettings().setCacheMemoryMB(savedCacheMemory);
    appSettings().setRenderCache(savedRenderCache);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(0);

    QVERIFY2(pendingAtRead > 0, "slice 3's files were already written, so this test checks nothing");
    QCOMPARE(readBack, painted);
    QCOMPARE(onDisk, painted);
}
