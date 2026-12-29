/**
 * @file
 * Source: Canonical text snapshots of SPIERSedit project state for golden comparison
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
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "statedump.h"
#include "app/guistate.h"

#include "processing/curves.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "ml/mlinterface.h"
#include "project/projectmanager.h"
#include "project/slicewriter.h"
#include "undo/undo.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

namespace {

/**
 *
 * Collects "key = value" lines. Doubles are written with 10 significant
 * digits so harmless last-bit differences do not show, and any absolute path
 * under the project folder is rewritten as <root>/...
 *
 **/
class Dump
{
public:
    explicit Dump(const QString &root) : m_root(QDir::fromNativeSeparators(root))
    {
    }

    void add(const QString &key, const QString &value)
    {
        m_lines.append(key + QStringLiteral(" = ") + relative(value));
    }

    void add(const QString &key, int value)
    {
        add(key, QString::number(value));
    }

    void add(const QString &key, bool value)
    {
        add(key, value ? QStringLiteral("true") : QStringLiteral("false"));
    }

    void add(const QString &key, double value)
    {
        add(key, QString::number(value, 'g', 10));
    }

    void addInts(const QString &key, const int *values, int count)
    {
        QStringList parts;
        for (int i = 0; i < count; i++)
        {
            parts.append(QString::number(values[i]));
        }
        add(key, parts.join(QLatin1Char(',')));
    }

    void addIntList(const QString &key, const QList<int> &values)
    {
        QStringList parts;
        for (int value : values)
        {
            parts.append(QString::number(value));
        }
        add(key, parts.join(QLatin1Char(',')));
    }

    void addDoubles(const QString &key, const double *values, int count)
    {
        QStringList parts;
        for (int i = 0; i < count; i++)
        {
            parts.append(QString::number(values[i], 'g', 10));
        }
        add(key, parts.join(QLatin1Char(',')));
    }

    void addDoubleList(const QString &key, const QList<double> &values)
    {
        QStringList parts;
        for (double value : values)
        {
            parts.append(QString::number(value, 'g', 10));
        }
        add(key, parts.join(QLatin1Char(',')));
    }

    QString relative(const QString &value) const
    {
        QString normalised = QDir::fromNativeSeparators(value);
        if (!m_root.isEmpty())
        {
            normalised.replace(m_root, QStringLiteral("<root>"), Qt::CaseInsensitive);
        }
        // Menu_File_New builds one path with a "\\" separator; keep that difference out of the dump.
        return normalised;
    }

    QStringList lines() const
    {
        return m_lines;
    }

private:
    QString m_root;      /// Project folder, replaced by <root>
    QStringList m_lines; /// Collected output
};

/**
 *
 * Everything writeProjectFile() stores in the .spe file, in the same order.
 *
 **/
