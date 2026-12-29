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

void ApplyDefaultSettings()
{
    requireProject()->setNotes(QString());
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.yaw = 0;
        display.pitch = 0;
        display.roll = 0;
    });
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.zsparsity = 1;
    });
    requireProject()->updateGeometry([](ProjectGeometry &geometry)
    {
        geometry.greyImage = false;
    });
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.stretches.clear();
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.showSlicePosition = false;
    });
    requireProject()->undoHistory().setStoringSuppressed(false);
    qDeleteAll(requireProject()->takeSegments());
    qDeleteAll(requireProject()->takeMaskSettings());
    qDeleteAll(requireProject()->takeCurves());
    qDeleteAll(requireProject()->takeOutputObjects());
    requireProject()->undoHistory().clear();
    requireProject()->setOutputObjectsCount(0);
    guiState().setLastMouseX(-1); //no cursor yet
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = true;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = 3;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = 100;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = 10;
    });
    //qDebug()<<"Done defaults";
    guiState().setGradientPreview(false);
    requireProject()->setCurrentFile(0);
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.zoom = 1;
        display.contrastMax = 255;
        display.contrastMin = 0;
        display.transparency = 0;
    });
    appSettings().setBackgroundCacheFilling(QThread::idealThreadCount() > 1);
    requireProject()->setSegmentCount(1);
    requireProject()->addSegment(new Segment(*requireProject(), "Default"));
    requireProject()->segments()[0]->Colour[0] = 255;
    requireProject()->segments()[0]->Colour[1] = 255;
    requireProject()->segments()[0]->Colour[2] = 255;


    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    requireProject()->setCurrentRightSegment(-2);
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 5;
        brushSettings.sizeY = brushSettings.size;
        brushSettings.sizeZ = brushSettings.size;
        brushSettings.brightenUp = 10;
        brushSettings.brightenDown = 10;
        brushSettings.brightenSoft = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = 10;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = 5;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.lastTransparency = 0;
        display.showThreshold = true;
        display.showMasks = false;
        display.showSegments = false;
    });
    requireProject()->setSampleArraySize(0);
    requireProject()->setMaxUsedMask(0);
    requireProject()->addMaskSetting(new Mask(*requireProject(), "Background"));
    requireProject()->maskSettings()[0]->ForeColour[0] = 255;
    requireProject()->maskSettings()[0]->ForeColour[1] = 255;
    requireProject()->maskSettings()[0]->ForeColour[2] = 255;
    requireProject()->maskSettings()[0]->BackColour[0] = 0;
    requireProject()->maskSettings()[0]->BackColour[1] = 0;
    requireProject()->maskSettings()[0]->BackColour[2] = 0;
    requireProject()->maskSettings()[0]->Contrast = 4;

    requireProject()->setSelectedMask(0);
    requireProject()->setSelectedRightMask(0);
    requireProject()->setSelectedCurve(-1);
    requireProject()->setCurveCount(0);

    requireProject()->setPixPerMM(1);
    requireProject()->setSlicePerMM(1);
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.skewDown = 0;
        display.skewLeft = 0;
    });
    const int lastOutputFile = requireProject()->slices().fileCount - 1;
    requireProject()->updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
    {
        output.firstOutputFile = 0;
        output.lastOutputFile = lastOutputFile;
        output.maxTriangles = 4000;
        output.mirroring = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = false;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = false;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesLocks = false;
    });

    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = false;
        options.segmentsLocked = false;
        options.curveMarkersAsCrosses = false;
    });
    requireProject()->updateOutputSettings([](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = 1;
        output.xyDownsample = 1;
        output.zDownsample = 1;
    });

    requireProject()->setMasksDirty(false);
    requireProject()->setLocksDirty(false);
    requireProject()->setCurvesDirty(false);
    requireProject()->setMasksUndoDirty(false);
    requireProject()->setLocksUndoDirty(false);
    requireProject()->setCurvesUndoDirty(false);


    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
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

    requireProject()->setMlFeatureList(QByteArray());
}


