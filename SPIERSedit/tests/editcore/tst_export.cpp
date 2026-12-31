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
#include "io/outputmodel.h"
#include "project/outputobject.h"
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
#include <QDataStream>
#include <QFile>
#include <QTest>
#include <QTimer>
#include <QWindow>
#include <QtEndian>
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

/**
 *
 * The voxels of each object of the .spv file @p path, slice after slice,
 * the pieces of a merged object joined as SPIERSview does. Empty if the
 * file is not laid out as expected.
 *
 **/
static QList<QByteArray> voxelsInSpv(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_4_4);
    in.setByteOrder(QDataStream::LittleEndian);
    double number;
    int version;
    int width;
    int height;
    int depth;
    int count;
    in >> number >> version >> number >> number >> number >> number >> width >> height >> depth >> count;
    in.skipRawData(402 * 5 + depth * 8);

    const int area = width * height;
    const int slices = depth - 2;
    QList<QByteArray> objects;
    for (int object = 0; object < count; object++)
    {
        QByteArray voxels(area * slices, '\0');
        int pieces;
        in >> pieces;
        if (in.status() != QDataStream::Ok || pieces % slices != 0) return {};
        for (int piece = 0; piece < pieces; piece++)
        {
            int size;
            in >> size;
            if (size == -1) continue;
            QByteArray compressed(size + 4, '\0');
            qToBigEndian(static_cast<quint32>(area), compressed.data());
            in.readRawData(compressed.data() + 4, size);
            if (version >= 1000) in.skipRawData((width / GRID_SCALE + 1) * (height / GRID_SCALE + 1)); // the legacy exporter writes no grids
            const QByteArray slice = qUncompress(compressed);
            if (slice.size() != area) return {};
            char *joined = voxels.data() + static_cast<qsizetype>(piece % slices) * area;
            for (int i = 0; i < area; i++) if (slice.at(i)) joined[i] = 1;
        }
        int triangles;
        in >> triangles;
        in.skipRawData(triangles * 48);
        objects.append(voxels);
    }
    return in.status() == QDataStream::Ok ? objects : QList<QByteArray>();
}

/**
 *
 * A group exported as one object holds the voxels of all its members, the
 * same from both exporters, whatever the downsampling. Until 2027 the current
 * exporter wrote the second member past the end of the slice.
 *
 **/