void addPersistent(Dump &dump)
{
    dump.add(QStringLiteral("SettingsFileName"), requireProject()->settingsFileName());
    dump.add(QStringLiteral("FullSettingsFileName"), requireProject()->fullSettingsFileName());
    dump.add(QStringLiteral("FileNotes"), requireProject()->fileNotes());
    dump.add(QStringLiteral("FileCount"), requireProject()->slices().fileCount);
    dump.add(QStringLiteral("FullFiles.count"), static_cast<int>(requireProject()->slices().fullFiles.count()));
    dump.add(QStringLiteral("CurrentFile"), requireProject()->currentFile());
    dump.add(QStringLiteral("cwidth"), requireProject()->geometry().cwidth);
    dump.add(QStringLiteral("cheight"), requireProject()->geometry().cheight);
    dump.add(QStringLiteral("fwidth"), requireProject()->geometry().fwidth);
    dump.add(QStringLiteral("fheight"), requireProject()->geometry().fheight);
    dump.add(QStringLiteral("CurrentZoom"), requireProject()->displaySettings().zoom);
    dump.add(QStringLiteral("ColMonoScale"), requireProject()->geometry().colMonoScale);
    dump.add(QStringLiteral("Trans"), requireProject()->displaySettings().transparency);
    dump.add(QStringLiteral("CMin"), requireProject()->displaySettings().contrastMin);
    dump.add(QStringLiteral("CMax"), requireProject()->displaySettings().contrastMax);
    dump.add(QStringLiteral("HiddenMasksLockedForGeneration"), requireProject()->generationSettings().hiddenMasksLocked);
    dump.add(QStringLiteral("SegmentBrushAppliesMasks"), requireProject()->brushSettings().segmentAppliesMasks);
    dump.add(QStringLiteral("SegmentBrushAppliesLocks"), requireProject()->brushSettings().segmentAppliesLocks);
    dump.add(QStringLiteral("SegmentsLocked"), requireProject()->editingOptions().segmentsLocked);
    dump.add(QStringLiteral("CurveMarkersAsCrosses"), requireProject()->editingOptions().curveMarkersAsCrosses);
    dump.add(QStringLiteral("CurveShapeLocked"), requireProject()->editingOptions().curveShapeLocked);
    dump.add(QStringLiteral("CurrentMode"), static_cast<int>(requireProject()->currentMode()));
    dump.add(QStringLiteral("CurrentSegment"), requireProject()->currentSegment());
    dump.add(QStringLiteral("CurrentRSegment"), requireProject()->currentRightSegment());
    dump.add(QStringLiteral("Brush_Size"), requireProject()->brushSettings().size);
    dump.add(QStringLiteral("BrushY"), requireProject()->brushSettings().sizeY);
    dump.add(QStringLiteral("BrushZ"), requireProject()->brushSettings().sizeZ);
    dump.add(QStringLiteral("SquareBrush"), requireProject()->brushSettings().square);
    dump.add(QStringLiteral("BrightUp"), requireProject()->brushSettings().brightenUp);
    dump.add(QStringLiteral("BrightDown"), requireProject()->brushSettings().brightenDown);
    dump.add(QStringLiteral("BrightSoft"), requireProject()->brushSettings().brightenSoft);
    dump.add(QStringLiteral("LastTrans"), requireProject()->displaySettings().lastTransparency);
    dump.add(QStringLiteral("ThreshFlag"), requireProject()->displaySettings().showThreshold);
    dump.add(QStringLiteral("MasksFlag"), requireProject()->displaySettings().showMasks);
    dump.add(QStringLiteral("SegsFlag"), requireProject()->displaySettings().showSegments);
    dump.add(QStringLiteral("SampleArraySize"), requireProject()->sampleArraySize());
    dump.add(QStringLiteral("MaxUsedMask"), requireProject()->maxUsedMask());
    dump.add(QStringLiteral("SelectedMask"), requireProject()->selectedMask());
    dump.add(QStringLiteral("SelectedRMask"), requireProject()->selectedRightMask());
    dump.add(QStringLiteral("SelectedCurve"), requireProject()->selectedCurve());
    dump.add(QStringLiteral("CurveCount"), requireProject()->curveCount());
    dump.add(QStringLiteral("OutputObjectsCount"), requireProject()->outputObjectsCount());
    dump.add(QStringLiteral("PixPerMM"), requireProject()->pixPerMM());
    dump.add(QStringLiteral("SlicePerMM"), requireProject()->slicePerMM());
    dump.add(QStringLiteral("SkewDown"), requireProject()->displaySettings().skewDown);
    dump.add(QStringLiteral("SkewLeft"), requireProject()->displaySettings().skewLeft);
    const ProjectOutputSettings output = requireProject()->outputSettings();
    dump.add(QStringLiteral("FirstOutputFile"), output.firstOutputFile);
    dump.add(QStringLiteral("LastOutputFile"), output.lastOutputFile);
    dump.add(QStringLiteral("MaxTriangles"), output.maxTriangles);
    dump.add(QStringLiteral("RangeHardFill"), requireProject()->generationSettings().rangeHardFill);
    dump.add(QStringLiteral("RangeSelectedOnly"), requireProject()->generationSettings().rangeSelectedOnly);
    dump.add(QStringLiteral("OutputMirroring"), output.mirroring);
    dump.add(QStringLiteral("PixSens"), output.pixelSensitivity);
    dump.add(QStringLiteral("XYDownsample"), output.xyDownsample);
    dump.add(QStringLiteral("ZDownsample"), output.zDownsample);
    dump.add(QStringLiteral("SegmentCount"), requireProject()->segmentCount());

    for (int i = 0; i < requireProject()->slices().fullFiles.count(); i++)
    {
        dump.add(QStringLiteral("FullFiles[%1]").arg(i), requireProject()->slices().fullFiles.at(i));
    }

    dump.add(QStringLiteral("Segments.count"), static_cast<int>(requireProject()->segments().count()));
    for (int i = 0; i < requireProject()->segments().count(); i++)
    {
        const Segment *segment = requireProject()->segments().at(i);
        const QString prefix = QStringLiteral("Segment[%1].").arg(i);
        dump.add(prefix + QStringLiteral("Name"), segment->Name);
        dump.addInts(prefix + QStringLiteral("Colour"), segment->Colour, 3);
        dump.addInts(prefix + QStringLiteral("LinPercent"), segment->LinPercent, 3);
        dump.add(prefix + QStringLiteral("LinGlobal"), segment->LinGlobal);
        dump.add(prefix + QStringLiteral("LinInvert"), segment->LinInvert);
        dump.add(prefix + QStringLiteral("NeighbourBright"), segment->NeighbourBright);
        dump.add(prefix + QStringLiteral("NeighbourSparse"), segment->NeighbourSparse);
        dump.add(prefix + QStringLiteral("NeighbourSingle"), segment->NeighbourSingle);
        dump.add(prefix + QStringLiteral("PolyKall"), segment->PolyKall);
        dump.add(prefix + QStringLiteral("PolyOrder"), segment->PolyOrder);
        dump.add(prefix + QStringLiteral("PolySparse"), segment->PolySparse);
        dump.add(prefix + QStringLiteral("PolyRetries"), segment->PolyRetries);
        dump.add(prefix + QStringLiteral("PolyConverge"), segment->PolyConverge);
        dump.add(prefix + QStringLiteral("PolyScale"), segment->PolyScale);
        dump.add(prefix + QStringLiteral("PolyContrast"), segment->PolyContrast);
        dump.add(prefix + QStringLiteral("RangeBase"), segment->RangeBase);
        dump.add(prefix + QStringLiteral("RangeTop"), segment->RangeTop);
        dump.add(prefix + QStringLiteral("RangeGradient"), segment->RangeGradient);
        dump.add(prefix + QStringLiteral("RangeCenter"), segment->RangeCenter);
        dump.addDoubles(prefix + QStringLiteral("PolyRedConsts"), segment->PolyRedConsts, 10);
        dump.addDoubles(prefix + QStringLiteral("PolyGreenConsts"), segment->PolyGreenConsts, 10);
        dump.addDoubles(prefix + QStringLiteral("PolyBlueConsts"), segment->PolyBlueConsts, 10);
        dump.add(prefix + QStringLiteral("ListOrder"), segment->ListOrder);
        dump.add(prefix + QStringLiteral("Locked"), segment->Locked);
        dump.add(prefix + QStringLiteral("Activated"), segment->Activated);
    }

    dump.add(QStringLiteral("MasksSettings.count"), static_cast<int>(requireProject()->maskSettings().count()));
    for (int i = 0; i < requireProject()->maskSettings().count(); i++)
    {
        const Mask *mask = requireProject()->maskSettings().at(i);
        const QString prefix = QStringLiteral("Mask[%1].").arg(i);
        dump.add(prefix + QStringLiteral("Name"), mask->Name);
        dump.addInts(prefix + QStringLiteral("ForeColour"), mask->ForeColour, 3);
        dump.addInts(prefix + QStringLiteral("BackColour"), mask->BackColour, 3);
        dump.add(prefix + QStringLiteral("Show"), mask->Show);
        dump.add(prefix + QStringLiteral("Write"), mask->Write);
        dump.add(prefix + QStringLiteral("Contrast"), mask->Contrast);
        dump.add(prefix + QStringLiteral("Lock"), mask->Lock);
        dump.add(prefix + QStringLiteral("ListOrder"), mask->ListOrder);
    }

    dump.add(QStringLiteral("Curves.count"), static_cast<int>(requireProject()->curves().count()));
    for (int i = 0; i < requireProject()->curves().count(); i++)
    {
        const Curve *curve = requireProject()->curves().at(i);
        const QString prefix = QStringLiteral("Curve[%1].").arg(i);
        dump.add(prefix + QStringLiteral("Name"), curve->Name);
        dump.addInts(prefix + QStringLiteral("Colour"), curve->Colour, 3);
        dump.add(prefix + QStringLiteral("Closed"), curve->Closed);
        dump.add(prefix + QStringLiteral("Filled"), curve->Filled);
        dump.add(prefix + QStringLiteral("Segment"), curve->Segment);
        dump.add(prefix + QStringLiteral("ListOrder"), curve->ListOrder);
        dump.add(prefix + QStringLiteral("AutomaticallyInterpolated"), curve->AutomaticallyInterpolated);
        dump.add(prefix + QStringLiteral("AutomaticStartSlice"), curve->AutomaticStartSlice);
        dump.add(prefix + QStringLiteral("AutomaticEndSlice"), curve->AutomaticEndSlice);
        for (int slice = 0; slice < curve->SplinePoints.count(); slice++)
        {
            const PointList *points = curve->SplinePoints.at(slice);
            if (points->Count == 0)
            {
                continue;
            }
            const QString slicePrefix = prefix + QStringLiteral("Slice[%1].").arg(slice);
            dump.add(slicePrefix + QStringLiteral("Count"), points->Count);
            dump.addDoubleList(slicePrefix + QStringLiteral("X"), points->X);
            dump.addDoubleList(slicePrefix + QStringLiteral("Y"), points->Y);
            dump.add(slicePrefix + QStringLiteral("Fixed"), shortHash(points->Fixed));
        }
    }

    dump.add(QStringLiteral("OutputObjects.count"), static_cast<int>(requireProject()->outputObjects().count()));
    for (int i = 0; i < requireProject()->outputObjects().count(); i++)
    {
        const OutputObject *object = requireProject()->outputObjects().at(i);
        const QString prefix = QStringLiteral("OutputObject[%1].").arg(i);
        dump.add(prefix + QStringLiteral("Name"), object->Name);
        dump.add(prefix + QStringLiteral("Resample"), object->Resample);
        dump.addInts(prefix + QStringLiteral("Colour"), object->Colour, 3);
        dump.addIntList(prefix + QStringLiteral("ComponentMasks"), object->ComponentMasks);
        dump.addIntList(prefix + QStringLiteral("ComponentSegments"), object->ComponentSegments);
        dump.addIntList(prefix + QStringLiteral("CurveComponents"), object->CurveComponents);
        dump.add(prefix + QStringLiteral("ListOrder"), object->ListOrder);
        dump.add(prefix + QStringLiteral("IsGroup"), object->IsGroup);
        dump.add(prefix + QStringLiteral("Parent"), object->Parent);
        dump.add(prefix + QStringLiteral("Key"), static_cast<int>(object->Key));
        dump.add(prefix + QStringLiteral("Show"), object->Show);
        dump.add(prefix + QStringLiteral("Merge"), object->Merge);
    }

    dump.add(QStringLiteral("SampleArray"), shortHash(requireProject()->sampleArray()));
    dump.add(QStringLiteral("MenuGenChecked"), requireProject()->panelSettings().showGeneration);
    dump.add(QStringLiteral("MenuMasksChecked"), requireProject()->panelSettings().showMasks);
    dump.add(QStringLiteral("MenuSegsChecked"), requireProject()->panelSettings().showSegments);
    dump.add(QStringLiteral("MenuCurvesChecked"), requireProject()->panelSettings().showCurves);
    dump.add(QStringLiteral("MenuOutputChecked"), requireProject()->panelSettings().showOutput);
    dump.add(QStringLiteral("MenuToolboxChecked"), requireProject()->panelSettings().showToolbox);
    dump.add(QStringLiteral("MenuSliceSelectorChecked"), requireProject()->panelSettings().showSliceSelector);
    dump.add(QStringLiteral("MenuHistChecked"), requireProject()->panelSettings().showHistogram);
    dump.add(QStringLiteral("MenuHistSelectedOnly"), requireProject()->panelSettings().histogramSelectedOnly);
    dump.add(QStringLiteral("MenuInfoChecked"), requireProject()->panelSettings().showInfo);
    dump.add(QStringLiteral("Menu3DPreviewChecked"), requireProject()->panelSettings().show3DPreview);
    dump.add(QStringLiteral("MasksMoveBack"), requireProject()->editingOptions().masksMoveBack);
    dump.add(QStringLiteral("MasksMoveForward"), requireProject()->editingOptions().masksMoveForward);
    dump.add(QStringLiteral("ShowSlicePosition"), requireProject()->displaySettings().showSlicePosition);
    dump.addDoubleList(QStringLiteral("FullStretches"), requireProject()->slices().fullStretches);
    dump.add(QStringLiteral("zsparsity"), requireProject()->slices().zsparsity);
    dump.add(QStringLiteral("ThreeDmode"), requireProject()->brushSettings().threeD);
    dump.add(QStringLiteral("yaw"), requireProject()->displaySettings().yaw);
    dump.add(QStringLiteral("pitch"), requireProject()->displaySettings().pitch);
    dump.add(QStringLiteral("roll"), requireProject()->displaySettings().roll);
    dump.add(QStringLiteral("Notes"), requireProject()->notes());
    dump.add(QStringLiteral("LCE_Boost"), requireProject()->generationSettings().lceBoost);
    dump.add(QStringLiteral("LCE_Radius"), requireProject()->generationSettings().lceRadius);
    dump.add(QStringLiteral("LCE_Adjust"), requireProject()->generationSettings().lceAdjust);
    dump.add(QStringLiteral("GradientDensity"), requireProject()->generationSettings().gradientDensity);
    dump.add(QStringLiteral("GradientMaxDist"), requireProject()->generationSettings().gradientMaxDist);
    dump.add(QStringLiteral("GradientMaxDistValue"), requireProject()->generationSettings().gradientMaxDistValue);
    dump.add(QStringLiteral("GradientMinDist"), requireProject()->generationSettings().gradientMinDist);
    dump.add(QStringLiteral("GradientMinDistValue"), requireProject()->generationSettings().gradientMinDistValue);
    dump.add(QStringLiteral("RadialCentreX"), requireProject()->generationSettings().radialCentreX);
    dump.add(QStringLiteral("RadialCentreY"), requireProject()->generationSettings().radialCentreY);
    dump.add(QStringLiteral("RadialRadius"), requireProject()->generationSettings().radialRadius);
    dump.add(QStringLiteral("RadialAdjust"), requireProject()->generationSettings().radialAdjust);
    if (g_mainWindow != nullptr && g_mainWindow->mlInterface() != nullptr)
    {
        dump.add(QStringLiteral("MLFeatures"), shortHash(g_mainWindow->mlInterface()->DumpFeaturesToByteArray()));
    }
}

}

