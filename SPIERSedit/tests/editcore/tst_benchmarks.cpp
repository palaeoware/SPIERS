/**
 * @file
 * Source: Timings of SPIERSedit hot paths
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

#include "editcoretests.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "testharness.h"

#include <QFile>
#include <QTest>

extern QImage generateThresh(Project &project);

/**
 *
 * A larger stack than the other suites (256 x 256 x 40) so timings are
 * measurable. Compare results before and after a change on the same machine,
 * e.g. with "-o before.xml,xml".
 *
 **/
void TestBenchmarks::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("benchmark");
    spec.width = 256;
    spec.height = 256;
    spec.slices = 40;
    spec.seed = 505;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::window()->preview3DAutoRenderChk->setChecked(false);
    Harness::waitForPreviewIdle(60000);
    Harness::pressGenerate(0);
}

void TestBenchmarks::sliceNavigation()
{
    int step = 0;
    QBENCHMARK
    {
        Harness::gotoSlice((step++ * 7) % requireProject()->slices().fileCount);
    }
}

void TestBenchmarks::linearGenerationAllSlices()
{
    QBENCHMARK
    {
        Harness::pressGenerate(0);
    }
}

void TestBenchmarks::displayComposite()
{
    QBENCHMARK
    {
        generateThresh(*requireProject());
    }
}

void TestBenchmarks::spvExport()
{
    const QString path = Harness::projectRoot() + QStringLiteral("/benchmark.spv");
    QBENCHMARK
    {
        QFile::remove(path);
        DialogResponder::instance()->answerNextFileDialog(path);
        Harness::invokeWindowSlot("on_actionOutput_SPIERSview_triggered");
    }
}
