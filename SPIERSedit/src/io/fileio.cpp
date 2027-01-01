/**
 * @file
 * Source: FileIO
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

#include "app/logging.h"
#include "project/curve.h"
#include "io/fileio.h"
#include "app/failurereport.h"
#include "app/appsettings.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/mask.h"
#include "ml/mlinterface.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "io/spe/speformat.h"
#include "io/spe/speproject.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include "undo/undo.h"
#include <QFile>
#include <QString>
#include <QDateTime>
#include <QThread>

#include <optional>

static std::function<QByteArray()> s_mlFeaturesForSaving;                    /// See setMlFeaturesForSaving()
static std::function<void()> s_settingsWriteHandler;                         /// See setSettingsWriteHandler()

void setSettingsWriteHandler(const std::function<void()> &handler)
{
    s_settingsWriteHandler = handler;
}

void setMlFeaturesForSaving(const std::function<QByteArray()> &features)
{
    s_mlFeaturesForSaving = features;
}


namespace {
QString speBackupDirectoryFor(const QString &fullSettingsFileName, const QString &settingsFileName)
{
    const QFileInfo fileInfo(fullSettingsFileName);
    return fileInfo.absolutePath() + "/" + settingsFileName + "_spe_backups";
}

void retainLatestPerBucket(
    const QList<QFileInfo> &files,
    QSet<QString> &keepPaths,
    QSet<QString> &claimedBuckets,
    const char *formatString,
    int maxCount)
{
    int kept = 0;
    for (const QFileInfo &fi : files)
    {
        const QDateTime ts = fi.lastModified();
        const QString bucket = ts.toString(QString::fromLatin1(formatString));
        if (bucket.isEmpty() || claimedBuckets.contains(bucket))
        {
            continue;
        }
        claimedBuckets.insert(bucket);
        keepPaths.insert(fi.absoluteFilePath());
        kept++;
        if (kept >= maxCount)
        {
            break;
        }
    }
}

void createTieredSpeBackup(const QString &fullSettingsFileName, const QString &settingsFileName)
{
    const QFileInfo sourceInfo(fullSettingsFileName);
    if (!sourceInfo.exists())
    {
        return;
    }

    const QString backupDirectoryPath =
        speBackupDirectoryFor(fullSettingsFileName, settingsFileName);
    QDir backupDir(backupDirectoryPath);
    if (!backupDir.exists() && !QDir().mkpath(backupDirectoryPath))
    {
        showMessageBox("Warning - unable to create SPE backup directory " + backupDirectoryPath);
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const QString stamp = now.toString("yyyyMMdd-HHmmss-zzz");
    const QString backupFileName = settingsFileName + "_" + stamp + ".spe";
    const QString backupFilePath = backupDir.filePath(backupFileName);
    if (!QFile::copy(fullSettingsFileName, backupFilePath))
    {
        showMessageBox("Warning - unable to create SPE backup file " + backupFilePath);
        return;
    }

    QList<QFileInfo> backups;
    const QFileInfoList entries = backupDir.entryInfoList(
                                      QStringList() << "*.spe",
                                      QDir::Files,
                                      QDir::Time);
    for (const QFileInfo &fi : entries)
    {
        if (fi.fileName().startsWith(settingsFileName + "_"))
        {
            backups.append(fi);
        }
    }

    QSet<QString> keepPaths;
    QSet<QString> claimedBuckets;

    // 1) Keep most recent 20 snapshots
    for (int i = 0; i < backups.count() && i < 20; i++)
    {
        keepPaths.insert(backups.at(i).absoluteFilePath());
    }

    // 2) Keep one snapshot per hour for up to 48 unique hours
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyMMddHH", 48);

    // 3) Keep one snapshot per day for up to 30 unique days
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyMMdd", 30);

    // 4) Keep one snapshot per ISO week for up to 12 unique weeks
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyWW", 12);

    for (const QFileInfo &fi : backups)
    {
        const QString filePath = fi.absoluteFilePath();
        if (!keepPaths.contains(filePath))
        {
            QFile::remove(filePath);
        }
    }
}
}

void applyDefaultSettings(Project &project)
{
    applyDefaultProjectSettings(project);
    guiState().setLastMouseX(-1); //no cursor yet
    guiState().setGradientPreview(false);
    appSettings().setBackgroundCacheFilling(QThread::idealThreadCount() > 1);
}

void applyDefaultProjectSettings(Project &project)
{
    project.setNotes(QString());
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.yaw = 0;
        display.pitch = 0;
        display.roll = 0;
    });
    project.updateSlices([](ProjectSlices &slices)
    {
        slices.zsparsity = 1;
    });
    project.updateGeometry([](ProjectGeometry &geometry)
    {
        geometry.greyImage = false;
    });
    project.updateSlices([](ProjectSlices &slices)
    {
        slices.stretches.clear();
    });
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.showSlicePosition = false;
    });
    project.undoHistory().setStoringSuppressed(false);
    qDeleteAll(project.takeSegments());
    qDeleteAll(project.takeMaskSettings());
    qDeleteAll(project.takeCurves());
    qDeleteAll(project.takeOutputObjects());
    project.undoHistory().clear();
    project.setOutputObjectsCount(0);
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = true;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = 3;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = 0;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = 0;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = 100;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = 10;
    });
    project.setCurrentFile(0);
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.zoom = 1;
        display.contrastMax = 255;
        display.contrastMin = 0;
        display.transparency = 0;
    });
    project.setSegmentCount(1);
    project.addSegment(new Segment(project, "Default"));
    project.segments()[0]->colour[0] = 255;
    project.segments()[0]->colour[1] = 255;
    project.segments()[0]->colour[2] = 255;


    project.setCurrentMode(EditMode::Brighten);
    project.setCurrentSegment(0);
    project.setCurrentRightSegment(-2);
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 5;
        brushSettings.sizeY = brushSettings.size;
        brushSettings.sizeZ = brushSettings.size;
        brushSettings.brightenUp = 10;
        brushSettings.brightenDown = 10;
        brushSettings.brightenSoft = 0;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = 10;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = 0;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = 5;
    });
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.lastTransparency = 0;
        display.showThreshold = true;
        display.showMasks = false;
        display.showSegments = false;
    });
    project.setSampleArraySize(0);
    project.setMaxUsedMask(0);
    project.addMaskSetting(new Mask(project, "Background"));
    project.maskSettings()[0]->foreColour[0] = 255;
    project.maskSettings()[0]->foreColour[1] = 255;
    project.maskSettings()[0]->foreColour[2] = 255;
    project.maskSettings()[0]->backColour[0] = 0;
    project.maskSettings()[0]->backColour[1] = 0;
    project.maskSettings()[0]->backColour[2] = 0;
    project.maskSettings()[0]->contrast = 4;

    project.setSelectedMask(0);
    project.setSelectedRightMask(0);
    project.setSelectedCurve(-1);
    project.setCurveCount(0);

    project.setPixPerMM(1);
    project.setSlicePerMM(1);
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.skewDown = 0;
        display.skewLeft = 0;
    });
    const int lastOutputFile = project.slices().fileCount - 1;
    project.updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
    {
        output.firstOutputFile = 0;
        output.lastOutputFile = lastOutputFile;
        output.maxTriangles = 4000;
        output.mirroring = false;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = false;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = false;
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = false;
    });
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = false;
    });
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesLocks = false;
    });

    project.updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = false;
        options.segmentsLocked = false;
        options.curveMarkersAsCrosses = false;
    });
    project.updateOutputSettings([](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = 1;
        output.xyDownsample = 1;
        output.zDownsample = 1;
    });

    project.setMasksDirty(false);
    project.setLocksDirty(false);
    project.setCurvesDirty(false);
    project.setMasksUndoDirty(false);
    project.setLocksUndoDirty(false);
    project.setCurvesUndoDirty(false);


    project.updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        panels.showGeneration = true;
        panels.showMasks = true;
        panels.showSegments = false;
        panels.showCurves = false;
        panels.showOutput = true;
        panels.showToolbox = true;
        panels.showSliceSelector = true;
        panels.histogramSelectedOnly = false;
        panels.showHistogram = false;
        panels.show3DPreview = true;
    });

    project.setMlFeatureList(QByteArray());
}


void dumpSettings(Project &project)
//debugging version of write settings
{
    const ProjectDisplaySettings display = project.displaySettings();
    const ProjectBrushSettings brushSettings = project.brushSettings();
    const ProjectGenerationSettings generation = project.generationSettings();
    const ProjectEditingOptions options = project.editingOptions();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const QList<Curve *> curves = project.curves();
    const QList<Mask *> maskSettings = project.maskSettings();
    const QList<Segment *> segments = project.segments();
    const int outputObjectsCount = project.outputObjectsCount();
    const int maxUsedMask = project.maxUsedMask();
    const int curveCount = project.curveCount();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    qCDebug(lcIo) << QString("SPIERSedit settings file");
    qCDebug(lcIo) << static_cast<int>(SPEFILEVERSION);
    qCDebug(lcIo) << project.settingsFileName();

    //Do all the simple stuff first
    qCDebug(lcIo) << project.fileNotes();
    qCDebug(lcIo) << slices.fileCount << project.currentFile() << geometry.cwidth << geometry.cheight;
    qCDebug(lcIo) << geometry.fwidth << geometry.fheight;
    qCDebug(lcIo) << static_cast<int>(display.zoom) << geometry.colMonoScale << display.transparency;
    qCDebug(lcIo) << display.contrastMin << display.contrastMax;
    qCDebug(lcIo) << generation.hiddenMasksLocked;
    qCDebug(lcIo) << brushSettings.segmentAppliesMasks;
    qCDebug(lcIo) << options.segmentsLocked;
    qCDebug(lcIo) << options.curveMarkersAsCrosses << options.curveShapeLocked;
    qCDebug(lcIo) << static_cast<int>(project.currentMode()) << project.currentSegment() << project.currentRightSegment();
    qCDebug(lcIo) << brushSettings.size << brushSettings.brightenUp << brushSettings.brightenDown;
    qCDebug(lcIo) << brushSettings.brightenSoft << display.lastTransparency << display.showThreshold << display.showMasks;
    qCDebug(lcIo) << display.showSegments << project.sampleArraySize() << maxUsedMask << project.selectedMask();
    qCDebug(lcIo) << project.selectedRightMask() << project.selectedCurve() << curveCount << outputObjectsCount;
    qCDebug(lcIo) << project.pixPerMM() << project.slicePerMM() << display.skewDown << display.skewLeft;
    const ProjectOutputSettings output = project.outputSettings();
    qCDebug(lcIo) << output.firstOutputFile << output.lastOutputFile << output.maxTriangles;
    qCDebug(lcIo) << generation.rangeHardFill << generation.rangeSelectedOnly << output.mirroring;
    qCDebug(lcIo) << output.pixelSensitivity << output.xyDownsample << output.zDownsample << brushSettings.square;

    foreach (QString str, slices.files) qCDebug(lcIo) << str;

    //It seems there ARE no segments - just reading masks -
    foreach (class Segment *seg, segments)
    {
        qCDebug(lcIo) << seg->name;
        qCDebug(lcIo) << seg->colour[0] << seg->colour[1] << seg->colour[2]; //r,g,b
        qCDebug(lcIo) << seg->linPercent[0] << seg->linPercent[1] << seg->linPercent[2]; //r,g,b
        qCDebug(lcIo) << seg->linGlobal << seg->linInvert << seg->neighbourBright << seg->neighbourSparse;
        qCDebug(lcIo) << seg->neighbourSingle << seg->polyKall << seg->polyOrder << seg->polySparse;
        qCDebug(lcIo) << seg->polyRetries << seg->polyConverge << seg->polyScale << seg->polyContrast;
        qCDebug(lcIo) << seg->rangeBase << seg->rangeTop << seg->rangeGradient << seg->rangeCenter;
    }

    foreach (class Mask *m, maskSettings)
    {
        qCDebug(lcIo) << m->name;
        qCDebug(lcIo) << m->foreColour[0] << m->foreColour[1] << m->foreColour[2]; //r,g,b
        qCDebug(lcIo) << m->backColour[0] << m->backColour[1] << m->backColour[2]; //r,g,b
        qCDebug(lcIo) << m->show << m->write << m->contrast << m->lock;
    }

    foreach (class Curve *c, curves)
    {
        qCDebug(lcIo) << c->name;
        qCDebug(lcIo) << c->colour[0] << c->colour[1] << c->colour[2]; //r,g,b
        qCDebug(lcIo) << c->closed << c->filled << c->segment;
    }

    foreach (class OutputObject *o, outputObjects)
    {
        qCDebug(lcIo) << o->name;
        qCDebug(lcIo) << o->resample;
        qCDebug(lcIo) << o->colour[0] << o->colour[1] << o->colour[2]; //r,g,b
    }
}

void writeProjectFile(Project &project)
//Write Settings File
{
    if (s_settingsWriteHandler)
    {
        s_settingsWriteHandler(); // the notes, window layout and ML settings the window holds, into the project
    }
    // A saved project has its slices on disk too
    project.sliceWriter().flush();
    const ProjectSlices slices = project.slices();

    QString fname = slices.files.at(0);
    int lastsep = qMax(fname.lastIndexOf("\\"), fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = fname.left(lastsep);
    sfname.append("/" + project.settingsFileName() + ".spe");

    if (QFile::exists(sfname))
    {
        createTieredSpeBackup(sfname, project.settingsFileName());
    }

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly))
    {
        showMessageBox("Warning - can't open settings file " + project.settingsFileName() + " to write to");
        return;
    }
    QDataStream out(&file);
    setUpSpeStream(out);
    SpeData data = speDataFromProject(project);
    if (s_mlFeaturesForSaving)
    {
        data.mlFeatureList = s_mlFeaturesForSaving(); // the ML code's current features
    }
    writeSpe(out, data);
    file.close();
}

/**
 * @brief readProjectFile Read Settings File - QT version (i.e. the spe file)
 */