QString shortHash(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16))
           + QStringLiteral(" (%1 bytes)").arg(bytes.size());
}

QString hashImage(const QImage &image)
{
    if (image.isNull())
    {
        return QStringLiteral("null");
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (image.format() == QImage::Format_RGB32)
    {
        // The top byte of RGB32 is unused and generateThresh() never writes it,
        // so it holds leftover memory: hash only the colour channels.
        QByteArray row(image.width() * 4, '\0');
        for (int y = 0; y < image.height(); y++)
        {
            const QRgb *pixels = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            QRgb *out = reinterpret_cast<QRgb *>(row.data());
            for (int x = 0; x < image.width(); x++)
            {
                out[x] = pixels[x] & 0x00FFFFFFu;
            }
            hash.addData(row);
        }
    }
    else
    {
        const int rowBytes = (image.width() * image.depth() + 7) / 8;
        for (int y = 0; y < image.height(); y++)
        {
            hash.addData(QByteArrayView(reinterpret_cast<const char *>(image.constScanLine(y)), rowBytes));
        }
    }
    return QString::fromLatin1(hash.result().toHex().left(16))
           + QStringLiteral(" (%1x%2 format %3)").arg(image.width()).arg(image.height()).arg(static_cast<int>(image.format()));
}

QString hashImageRows(const QImage *image, int width, int height)
{
    if (image == nullptr || image->isNull())
    {
        return QStringLiteral("null");
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    const int rows = qMin(height, image->height());
    const int columns = qMin(width, image->bytesPerLine());
    for (int y = 0; y < rows; y++)
    {
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(image->constScanLine(y)), columns));
    }
    return QString::fromLatin1(hash.result().toHex().left(16)) + QStringLiteral(" (%1x%2)").arg(columns).arg(rows);
}