void TestExport::mergedGroupHoldsEveryMember()
{
    const ProjectPtr project = requireProject();
    const QList<OutputObject *> before = project->takeOutputObjects();
    const int countBefore = project->outputObjectsCount();

    // A group of two objects, one for each mask, and the same two on their own
    OutputObject *group = new OutputObject(*project, QStringLiteral("group"));
    group->isGroup = true;
    group->merge = true;
    project->addOutputObject(group);
    for (int parent : {0, -1})
    {
        for (int mask : {0, 1})
        {
            OutputObject *member = new OutputObject(*project, QStringLiteral("mask %1").arg(mask));
            member->componentMasks = {mask};
            member->componentSegments = {0};
            member->parent = parent;
            project->addOutputObject(member);
        }
    }
    project->setOutputObjectsCount(static_cast<int>(project->outputObjects().count()));

    QStringList problems;
    for (int downsample : {1, 2})
    {
        project->updateOutputSettings([downsample](ProjectOutputSettings &settings)
        {
            settings.xyDownsample = downsample;
            settings.zDownsample = downsample;
        });
        project->resetFilesDirty();
        const QList<QByteArray> current = voxelsInSpv(exportTo(QStringLiteral("merged_current.spv"), false));
        const QList<QByteArray> legacy = voxelsInSpv(exportTo(QStringLiteral("merged_legacy.spv"), true));
        QCOMPARE(current.count(), 3);
        QCOMPARE(legacy.count(), 3);
        for (int object : {0, 1, 2})
        {
            if (current.at(object).count('\1') > 0 && current.at(object) == legacy.at(object)) continue;
            problems << QStringLiteral("object %1, downsampled by %2: %3 voxels, not %4").arg(object).arg(downsample)
                     .arg(current.at(object).count('\1')).arg(legacy.at(object).count('\1'));
        }
    }

    project->updateOutputSettings([](ProjectOutputSettings &settings)
    {
        settings.xyDownsample = 1;
        settings.zDownsample = 1;
    });
    qDeleteAll(project->takeOutputObjects());
    for (OutputObject *object : before) project->addOutputObject(object);
    project->setOutputObjectsCount(countBefore);
    project->resetFilesDirty();
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * Replaces the output objects with one for each of @p masks (all with the
 * first segment) while it exists, and exports them.
 *
 **/
class ObjectsForMasks
{
public:
    explicit ObjectsForMasks(const QList<int> &masks)
        : m_project(requireProject()), m_before(m_project->takeOutputObjects()), m_countBefore(m_project->outputObjectsCount())
    {
        for (int mask : masks)
        {
            OutputObject *object = new OutputObject(*m_project, QStringLiteral("mask %1").arg(mask));
            object->componentMasks = {mask};
            object->componentSegments = {0};
            m_project->addOutputObject(object);
        }
        m_project->setOutputObjectsCount(static_cast<int>(masks.count()));
        m_project->resetFilesDirty();
    }

    ~ObjectsForMasks()
    {
        qDeleteAll(m_project->takeOutputObjects());
        for (OutputObject *object : m_before) m_project->addOutputObject(object);
        m_project->setOutputObjectsCount(m_countBefore);
        m_project->resetFilesDirty();
    }

private:
    ProjectPtr m_project;
    QList<OutputObject *> m_before;
    int m_countBefore;
};

/// A slice painted over since the last export is blank in the next one. Until 2027 it kept its old voxels.
void TestExport::emptiedSliceIsNotExportedAgain()
{
    const ObjectsForMasks objects({1});
    const QList<QByteArray> before = voxelsInSpv(exportTo(QStringLiteral("emptied_before.spv"), false));
    QCOMPARE(before.count(), 1);
    QVERIFY(before.first().count('\1') > 0);

    guiState().brush().resize(200, PaintBrush::Shape::Square, 0);
    for (int slice = 3; slice < 8; slice++)
    {
        Harness::gotoSlice(slice);
        guiState().brush().mask(48, 37, 0);
        Harness::endStroke();
    }
    Harness::gotoSlice(0);
    const QList<QByteArray> emptied = voxelsInSpv(exportTo(QStringLiteral("emptied.spv"), false));

    // As it was for the other tests
    guiState().brush().resize(10, PaintBrush::Shape::Square, 0);
    for (int slice = 3; slice < 8; slice++)
    {
        Harness::gotoSlice(slice);
        guiState().brush().mask(40, 40, 1);
        Harness::endStroke();
    }
    Harness::gotoSlice(0);
    QCOMPARE(emptied.count(), 1);
    QCOMPARE(emptied.first().count('\1'), 0);
}

/// An object hidden during an export is worked out when it is shown again. Until 2027 it kept slices from before.
void TestExport::hiddenObjectIsExportedAsItIsNow()
{
    const ObjectsForMasks objects({0, 1});
    const ProjectPtr project = requireProject();
    exportTo(QStringLiteral("hidden_before.spv"), false);

    project->outputObjects().at(1)->show = false;
    Harness::gotoSlice(5);
    guiState().brush().mask(60, 20, 1);
    Harness::endStroke();
    Harness::gotoSlice(0);
    QCOMPARE(voxelsInSpv(exportTo(QStringLiteral("hidden.spv"), false)).count(), 1);

    project->outputObjects().at(1)->show = true;
    const QList<QByteArray> shown = voxelsInSpv(exportTo(QStringLiteral("shown.spv"), false));
    project->resetFilesDirty();
    const QList<QByteArray> fresh = voxelsInSpv(exportTo(QStringLiteral("shown_fresh.spv"), false));
    QCOMPARE(shown.count(), 2);
    QVERIFY(shown == fresh);
}

/// A merged group with nothing visible in it is no object. Until 2027 the file counted it but did not hold it.
void TestExport::emptyMergedGroupIsLeftOut()
{
    const ObjectsForMasks objects({0, 1});
    const ProjectPtr project = requireProject();
    OutputObject *group = new OutputObject(*project, QStringLiteral("empty group"));
    group->isGroup = true;
    group->merge = true;
    project->addOutputObject(group);
    project->setOutputObjectsCount(3);
    QCOMPARE(voxelsInSpv(exportTo(QStringLiteral("empty_group.spv"), false)).count(), 2);
}

/// Slices kept from the last export are not used again for an object made of other members, or for other settings
void TestExport::keptSlicesFitWhatTheObjectIsMadeOf()
{
    const ObjectsForMasks objects({0, 1});
    const ProjectPtr project = requireProject();
    OutputObject *group = new OutputObject(*project, QStringLiteral("group"));
    group->isGroup = true;
    group->merge = true;
    project->addOutputObject(group);
    project->setOutputObjectsCount(3);
    for (int i : {0, 1}) project->outputObjects().at(i)->parent = 2;
    const auto exported = [this] { return voxelsInSpv(exportTo(QStringLiteral("members.spv"), false)); };

    const QList<QByteArray> both = exported();
    QCOMPARE(both.count(), 1);
    project->outputObjects().at(1)->show = false;
    const QList<QByteArray> one = exported();
    project->outputObjects().at(1)->show = true;
    const QList<QByteArray> again = exported();
    project->updateOutputSettings([](ProjectOutputSettings &settings) { settings.xyDownsample = 2; });
    const QList<QByteArray> smaller = exported();
    project->resetFilesDirty();
    const QList<QByteArray> smallerFresh = exported();
    project->updateOutputSettings([](ProjectOutputSettings &settings) { settings.xyDownsample = 1; });

    QCOMPARE(one.count(), 1);
    QVERIFY(one.first().count('\1') > 0);
    QVERIFY(one.first().count('\1') < both.first().count('\1'));
    QVERIFY(again == both);
    QVERIFY(!smaller.isEmpty() && smaller == smallerFresh);
}

/// An object that fills its slices loses their outermost pixels, so that its surface is closed, and no others. Until 2027 the
/// last row but one went instead of the last, from both exporters.
void TestExport::everyEdgeIsBlankAndNothingElse()
{
    const ProjectPtr project = requireProject();
    Harness::gotoSlice(5);
    QList<QImage> before;
    {
        const PixelBuffersLocker locker(*project);
        for (QImage *image : project->greyArrays().mid(0, project->segmentCount())) before.append(image->copy());
        for (int segment = 0; segment < project->segmentCount(); segment++) project->greyArrays().at(segment)->fill(segment == 0 ? 255 : 0);
    }
    for (int segment = 0; segment < project->segmentCount(); segment++) project->segments().at(segment)->dirty = true;
    Harness::gotoSlice(0);

    QStringList problems;
    {
        const ObjectsForMasks objects({0, 1}); // the painted square is under mask 1
        const int width = project->geometry().fwidth;
        const int height = project->geometry().fheight;
        for (bool isLegacy : {false, true})
        {
            project->resetFilesDirty();
            const QList<QByteArray> voxels = voxelsInSpv(exportTo(QStringLiteral("edges.spv"), isLegacy));
            QCOMPARE(voxels.count(), 2);
            const int start = OutputModel::fromProject(*project).outputSlicesUsing(5).constFirst() * width * height; // it may be mirrored
            int wrong = 0;
            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    const bool isEdge = x == 0 || y == 0 || x == width - 1 || y == height - 1;
                    const bool isFilled = voxels.at(0).at(start + y * width + x) || voxels.at(1).at(start + y * width + x);
                    if (isFilled == isEdge) wrong++;
                }
            }
            if (wrong > 0) problems << QStringLiteral("%1 exporter: %2 pixels wrong").arg(isLegacy ? QStringLiteral("legacy") : QStringLiteral("current")).arg(wrong);
        }
    }

    // As it was for the other tests
    Harness::gotoSlice(5);
    {
        const PixelBuffersLocker locker(*project);
        for (int segment = 0; segment < project->segmentCount(); segment++) *project->greyArrays().at(segment) = before.at(segment);
    }
    for (int segment = 0; segment < project->segmentCount(); segment++) project->segments().at(segment)->dirty = true;
    Harness::gotoSlice(0);
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}
