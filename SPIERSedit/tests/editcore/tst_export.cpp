/**
 * @file
 * Source: SPIERSview export and volume measurement characterisation tests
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
#include "globals.h"
#include "mainwindow.h"
#include "statedump.h"
#include "testharness.h"

#include <QFile>
#include <QTest>

void TestExport::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("export");
    spec.slices = 12;
    spec.seed = 303;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    // Two segments and two masks so the export has more than one object to write.
    requireProject()->segments()[0]->LinPercent[0] = 60;
    requireProject()->segments()[0]->LinPercent[1] = 30;
    requireProject()->segments()[0]->LinPercent[2] = 10;
    Harness::pressGenerate(0);
    QMetaObject::invokeMethod(Harness::window(), "on_MaskAdd_pressed", Qt::DirectConnection);
    Harness::fixRandomColours();
    SelectedMask = 1;
    Brush.resize(10, 0, 0);
    for (int slice = 3; slice < 8; slice++)
    {
        Harness::gotoSlice(slice);
        Brush.mask(40, 40, 1);
    }
    Harness::gotoSlice(0);
    m_root = Harness::projectRoot();
    DialogResponder::instance()->reset();
}

void TestExport::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

QString TestExport::exportTo(const QString &fileName, bool legacy)
{
    const QString path = m_root + QLatin1Char('/') + fileName;
    QFile::remove(path);
    Harness::window()->actionUse_Old_Exporting_Code->setChecked(legacy);
    DialogResponder::instance()->answerNextFileDialog(path);
    QMetaObject::invokeMethod(Harness::window(), "on_actionOutput_SPIERSview_triggered", Qt::DirectConnection);
    Harness::processEvents();
    Harness::window()->actionUse_Old_Exporting_Code->setChecked(false);
    return path;
}

void TestExport::spvExportIsRepeatable()
{
    const QString first = exportTo(QStringLiteral("repeat_a.spv"), false);
    const QString second = exportTo(QStringLiteral("repeat_b.spv"), false);
    QFile firstFile(first);
    QFile secondFile(second);
    QVERIFY2(firstFile.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("export did not write ") + first));
    QVERIFY2(secondFile.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("export did not write ") + second));
    QCOMPARE(shortHash(secondFile.readAll()), shortHash(firstFile.readAll()));
}

void TestExport::spvExportMatchesGolden()
{
    QFile file(exportTo(QStringLiteral("current.spv"), false));
    QVERIFY(file.open(QIODevice::ReadOnly));
    VERIFY_GOLDEN(QStringLiteral("export_spv_current"), QStringList{shortHash(file.readAll())});
}

void TestExport::legacySpvExportMatchesGolden()
{
    QFile file(exportTo(QStringLiteral("legacy.spv"), true));
    QVERIFY(file.open(QIODevice::ReadOnly));
    VERIFY_GOLDEN(QStringLiteral("export_spv_legacy"), QStringList{shortHash(file.readAll())});
}

void TestExport::measureVolumes()
{
    DialogResponder::instance()->reset();
    QMetaObject::invokeMethod(Harness::window(), "on_actionMeasure_Volumes_triggered", Qt::DirectConnection);
    Harness::processEvents();
    QStringList messages = DialogResponder::instance()->messages();
    QVERIFY2(!messages.isEmpty(), "Measure Volumes showed no result");
    for (QString &message : messages)
    {
        message.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    }
    VERIFY_GOLDEN(QStringLiteral("export_measure_volumes"), messages);
}
