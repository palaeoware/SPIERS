/**
 * @file
 * Source: The .spe file: what is written, and what is read back from whole, cut short and older files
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

#include "app/globals.h"
#include "editcoretests.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/panels/generationpanel.h"
#include "io/fileio.h"
#include "io/spe/speformat.h"
#include "ml/mlfeaturepresets.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/pointlist.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "statedump.h"
#include "testharness.h"

#include <QAction>
#include <QBuffer>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSpinBox>
#include <QTest>
#include <QTimeZone>

namespace {

/// @p value as the .spe writes it (QDataStream, Qt 4.3 format, little endian)
template <typename T>
QByteArray speEncoded(const T &value)
{
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_4_3);
    out.setByteOrder(QDataStream::LittleEndian);
    out << value;
    return bytes;
}

/// The bytes of the saved .spe file
QByteArray savedSpeBytes()
{
    QFile file(Harness::settingsFile());
    if (!file.open(QIODevice::ReadOnly))
    {
        return QByteArray();
    }
    return file.readAll();
}

/**
 *
 * @p bytes with what depends on the machine replaced by fixed markers: the
 * slice file paths (absolute) and the window layout (screen sizes).
 *
 **/
QByteArray machineIndependent(QByteArray bytes)
{
    const QStringList files = requireProject()->slices().fullFiles;
    for (int i = 0; i < files.count(); i++)
    {
        bytes.replace(speEncoded(files.at(i)), speEncoded(QStringLiteral("<slice %1>").arg(i)));
    }
    bytes.replace(speEncoded(requireProject()->windowLayout()), speEncoded(QByteArray("<layout>")));
    return bytes;
}

/// @p bytes as hex, 32 bytes a line, each line led by its offset
QStringList hexLines(const QByteArray &bytes)
{
    QStringList lines;
    for (int offset = 0; offset < bytes.size(); offset += 32)
    {
        lines << QStringLiteral("%1: %2").arg(offset, 6, 10, QLatin1Char('0')).arg(QString::fromLatin1(bytes.mid(offset, 32).toHex(' ')));
    }
    return lines;
}

/// Where the tail starts: the first field after the window layout and the seven panel flags, all fields from there on are optional
int tailStart(const QByteArray &bytes)
{
    const QByteArray layout = speEncoded(requireProject()->windowLayout());
    const int at = bytes.indexOf(layout);
    return at < 0 ? -1 : at + layout.size() + 7;
}

/// Everything the .spe reads into the project, as lines (paths relative to @p projectRoot)
QStringList readState(const QString &projectRoot)
{
    QStringList lines = dumpPersistentSettings(projectRoot);
    const ProjectMLSettings ml = requireProject()->mlSettings();
    const auto text = [](const auto &value)
    {
        return value ? QString::number(*value) : QStringLiteral("unset");
    };
    lines << QStringLiteral("MLSettings = %1 %2 %3 %4 %5").arg(text(ml.incrementalSampling), text(ml.samplePercent), text(ml.treeDepth), text(ml.treeCount), text(ml.minSampleCount));
    // Whether a layout was read: its bytes follow the window, which earlier tests move about
    lines << QStringLiteral("WindowLayout = ") + (requireProject()->windowLayout().isEmpty() ? QStringLiteral("none") : QStringLiteral("read"));
    lines << QStringLiteral("MLFeatureList = ") + shortHash(requireProject()->mlFeatureList());
    lines << QStringLiteral("Stretches = %1, Files = %2").arg(requireProject()->slices().stretches.count()).arg(requireProject()->slices().files.count());
    for (QString &line : lines)
    {
        line.replace(QLatin1Char('\n'), QStringLiteral("\\n")); // notes hold line breaks: one line each in the golden file
    }
    return lines;
}

/**
 *
 * Reads @p bytes as the project's .spe @p speFile (its own path, so the
 * slice files are found beside it; the caller writes the whole file back),
 * over a project reset to the defaults of a new one: what the file does not
 * reach shows as a default.
 *
 **/
void readSpeBytes(const QString &speFile, const QByteArray &bytes)
{
    QFile file(speFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(bytes);
        file.close();
    }
    applyDefaultSettings(*requireProject());
    requireProject()->setMlSettings(ProjectMLSettings());
    requireProject()->setMlFeatureList(QByteArray());
    requireProject()->setWindowLayout(QByteArray());
    requireProject()->setFullSettingsFileName(speFile);
    readProjectFile(*requireProject());
}

/// Writes @p bytes back to @p speFile
void restoreSpeFile(const QString &speFile, const QByteArray &bytes)
{
    QFile file(speFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(bytes);
    }
}

