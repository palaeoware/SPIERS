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

#include "brush.h"
#include "editcoretests.h"
#include "fileio.h"
#include "globals.h"
#include "mainwindow.h"
#include "previewwidget.h"
#include "statedump.h"
#include "testharness.h"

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
    QMetaObject::invokeMethod(Harness::window(), "on_MaskAdd_pressed", Qt::DirectConnection);
    Harness::fixRandomColours();
    SelectedMask = 1;
    Brush.resize(6, 0, 0);
    for (int step = 0; step < 24; step++)
    {
        if (withPreviewBuilds && step % 4 == 0)
        {
            Harness::window()->previewWidget3D->forceRebuild();
        }
        Harness::gotoSlice((step * 5) % requireProject()->slices().fileCount);
        Brush.mask(10 + step * 3, 20 + step, 1);
        Brush.lock(70 - step, 40, step % 2 == 0 ? 255 : 0);
        QCoreApplication::processEvents();
    }
    Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS);
    WriteAllData(requireProject()->currentFile());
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
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

/**
 *
 * The preview builder loads every slice into the shared GA and mask buffers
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
 * one is still running. The build thread reads FileCount, fwidth, GA and
 * Segments; the new project must come up exactly as it does with nothing
 * running.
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
        QMetaObject::invokeMethod(Harness::window(), "on_SegmentAdd_pressed", Qt::DirectConnection);
        QMetaObject::invokeMethod(Harness::window(), "on_SegmentAdd_pressed", Qt::DirectConnection);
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
            segments.at(i)->widgetitem->setSelected(i == 2);
        }
        QMetaObject::invokeMethod(Harness::window(), "on_SegmentDelete_pressed", Qt::DirectConnection);
        QVERIFY(Harness::waitForPreviewIdle(PREVIEW_TIMEOUT_MS));
        QCOMPARE(requireProject()->segmentCount(), 2);
        QCOMPARE(requireProject()->segments().count(), 2);
        QCOMPARE(requireProject()->greyArrays().count(), 2);
    }
}
