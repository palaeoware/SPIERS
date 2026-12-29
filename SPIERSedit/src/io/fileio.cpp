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
        Message("Warning - unable to create SPE backup directory " + backupDirectoryPath);
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const QString stamp = now.toString("yyyyMMdd-HHmmss-zzz");
    const QString backupFileName = settingsFileName + "_" + stamp + ".spe";
    const QString backupFilePath = backupDir.filePath(backupFileName);
    if (!QFile::copy(fullSettingsFileName, backupFilePath))
    {
        Message("Warning - unable to create SPE backup file " + backupFilePath);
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

void ApplyDefaultSettings(Project &project)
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
    guiState().setLastMouseX(-1); //no cursor yet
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
    //qDebug()<<"Done defaults";
    guiState().setGradientPreview(false);
    project.setCurrentFile(0);
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.zoom = 1;
        display.contrastMax = 255;
        display.contrastMin = 0;
        display.transparency = 0;
    });
    appSettings().setBackgroundCacheFilling(QThread::idealThreadCount() > 1);
    project.setSegmentCount(1);
    project.addSegment(new Segment(project, "Default"));
    project.segments()[0]->Colour[0] = 255;
    project.segments()[0]->Colour[1] = 255;
    project.segments()[0]->Colour[2] = 255;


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
    project.maskSettings()[0]->ForeColour[0] = 255;
    project.maskSettings()[0]->ForeColour[1] = 255;
    project.maskSettings()[0]->ForeColour[2] = 255;
    project.maskSettings()[0]->BackColour[0] = 0;
    project.maskSettings()[0]->BackColour[1] = 0;
    project.maskSettings()[0]->BackColour[2] = 0;
    project.maskSettings()[0]->Contrast = 4;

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


void DumpSettings(Project &project)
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
    //Message("HERE");
    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    qDebug() << QString("SPIERSedit settings file");
    qDebug() << static_cast<int>(SPEFILEVERSION);
    qDebug() << project.settingsFileName();

    //Do all the simple stuff first
    qDebug() << project.fileNotes();
    qDebug() << slices.fileCount << project.currentFile() << geometry.cwidth << geometry.cheight;
    qDebug() << geometry.fwidth << geometry.fheight;
    qDebug() << static_cast<int>(display.zoom) << geometry.colMonoScale << display.transparency;
    qDebug() << display.contrastMin << display.contrastMax;
    qDebug() << generation.hiddenMasksLocked;
    qDebug() << brushSettings.segmentAppliesMasks;
    qDebug() << options.segmentsLocked;
    qDebug() << options.curveMarkersAsCrosses << options.curveShapeLocked;
    qDebug() << static_cast<int>(project.currentMode()) << project.currentSegment() << project.currentRightSegment();
    qDebug() << brushSettings.size << brushSettings.brightenUp << brushSettings.brightenDown;
    qDebug() << brushSettings.brightenSoft << display.lastTransparency << display.showThreshold << display.showMasks;
    qDebug() << display.showSegments << project.sampleArraySize() << maxUsedMask << project.selectedMask();
    qDebug() << project.selectedRightMask() << project.selectedCurve() << curveCount << outputObjectsCount;
    qDebug() << project.pixPerMM() << project.slicePerMM() << display.skewDown << display.skewLeft;
    const ProjectOutputSettings output = project.outputSettings();
    qDebug() << output.firstOutputFile << output.lastOutputFile << output.maxTriangles;
    qDebug() << generation.rangeHardFill << generation.rangeSelectedOnly << output.mirroring;
    qDebug() << output.pixelSensitivity << output.xyDownsample << output.zDownsample << brushSettings.square;

    //qDebug().writeRawData(SampleArray.data(),SampleArraySize*4);
    foreach (QString str, slices.files) qDebug() << str;

    //It seems there ARE no segments - just reading masks -
    foreach (class Segment *seg, segments)
    {
        qDebug() << seg->Name;
        //qDebug()<<"HERE";
        qDebug() << seg->Colour[0] << seg->Colour[1] << seg->Colour[2]; //r,g,b
        qDebug() << seg->LinPercent[0] << seg->LinPercent[1] << seg->LinPercent[2]; //r,g,b
        qDebug() << seg->LinGlobal << seg->LinInvert << seg->NeighbourBright << seg->NeighbourSparse;
        qDebug() << seg->NeighbourSingle << seg->PolyKall << seg->PolyOrder << seg->PolySparse;
        qDebug() << seg->PolyRetries << seg->PolyConverge << seg->PolyScale << seg->PolyContrast;
        qDebug() << seg->RangeBase << seg->RangeTop << seg->RangeGradient << seg->RangeCenter;
        //qDebug()<<"HERE";
        //for(n=0; n<10; n++) qDebug()<<seg->PolyRedConsts[n];
        //for(n=0; n<10; n++) qDebug()<<seg->PolyGreenConsts[n];
        //for(n=0; n<10; n++) qDebug()<<seg->PolyBlueConsts[n];
    }

    foreach (class Mask *m, maskSettings)
    {
        qDebug() << m->Name;
        qDebug() << m->ForeColour[0] << m->ForeColour[1] << m->ForeColour[2]; //r,g,b
        qDebug() << m->BackColour[0] << m->BackColour[1] << m->BackColour[2]; //r,g,b
        qDebug() << m->Show << m->Write << m->Contrast << m->Lock;
    }

    foreach (class Curve *c, curves)
    {
        qDebug() << c->Name;
        qDebug() << c->Colour[0] << c->Colour[1] << c->Colour[2]; //r,g,b
        qDebug() << c->Closed << c->Filled << c->Segment;
        //for (n=0; n<c->SplineCount; n++) qDebug()<<c->SplineX[n];
        //for (n=0; n<c->SplineCount; n++) qDebug()<<c->SplineY[n];
    }

    foreach (class OutputObject *o, outputObjects)
    {
        qDebug() << o->Name;
        qDebug() << o->Resample;
        qDebug() << o->Colour[0] << o->Colour[1] << o->Colour[2]; //r,g,b
        //for (n=0; n<o->ComponentCount; n++) qDebug()<<o->ComponentMasks[n];
        //for (n=0; n<o->ComponentCount; n++) qDebug()<<o->ComponentSegments[n];
        //qDebug() << o->ComponentCount;
        //for (n=0; n<o->CurveComponentCount; n++) qDebug()<<o->CurveComponents[n];
        //qDebug() << o->CurveComponentCount;
    }
}