/**
 *
 * Reads the start of a settings file from @p in and checks it: the identifying
 * text, then a version this build can read. Shows a warning and returns false if
 * either is wrong. @p settingsName is the file name without folder or extension,
 * for the warning; @p version receives the version read.
 *
 **/
static bool readSettingsHeader(QDataStream &in, const QString &settingsName, int &version)
{
    if (!readSpeHeader(in, version))
    {
        showMessageBox("Warning - settings file " + settingsName + ".spe is not a valid SPIERSedit file");
        return false;
    }

    if (version > SPEFILEVERSION)
    {
        showMessageBox(
            "Error - settings file "
            + settingsName
            + ".spe was created by a newer SPIERSedit version ("
            + QString::number(version)
            + ") than this build supports ("
            + QString::number(static_cast<int>(SPEFILEVERSION))
            + "). Refusing to open this file.");
        return false;
    }
    return true;
}

/**
 *
 * Checks, before anything is changed, that @p fullPath is a settings file this
 * build can open: readProjectFile would refuse it part way through, after the open
 * project had been replaced. Shows the same warnings as readProjectFile.
 *
 **/
bool checkSettingsFile(const QString &fullPath)
{
    const QString settingsName = QFileInfo(fullPath).completeBaseName();
    QFile file(fullPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        showMessageBox("Warning - can't open settings file " + settingsName + ".spe to read from");
        return false;
    }
    QDataStream in(&file);
    setUpSpeStream(in);
    int version = 0;
    return readSettingsHeader(in, settingsName, version);
}