QStringList dumpPersistentSettings(const QString &projectRoot)
{
    Dump dump(projectRoot);
    addPersistent(dump);
    return dump.lines();
}

QStringList dumpProjectState(const QString &projectRoot)
{
    Dump dump(projectRoot);
    addPersistent(dump);

    dump.add(QStringLiteral("Active"), guiState().active());
    dump.add(QStringLiteral("GreyImage"), requireProject()->geometry().greyImage);
    dump.add(QStringLiteral("fwidth4"), requireProject()->geometry().fwidth4);
    dump.add(QStringLiteral("cwidth4"), requireProject()->geometry().cwidth4);
    for (int i = 0; i < requireProject()->slices().files.count(); i++)
    {
        dump.add(QStringLiteral("Files[%1]").arg(i), requireProject()->slices().files.at(i));
    }
    dump.addDoubleList(QStringLiteral("Stretches"), requireProject()->slices().stretches);

    QStringList dirtyFlags;
    const QList<bool> filesDirty = requireProject()->filesDirty();
    for (bool flag : filesDirty)
    {
        dirtyFlags.append(flag ? QStringLiteral("1") : QStringLiteral("0"));
    }
    dump.add(QStringLiteral("FilesDirty"), dirtyFlags.join(QString()));
    dump.add(QStringLiteral("MasksDirty"), requireProject()->masksDirty());
    dump.add(QStringLiteral("LocksDirty"), requireProject()->locksDirty());
    dump.add(QStringLiteral("CurvesDirty"), requireProject()->curvesDirty());

    QStringList segmentDirty;
    for (const Segment *segment : requireProject()->segments())
    {
        segmentDirty.append(QStringLiteral("%1/%2").arg(segment->Dirty ? 1 : 0).arg(segment->UndoDirty ? 1 : 0));
    }
    dump.add(QStringLiteral("Segments.Dirty/UndoDirty"), segmentDirty.join(QLatin1Char(',')));

    dump.add(QStringLiteral("UndoEvents.count"), static_cast<int>(requireProject()->undoHistory().undoSteps().count()));
    dump.add(QStringLiteral("RedoEvents.count"), static_cast<int>(requireProject()->undoHistory().redoSteps().count()));

    // Buffers of the slice currently in memory
    PixelBuffersLocker pixelsLocker(*requireProject());
    dump.add(QStringLiteral("GA.count"), static_cast<int>(requireProject()->greyArrays().count()));
    for (int i = 0; i < requireProject()->greyArrays().count(); i++)
    {
        dump.add(QStringLiteral("GA[%1]").arg(i), hashImageRows(requireProject()->greyArrays().at(i), requireProject()->geometry().fwidth, requireProject()->geometry().fheight));
    }
    dump.add(QStringLiteral("Masks"), shortHash(requireProject()->masks()));
    dump.add(QStringLiteral("Locks"), shortHash(requireProject()->locks()));
    dump.add(QStringLiteral("dirty.size"), static_cast<int>(requireProject()->dirtyPixels().size()));
    dump.add(QStringLiteral("ColArray"), hashImage(requireProject()->colourArray()));
    dump.add(QStringLiteral("FeaturesByteArray"), shortHash(requireProject()->mlFeatureList()));

    QStringList segmentMap;
    for (int value : std::as_const(requireProject()->segmentMap()))
    {
        segmentMap.append(QString::number(value));
    }
    dump.add(QStringLiteral("SegmentMap"), segmentMap.join(QLatin1Char(',')));
    return dump.lines();
}