/// Points for one curve slice: @p count nodes around (@p x, @p y)
void setCurvePoints(PointList *points, int count, double x, double y, bool fixed)
{
    points->x.clear();
    points->y.clear();
    for (int node = 0; node < count; node++)
    {
        points->x.append(x + 3.25 * node);
        points->y.append(y - 1.5 * node);
    }
    points->count = count;
    points->fixed = fixed ? QByteArray(count, char(1)) : QByteArray();
}

}

/**
 *
 * A project with something in every part of the .spe: segments, masks,
 * curves (one interpolated automatically), output objects in a group, notes,
 * z sampling and stretches, and none of the settings at their defaults.
 *
 **/
void TestSpeFile::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("spefile");
    spec.slices = 9;
    spec.seed = 404;
    spec.notes = QStringLiteral("File notes\nline two");
    spec.zSparsity = 2;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    // File > New dates its checks now: a fixed date keeps the pinned bytes the same on every run
    QList<ProjectHealthCheck> checks = requireProject()->healthChecks();
    QVERIFY(!checks.isEmpty());
    for (ProjectHealthCheck &check : checks)
    {
        check.when = QDateTime(QDate(2027, 1, 1), QTime(12, 0), QTimeZone::UTC);
    }
    requireProject()->setHealthChecks(checks);

    Harness::invokeWindowSlot("on_segmentAdd_pressed");
    Harness::invokeWindowSlot("on_segmentAdd_pressed");
    Harness::invokeWindowSlot("on_maskAdd_pressed");
    Harness::invokeWindowSlot("on_maskAdd_pressed");
    Harness::fixRandomColours();
    const QList<Segment *> segments = requireProject()->segments();
    QCOMPARE(segments.count(), 3);
    for (int i = 0; i < segments.count(); i++)
    {
        Segment *segment = segments.at(i);
        segment->name = QStringLiteral("Segment %1").arg(i);
        segment->colour[0] = 10 + i;
        segment->colour[1] = 100 + i;
        segment->colour[2] = 200 + i;
        segment->linPercent[0] = 20 + i;
        segment->linPercent[1] = 30 + i;
        segment->linPercent[2] = 50 - 2 * i;
        segment->linGlobal = 40 + i;
        segment->linInvert = i == 1;
        segment->rangeBase = 10 * i;
        segment->rangeTop = 100 + 10 * i;
        segment->polyOrder = 2 + i;
        segment->polyRedConsts[3] = 0.125 * (i + 1);
        segment->listOrder = 2 - i;
        segment->locked = i == 2;
        segment->activated = i != 1;
    }
    const QList<Mask *> masks = requireProject()->maskSettings();
    QCOMPARE(masks.count(), 3);
    for (int i = 0; i < masks.count(); i++)
    {
        Mask *mask = masks.at(i);
        mask->name = QStringLiteral("Mask %1").arg(i);
        mask->foreColour[0] = 50 + i;
        mask->foreColour[1] = 60 + i;
        mask->foreColour[2] = 70 + i;
        mask->backColour[0] = 150 + i;
        mask->backColour[1] = 160 + i;
        mask->backColour[2] = 170 + i;
        mask->show = i != 2;
        mask->write = i != 1;
        mask->contrast = i == 1;
        mask->lock = i == 2;
        mask->listOrder = 2 - i;
    }

    // Two curves: the first drawn on slices 1 to 3 and interpolated automatically, the second on one slice
    Curve *outline = new Curve(*requireProject(), QStringLiteral("Outline"));
    requireProject()->addCurve(outline);
    Curve *mark = new Curve(*requireProject(), QStringLiteral("Mark"));
    requireProject()->addCurve(mark);
    requireProject()->setCurveCount(2);
    for (Curve *curve : {outline, mark})
    {
        curve->colour[0] = 11;
        curve->colour[1] = 22;
        curve->colour[2] = curve == outline ? 33 : 44;
    }
    outline->closed = true;
    outline->filled = true;
    outline->segment = 1;
    for (int slice = 1; slice <= 3; slice++)
    {
        setCurvePoints(outline->splinePoints[slice], 4, 20.0 + slice, 30.0, true);
    }
    outline->automaticallyInterpolated = true;
    outline->automaticStartSlice = 1;
    outline->automaticEndSlice = 3;
    setCurvePoints(mark->splinePoints[5], 3, 50.5, 12.75, false);

    // A group holding two objects, and one more beside it
    const auto addObject = [](const QString &name, int parent, bool isGroup)
    {
        OutputObject *object = new OutputObject(*requireProject(), name);
        object->resample = 50 + requireProject()->outputObjects().count();
        object->colour[0] = 1;
        object->colour[1] = 2;
        object->colour[2] = 3 + requireProject()->outputObjects().count();
        object->isGroup = isGroup;
        object->parent = parent;
        object->listOrder = requireProject()->outputObjects().count();
        requireProject()->addOutputObject(object);
        requireProject()->setOutputObjectsCount(static_cast<int>(requireProject()->outputObjects().count()));
        return object;
    };
    const int group = static_cast<int>(requireProject()->outputObjects().count()); // a new project has objects already
    addObject(QStringLiteral("Group"), -1, true);
    OutputObject *body = addObject(QStringLiteral("Body"), group, false);
    body->componentMasks = {0, 2};
    body->componentSegments = {1};
    body->key = 'B';
    body->merge = true;
    OutputObject *rim = addObject(QStringLiteral("Rim"), group, false);
    rim->componentSegments = {0, 2};
    rim->curveComponents = {0};
    rim->show = false;
    OutputObject *loose = addObject(QStringLiteral("Loose"), -1, false);
    loose->componentMasks = {1};

    requireProject()->setNotes(QStringLiteral("Project notes\nsecond line"));
    requireProject()->setPixPerMM(2.5);
    requireProject()->setSlicePerMM(0.75);
    requireProject()->setSelectedMask(2);
    requireProject()->setSelectedRightMask(1);
    requireProject()->setSelectedCurve(1);
    requireProject()->setCurrentSegment(2);
    requireProject()->setCurrentRightSegment(1);
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.zoom = 1.5;
        display.transparency = 77;
        display.lastTransparency = 66;
        display.contrastMin = 5;
        display.contrastMax = 250;
        display.skewDown = 0.5;
        display.skewLeft = -0.25;
        display.showSlicePosition = true;
        display.yaw = 15;
        display.pitch = -20;
        display.roll = 25;
    });
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brush)
    {
        brush.size = 7;
        brush.sizeY = 3;
        brush.sizeZ = 2;
        brush.threeD = true;
        brush.square = false;
        brush.brightenUp = 9;
        brush.brightenDown = 4;
        brush.segmentAppliesMasks = true;
        brush.segmentAppliesLocks = true;
    });
    requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
    {
        options.curveMarkersAsCrosses = true;
        options.curveShapeLocked = true;
        options.masksMoveBack = true;
        options.masksMoveForward = true;
    });
    requireProject()->updateGenerationSettings([](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = true;
        generation.rangeHardFill = true;
        generation.rangeSelectedOnly = true;
        generation.lceBoost = 12;
        generation.lceRadius = 5;
        generation.lceAdjust = 3;
        generation.radialCentreX = 41;
        generation.radialCentreY = 33;
        generation.radialRadius = 17;
        generation.radialAdjust = 6;
        generation.gradientDensity = 4;
        generation.gradientMaxDist = 30;
        generation.gradientMaxDistValue = 20;
        generation.gradientMinDist = 6;
        generation.gradientMinDistValue = 2;
    });
    requireProject()->updatePanelSettings([](ProjectPanelSettings &panels)
    {
        panels.showHistogram = true;
        panels.histogramSelectedOnly = true;
        panels.showInfo = true;
        panels.show3DPreview = false;
    });
    ProjectOutputSettings output = requireProject()->outputSettings();
    output.firstOutputFile = 1;
    output.lastOutputFile = 3;
    output.mirroring = true;
    output.pixelSensitivity = 3;
    output.xyDownsample = 2;
    requireProject()->setOutputSettings(output);
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        for (int i = 0; i < slices.fullStretches.count(); i++)
        {
            slices.fullStretches[i] = 1.0 + 0.5 * i;
        }
    });

    window->actionIncrementalSampling->setChecked(true);
    window->generationPanel->spinBoxMLSampling->setValue(40);
    window->generationPanel->spinBoxMLDepth->setValue(12);
    window->generationPanel->spinBoxMLTrees->setValue(70);
    window->generationPanel->spinBoxMinSampleCount->setValue(5);
    window->applyMLPreset(MLFeaturePresets::Preset::CT_Simple);
    Harness::saveProject();
}

