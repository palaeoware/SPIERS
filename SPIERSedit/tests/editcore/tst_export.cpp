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

#include "project/curve.h"
#include "app/guistate.h"
#include "gui/views/paintbrush.h"
#include "processing/curves.h"
#include "editcoretests.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/segment.h"
#include "statedump.h"
#include "testharness.h"

#include <QApplication>
#include <QFile>
#include <QTest>
#include <QTimer>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>

void TestExport::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("export");
    spec.slices = 12;
    spec.seed = 303;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    // Two segments and two masks so the export has more than one object to write.
    requireProject()->segments()[0]->linPercent[0] = 60;
    requireProject()->segments()[0]->linPercent[1] = 30;
    requireProject()->segments()[0]->linPercent[2] = 10;
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_maskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(10, PaintBrush::Shape::Square, 0);
    for (int slice = 3; slice < 8; slice++)
    {
        Harness::gotoSlice(slice);
        guiState().brush().mask(40, 40, 1);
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
    Harness::window()->actionUseOldExportingCode->setChecked(legacy);
    DialogResponder::instance()->answerNextFileDialog(path);
    Harness::invokeWindowSlot("on_actionOutputSPIERSview_triggered");
    Harness::processEvents();
    Harness::window()->actionUseOldExportingCode->setChecked(false);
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
    Harness::invokeWindowSlot("on_actionMeasureVolumes_triggered");
    Harness::processEvents();
    QStringList messages = DialogResponder::instance()->messages();
    QVERIFY2(!messages.isEmpty(), "Measure Volumes showed no result");
    for (QString &message : messages)
    {
        message.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    }
    VERIFY_GOLDEN(QStringLiteral("export_measure_volumes"), messages);
}

/**
 *
 * A closed, filled curve tied to a segment is drawn into each object's
 * output by both exporters (the current exporter does it from its worker
 * threads). Runs last: it adds a curve to the shared fixture.
 *
 **/
void TestExport::spvExportWithSegmentCurve()
{
    Harness::invokeWindowSlot("on_curveAdd_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);
    for (int slice = 2; slice < 9; slice++)
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{60, 15}, {95, 18}, {98, 50}, {70, 58}, {55, 40}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1] + slice);
            addNode(*requireProject());
        }
    }
    Harness::gotoSlice(0);
    Curve *curve = requireProject()->curves()[0];
    curve->closed = true;
    curve->filled = true;
    curve->segment = 1;
    requireProject()->setCurvesDirty(true);

    QFile current(exportTo(QStringLiteral("curve_current.spv"), false));
    QVERIFY(current.open(QIODevice::ReadOnly));
    QFile legacy(exportTo(QStringLiteral("curve_legacy.spv"), true));
    QVERIFY(legacy.open(QIODevice::ReadOnly));
    VERIFY_GOLDEN(QStringLiteral("export_spv_segment_curve"),
                  QStringList({QStringLiteral("current = ") + shortHash(current.readAll()), QStringLiteral("legacy = ") + shortHash(legacy.readAll())}));
}

/**
 *
 * The Output dock's settings (slice range, XY and Z downsampling, pixel
 * sensitivity, mirroring) at values other than their defaults: both SPV
 * exporters use them, and they are saved to and read back from the .spe.
 *
 **/