void WriteSettings(Project &project)
//Write Settings File
{
    if (s_settingsWriteHandler)
    {
        s_settingsWriteHandler(); // the notes, window layout and ML settings the window holds, into the project
    }
    // A saved project has its slices on disk too
    project.sliceWriter().flush();
    const ProjectSlices slices = project.slices();

    QString Fname = slices.files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = Fname.left(lastsep);
    sfname.append("/" + project.settingsFileName() + ".spe");

    if (QFile::exists(sfname))
    {
        createTieredSpeBackup(sfname, project.settingsFileName());
    }

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly))
    {
        Message("Warning - can't open settings file " + project.settingsFileName() + " to write to");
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
 * @brief ReadSettings Read Settings File - QT version (i.e. the spe file)
 */
/**
 *
 * Reads the start of a settings file from @p in and checks it: the identifying
 * text, then a version this build can read. Shows a warning and returns false if
 * either is wrong. @p settingsName is the file name without folder or extension,
 * for the warning; @p version receives the version read.
 *
 **/
static bool ReadSettingsHeader(QDataStream &in, const QString &settingsName, int &version)
{
    if (!readSpeHeader(in, version))
    {
        Message("Warning - settings file " + settingsName + ".spe is not a valid SPIERSedit file");
        return false;
    }

    if (version > SPEFILEVERSION)
    {
        Message(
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
 * build can open: ReadSettings would refuse it part way through, after the open
 * project had been replaced. Shows the same warnings as ReadSettings.
 *
 **/
bool CheckSettingsFile(const QString &fullPath)
{
    const QString settingsName = QFileInfo(fullPath).completeBaseName();
    QFile file(fullPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open settings file " + settingsName + ".spe to read from");
        return false;
    }
    QDataStream in(&file);
    setUpSpeStream(in);
    int version = 0;
    return ReadSettingsHeader(in, settingsName, version);
}

void ReadSettings(Project &project)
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
        Message("Warning - can't open settings file " + project.settingsFileName() + ".spe to read from");
        return;
    }
    QDataStream in(&file);
    setUpSpeStream(in);

    //First header - check it has standard text, appropriate v number, then SettingsFileName=myname
    int version = 0;
    if (!ReadSettingsHeader(in, project.settingsFileName(), version)) return;

    // Read over the project as it is: what an older file does not reach keeps its value
    SpeData data = speDataFromProject(project);
    data.version = version;
    readSpe(in, data);
    file.close();
    if (data.settingsFileName != project.settingsFileName()) Message("Warning - settings file name has been changed (from " + data.settingsFileName + ") - it will be reset to " + project.settingsFileName() + ".spe when next saved");

    // At this point we assume the file is valid, so create a timestamped backup.
    createTieredSpeBackup(fullSettingsFileName, project.settingsFileName());

    applySpeData(project, data, speFolder);
    guiState().setActive(true);
}