/**
 *
 * The bytes the .spe writer produces for a project with something in every
 * part of the file, apart from what depends on the machine (slice paths,
 * window layout).
 *
 **/
void TestSpeFile::writtenFileIsPinned()
{
    const QByteArray bytes = savedSpeBytes();
    QVERIFY(!bytes.isEmpty());
    QVERIFY2(tailStart(bytes) > 0, "the window layout was not found in the file");
    VERIFY_GOLDEN(QStringLiteral("spefile_written"), hexLines(machineIndependent(bytes)));
}

/**
 *
 * The file cut short at every byte of its optional tail, as an older
 * SPIERSedit wrote it (or a damaged file): what is read over a project with
 * the defaults of a new one. Each line is a range of lengths (bytes past the
 * start of the tail) that read the same state, with that state's hash; the
 * whole file's state is the last line, written out in full.
 *
 **/
void TestSpeFile::fileCutShortKeepsWhatItReached()
{
    const QByteArray bytes = savedSpeBytes();
    const QString speFile = Harness::settingsFile();
    const QString projectRoot = Harness::projectRoot();
    const int start = tailStart(bytes);
    QVERIFY(start > 0);

    QStringList lines;
    QString previousHash;
    int rangeStart = 0;
    QStringList fullState;
    for (int length = start; length <= bytes.size(); length++)
    {
        readSpeBytes(speFile, bytes.left(length));
        const QStringList state = readState(projectRoot);
        const QString hash = shortHash(state.join(QLatin1Char('\n')).toUtf8());
        if (hash != previousHash && !previousHash.isEmpty())
        {
            lines << QStringLiteral("%1-%2: %3").arg(rangeStart).arg(length - 1 - start).arg(previousHash);
            rangeStart = length - start;
        }
        previousHash = hash;
        fullState = state;
    }
    lines << QStringLiteral("%1-%2: %3").arg(rangeStart).arg(bytes.size() - start).arg(previousHash);
    lines << fullState;

    restoreSpeFile(speFile, bytes);
    QString error;
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("spefile_cut_short"), lines);
}