QStringList dumpWorkingFiles(const QString &projectRoot)
{
    // The files on disk, so every queued write first
    requireProject()->sliceWriter().flush();
    Dump dump(projectRoot);
    const QString workingDirectory = QDir::fromNativeSeparators(projectRoot) + QLatin1Char('/') + requireProject()->settingsFileName();
    const int maskBytes = requireProject()->geometry().fwidth * requireProject()->geometry().fheight;

    for (int slice = 0; slice < requireProject()->slices().fullFiles.count(); slice++)
    {
        const QString baseName = QFileInfo(requireProject()->slices().fullFiles.at(slice)).completeBaseName();
        const QString prefix = QStringLiteral("Slice[%1].").arg(slice);

        for (int segment = 0; segment < requireProject()->segmentCount(); segment++)
        {
            const QString stem = workingDirectory + QStringLiteral("/s%1_").arg(segment + 1) + baseName;
            QString path = stem + QStringLiteral(".bmp");
            if (!QFile::exists(path))
            {
                path = stem + QStringLiteral(".png");
            }
            QImage grey;
            if (QFile::exists(path) && grey.load(path))
            {
                dump.add(prefix + QStringLiteral("Grey[%1]").arg(segment), hashImageRows(&grey, requireProject()->geometry().fwidth, requireProject()->geometry().fheight));
            }
            else
            {
                dump.add(prefix + QStringLiteral("Grey[%1]").arg(segment), QStringLiteral("missing"));
            }
        }

        const QStringList kinds = {QStringLiteral("m_"), QStringLiteral("l_")};
        for (const QString &kind : kinds)
        {
            const int expected = kind == QStringLiteral("m_") ? maskBytes : maskBytes * 2;
            QFile file(workingDirectory + QLatin1Char('/') + kind + baseName + QStringLiteral(".bmp"));
            QString value = QStringLiteral("missing");
            if (file.exists() && file.size() > 0 && file.open(QIODevice::ReadOnly))
            {
                QByteArray bytes = file.readAll();
                if (bytes.size() != expected)
                {
                    bytes = qUncompress(bytes);
                }
                value = shortHash(bytes);
            }
            dump.add(prefix + (kind == QStringLiteral("m_") ? QStringLiteral("Masks") : QStringLiteral("Locks")), value);
        }
    }
    return dump.lines();
}