void TestExport::outputSettingsReachExportAndFile()
{
    MainWindow *window = Harness::window();
    const bool mirrored = window->outputSettingsPanel->checkMirror->isChecked();
    window->outputSettingsPanel->firstFile->setValue(3);
    window->outputSettingsPanel->lastFile->setValue(10);
    window->outputSettingsPanel->downsampleXY->setValue(2);
    window->outputSettingsPanel->downsampleZ->setValue(2);
    window->outputSettingsPanel->pixelSensitivity->setValue(2);
    window->outputSettingsPanel->checkMirror->setChecked(!mirrored);

    QStringList exported;
    for (bool legacy : {false, true})
    {
        QFile file(exportTo(legacy ? QStringLiteral("settings_legacy.spv") : QStringLiteral("settings_current.spv"), legacy));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(QStringLiteral("export did not write ") + file.fileName()));
        exported.append((legacy ? QStringLiteral("legacy = ") : QStringLiteral("current = ")) + shortHash(file.readAll()));
    }
    VERIFY_GOLDEN(QStringLiteral("export_output_settings"), exported);

    // Saved and read back
    Harness::saveProject();
    QString error;
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    Harness::fixRandomColours(); // the curve added by spvExportWithSegmentCurve has a random colour
    VERIFY_GOLDEN(QStringLiteral("export_output_settings_reopened_state"), dumpProjectState(Harness::projectRoot()));
    QCOMPARE(window->outputSettingsPanel->firstFile->value(), 3);
    QCOMPARE(window->outputSettingsPanel->lastFile->value(), 10);
    QCOMPARE(window->outputSettingsPanel->downsampleXY->value(), 2);
    QCOMPARE(window->outputSettingsPanel->downsampleZ->value(), 2);
    QCOMPARE(window->outputSettingsPanel->pixelSensitivity->value(), 2);
    QCOMPARE(window->outputSettingsPanel->checkMirror->isChecked(), !mirrored);

    window->outputSettingsPanel->firstFile->setValue(1);
    window->outputSettingsPanel->lastFile->setValue(requireProject()->slices().fileCount);
    window->outputSettingsPanel->downsampleXY->setValue(1);
    window->outputSettingsPanel->downsampleZ->setValue(1);
    window->outputSettingsPanel->pixelSensitivity->setValue(1);
    window->outputSettingsPanel->checkMirror->setChecked(mirrored);
}

/**
 *
 * Escape while either exporter runs stops it and deletes the part-written
 * file; the next export runs in full. The key press goes through the window
 * system, so it arrives only if the export lets user input through (before
 * the fix the legacy exporter held it back and wrote the whole file).
 *
 **/
void TestExport::spvExportStopsOnEscape()
{
    auto exportPressingEscape = [this](const QString &fileName, bool legacy, bool *pressed)
    {
        // Press Escape in the export dialog as soon as it is running, as the user does
        QTimer presser;
        presser.setInterval(0);
        connect(&presser, &QTimer::timeout, [&presser, pressed]
        {
            const QWidgetList widgets = QApplication::topLevelWidgets();
            for (QWidget *widget : widgets)
            {
                if (widget->inherits("ExportSPVDialog") && widget->isVisible() && widget->windowHandle())
                {
                    QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(widget->windowHandle(), QEvent::KeyPress, Qt::Key_Escape,
                                                                                                         Qt::NoModifier);
                    QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(widget->windowHandle(), QEvent::KeyRelease, Qt::Key_Escape,
                                                                                                         Qt::NoModifier);
                    *pressed = true;
                    presser.stop();
                    return;
                }
            }
        });
        presser.start();
        const QString path = exportTo(fileName, legacy);
        presser.stop();
        return path;
    };

    QStringList lines;
    bool pressed = false;
    const QString escaped = exportPressingEscape(QStringLiteral("escaped.spv"), false, &pressed);
    QVERIFY2(pressed, "the export dialog was never seen running, so Escape was not pressed");
    lines << QStringLiteral("Escaped export written = %1").arg(QFile::exists(escaped));

    const QString next = exportTo(QStringLiteral("after_escape.spv"), false);
    QFile nextFile(next);
    QVERIFY(nextFile.open(QIODevice::ReadOnly));
    QFile reference(exportTo(QStringLiteral("reference.spv"), false));
    QVERIFY(reference.open(QIODevice::ReadOnly));
    lines << QStringLiteral("Next export written = %1, same as a plain export = %2")
          .arg(QFile::exists(next)).arg(nextFile.readAll() == reference.readAll());

    pressed = false;
    const QString legacy = exportPressingEscape(QStringLiteral("escaped_legacy.spv"), true, &pressed);
    QVERIFY2(pressed, "the legacy export dialog was never seen running, so Escape was not pressed");
    lines << QStringLiteral("Escaped legacy export written = %1").arg(QFile::exists(legacy));
    lines << QStringLiteral("Next legacy export written = %1").arg(QFile::exists(exportTo(QStringLiteral("after_escape_legacy.spv"), true)));

    VERIFY_GOLDEN(QStringLiteral("export_spv_escape"), lines);
}