void DumpSettings()
//debugging version of write settings
{
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    const ProjectEditingOptions options = requireProject()->editingOptions();
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //Message("HERE");
    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    qDebug() << QString("SPIERSedit settings file");
    qDebug() << static_cast<int>(SPEFILEVERSION);
    qDebug() << requireProject()->settingsFileName();

    //Do all the simple stuff first
    qDebug() << requireProject()->fileNotes();
    qDebug() << slices.fileCount << requireProject()->currentFile() << geometry.cwidth << geometry.cheight;
    qDebug() << geometry.fwidth << geometry.fheight;
    qDebug() << static_cast<int>(display.zoom) << geometry.colMonoScale << display.transparency;
    qDebug() << display.contrastMin << display.contrastMax;
    qDebug() << generation.hiddenMasksLocked;
    qDebug() << brushSettings.segmentAppliesMasks;
    qDebug() << options.segmentsLocked;
    qDebug() << options.curveMarkersAsCrosses << options.curveShapeLocked;
    qDebug() << static_cast<int>(requireProject()->currentMode()) << requireProject()->currentSegment() << requireProject()->currentRightSegment();
    qDebug() << brushSettings.size << brushSettings.brightenUp << brushSettings.brightenDown;
    qDebug() << brushSettings.brightenSoft << display.lastTransparency << display.showThreshold << display.showMasks;
    qDebug() << display.showSegments << requireProject()->sampleArraySize() << maxUsedMask << requireProject()->selectedMask();
    qDebug() << requireProject()->selectedRightMask() << requireProject()->selectedCurve() << curveCount << outputObjectsCount;
    qDebug() << requireProject()->pixPerMM() << requireProject()->slicePerMM() << display.skewDown << display.skewLeft;
    const ProjectOutputSettings output = requireProject()->outputSettings();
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

void WriteSettings()
//Write Settings File
{
    if (s_settingsWriteHandler)
    {
        s_settingsWriteHandler(); // the notes, window layout and ML settings the window holds, into the project
    }
    // A saved project has its slices on disk too
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();

    QString Fname = slices.files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = Fname.left(lastsep);
    sfname.append("/" + requireProject()->settingsFileName() + ".spe");

    if (QFile::exists(sfname))
    {
        createTieredSpeBackup(sfname, requireProject()->settingsFileName());
    }

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly))
    {
        Message("Warning - can't open settings file " + requireProject()->settingsFileName() + " to write to");
        return;
    }
    QDataStream out(&file);
    setUpSpeStream(out);
    SpeData data = speDataFromProject(*requireProject());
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

void ReadSettings()
{
    guiState().setActive(false);

    // Initially SettingsFileName has full name and path
    const QString fullSettingsFileName = requireProject()->fullSettingsFileName();
    const int lastsep = qMax(fullSettingsFileName.lastIndexOf("\\"), fullSettingsFileName.lastIndexOf("/")); //this is last separator in path
    const QString speFolder = fullSettingsFileName.left(lastsep);
    const QString sfname = fullSettingsFileName.mid(lastsep + 1);
    requireProject()->setSettingsFileName(sfname.left(sfname.lastIndexOf(".")));
    QFile file(fullSettingsFileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open settings file " + requireProject()->settingsFileName() + ".spe to read from");
        return;
    }
    QDataStream in(&file);
    setUpSpeStream(in);

    //First header - check it has standard text, appropriate v number, then SettingsFileName=myname
    int version = 0;
    if (!ReadSettingsHeader(in, requireProject()->settingsFileName(), version)) return;

    // Read over the project as it is: what an older file does not reach keeps its value
    SpeData data = speDataFromProject(*requireProject());
    data.version = version;
    readSpe(in, data);
    file.close();
    if (data.settingsFileName != requireProject()->settingsFileName()) Message("Warning - settings file name has been changed (from " + data.settingsFileName + ") - it will be reset to " + requireProject()->settingsFileName() + ".spe when next saved");

    // At this point we assume the file is valid, so create a timestamped backup.
    createTieredSpeBackup(fullSettingsFileName, requireProject()->settingsFileName());

    applySpeData(*requireProject(), data, speFolder);
    guiState().setActive(true);
}