bool matchesGolden(const QString &name, const QStringList &actual, QString *report)
{
    const QString goldenPath = QStringLiteral(SPIERS_GOLDEN_DIR) + QLatin1Char('/') + name + QStringLiteral(".txt");

    if (qEnvironmentVariable("SPIERS_UPDATE_GOLDEN") == QStringLiteral("1"))
    {
        QDir().mkpath(QStringLiteral(SPIERS_GOLDEN_DIR));
        QFile file(goldenPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) //not Text: golden files keep LF line ends on Windows too
        {
            *report = QStringLiteral("cannot write golden file ") + goldenPath;
            return false;
        }
        QTextStream stream(&file);
        for (const QString &line : actual)
        {
            stream << line << '\n';
        }
        return true;
    }

    QFile file(goldenPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        *report = QStringLiteral("no golden file ") + goldenPath + QStringLiteral(" - run once with SPIERS_UPDATE_GOLDEN=1 on known-good code");
        return false;
    }
    QStringList expected;
    QTextStream stream(&file);
    while (!stream.atEnd())
    {
        expected.append(stream.readLine());
    }

    if (expected == actual)
    {
        return true;
    }

    const QString actualPath = QCoreApplication::applicationDirPath() + QLatin1Char('/') + name + QStringLiteral(".actual.txt");
    QFile actualFile(actualPath);
    if (actualFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) //LF, like the golden files
    {
        QTextStream out(&actualFile);
        for (const QString &line : actual)
        {
            out << line << '\n';
        }
    }

    QStringList differences;
    const int lineCount = qMax(expected.count(), actual.count());
    for (int i = 0; i < lineCount && differences.count() < 12; i++)
    {
        const QString expectedLine = i < expected.count() ? expected.at(i) : QStringLiteral("<none>");
        const QString actualLine = i < actual.count() ? actual.at(i) : QStringLiteral("<none>");
        if (expectedLine != actualLine)
        {
            differences.append(QStringLiteral("  line %1\n    expected: %2\n    actual:   %3").arg(i + 1).arg(expectedLine, actualLine));
        }
    }
    *report = QStringLiteral("differs from golden %1 (full output in %2):\n%3").arg(goldenPath, actualPath, differences.join(QLatin1Char('\n')));
    return false;
}