/**
 *
 * The same bytes with an older version number: version 2 or older turns a
 * zoom saved as 0.1 into 1, and only version 4 or newer reads the automatic
 * curve interpolation.
 *
 **/
void TestSpeFile::olderVersionNumbersReadTheSameBytes()
{
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.zoom = 0.1;
    });
    Harness::saveProject();
    QByteArray bytes = savedSpeBytes();
    const QByteArray saved = bytes;
    const QString speFile = Harness::settingsFile();
    const int versionAt = speEncoded(QStringLiteral("SPIERSedit settings file")).size();
    QCOMPARE(bytes.mid(versionAt, 4), speEncoded(static_cast<int>(SPEFILEVERSION)));

    QStringList lines;
    for (int version = 1; version <= SPEFILEVERSION; version++)
    {
        bytes.replace(versionAt, 4, speEncoded(version));
        readSpeBytes(speFile, bytes);
        const Curve *outline = requireProject()->curves().at(0);
        lines << QStringLiteral("version %1: zoom %2, automatic %3 %4-%5, fixed %6")
              .arg(version).arg(requireProject()->displaySettings().zoom).arg(outline->automaticallyInterpolated)
              .arg(outline->automaticStartSlice).arg(outline->automaticEndSlice).arg(shortHash(outline->splinePoints[2]->fixed));
    }

    restoreSpeFile(speFile, saved);
    QString error;
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("spefile_versions"), lines);
}

/**
 *
 * A file from a later SPIERSedit, with a chunk area holding two chunks this
 * build does not know: one marked safe to copy, one not. Read and saved,
 * the file keeps the first, unchanged, and drops the second; everything
 * before the chunk area is written as before. (Read with readProjectFile():
 * File > Open would first save the open project over the file.)
 *
 **/
void TestSpeFile::unknownChunksSafeToCopyAreSavedAgain()
{
    Harness::saveProject();
    const QByteArray saved = savedSpeBytes();
    const QString speFile = Harness::settingsFile();
    const QByteArray keptChunk = speEncoded(static_cast<quint32>(SPE_CHUNK_COPY_SAFE | 0x1234)) + speEncoded(quint32(4)) + QByteArray("keep");
    const QByteArray droppedChunk = speEncoded(quint32(0x1235)) + speEncoded(quint32(3)) + QByteArray("abc");
    // The project's file has a chunk area already (its dataset checks): the chunks go on after them
    QVERIFY(!requireProject()->healthChecks().isEmpty());
    readSpeBytes(speFile, saved + droppedChunk + keptChunk);
    QCOMPARE(requireProject()->keptSpeChunks().size(), 1);
    writeProjectFile(*requireProject());
    const QByteArray resaved = savedSpeBytes();
    QVERIFY(resaved.endsWith(keptChunk));
    QCOMPARE(machineIndependent(resaved.left(resaved.size() - keptChunk.size())), machineIndependent(saved));

    readSpeBytes(speFile, saved);
    QVERIFY(requireProject()->keptSpeChunks().isEmpty());
    restoreSpeFile(speFile, saved);
    QString error;
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
}