bool readProjectFileQuietly(Project &project, const QString &fullPath)
{
    const int lastsep = qMax(fullPath.lastIndexOf("\\"), fullPath.lastIndexOf("/"));
    const QString sfname = fullPath.mid(lastsep + 1);
    project.setFullSettingsFileName(fullPath);
    project.setSettingsFileName(sfname.left(sfname.lastIndexOf(".")));
    QFile file(fullPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    QDataStream in(&file);
    setUpSpeStream(in);
    int version = 0;
    if (!readSpeHeader(in, version) || version > SPEFILEVERSION)
    {
        return false;
    }
    SpeData data = speDataFromProject(project);
    data.version = version;
    readSpe(in, data);
    dropMasksPastTheLimit(data);
    applySpeData(project, data, fullPath.left(lastsep));
    return true;
}

void readProjectFile(Project &project)
{
    guiState().setActive(false);

    // Initially SettingsFileName has full name and path
    const QString fullSettingsFileName = project.fullSettingsFileName();
    const int lastsep = qMax(fullSettingsFileName.lastIndexOf("\\"), fullSettingsFileName.lastIndexOf("/")); //this is last separator in path
    const QString speFolder = fullSettingsFileName.left(lastsep);
    const QString sfname = fullSettingsFileName.mid(lastsep + 1);
    project.setSettingsFileName(sfname.left(sfname.lastIndexOf(".")));
    QFile file(fullSettingsFileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        showMessageBox("Warning - can't open settings file " + project.settingsFileName() + ".spe to read from");
        return;
    }
    QDataStream in(&file);
    setUpSpeStream(in);

    //First header - check it has standard text, appropriate v number, then SettingsFileName=myname
    int version = 0;
    if (!readSettingsHeader(in, project.settingsFileName(), version)) return;

    // Read over the project as it is: what an older file does not reach keeps its value
    SpeData data = speDataFromProject(project);
    data.version = version;
    readSpe(in, data);
    file.close();
    if (data.settingsFileName != project.settingsFileName()) showMessageBox("Warning - settings file name has been changed (from " + data.settingsFileName + ") - it will be reset to " +
                                                                                project.settingsFileName() + ".spe when next saved");

    // At this point we assume the file is valid, so create a timestamped backup.
    createTieredSpeBackup(fullSettingsFileName, project.settingsFileName());

    const int masksHeld = dropMasksPastTheLimit(data);
    if (masksHeld > 0)
    {
        showMessageBox(QStringLiteral("This project has %1 masks, but a project can have at most %2 (a pixel's mask number is one byte).\n\n"
                                      "Masks %2 to %3 have been removed. Their pixels were saved as the mask %2 lower (mask %2 as mask 0, "
                                      "the background) and stay with that mask. Saving the project keeps masks 0 to %4 only.")
                       .arg(masksHeld).arg(MAX_MASKS).arg(masksHeld - 1).arg(MAX_MASKS - 1));
    }

    applySpeData(project, data, speFolder);
    guiState().setActive(true);
}
