/**
 * @file
 * Source: The .spe file format: SpeData written to and read from a stream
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

#include "io/spe/speformat.h"
#include "app/logging.h"

#include <QIODevice>
#include <QTimeZone>
#include <QtDebug>

/// Marks the curve interpolation block at the end of the tail (version 4): "CAUT"
static constexpr quint32 CURVE_AUTOMATION_MAGIC = 0x43415554;

void setUpSpeStream(QDataStream &stream)
{
    stream.setVersion(QDataStream::Qt_4_3);
    stream.setByteOrder(QDataStream::LittleEndian);
}

namespace {

// ---- The header ----

void writeHeader(QDataStream &out, const SpeData &data)
{
    out << QString(SPE_FILE_TEXT);
    out << data.version;
    out << data.settingsFileName;
}

// (readSpeHeader() reads the text and version; readSpe() starts with the name)

// ---- The fixed part: settings ----

void writeSettings(QDataStream &out, const SpeData &data)
{
    out << data.fileNotes;
    out << data.fileCount;
    out << data.currentFile << data.geometry.cwidth << data.geometry.cheight;
    out << data.geometry.fwidth << data.geometry.fheight;
    out << static_cast<int>(data.display.zoom) << data.geometry.colMonoScale << data.display.transparency; // the whole zoom is in the tail
    out << data.display.contrastMin << data.display.contrastMax;
    out << data.generation.hiddenMasksLocked;
    out << data.brush.segmentAppliesMasks;
    out << data.options.segmentsLocked;
    out << data.options.curveMarkersAsCrosses << data.options.curveShapeLocked;
    out << static_cast<int>(data.currentMode) << data.currentSegment << data.currentRightSegment;
    out << data.brush.size << data.brush.brightenUp << data.brush.brightenDown;
    out << data.brush.brightenSoft << data.display.lastTransparency << data.display.showThreshold << data.display.showMasks;
    out << data.display.showSegments << data.sampleArraySize << data.maxUsedMask << data.selectedMask;
    out << data.selectedRightMask << data.selectedCurve << data.curveCount << data.outputObjectsCount;
    out << data.pixPerMM << data.slicePerMM << data.display.skewDown << data.display.skewLeft;
    out << data.output.firstOutputFile << data.output.lastOutputFile << data.output.maxTriangles;
    out << data.generation.rangeHardFill << data.generation.rangeSelectedOnly << data.output.mirroring;
    out << data.output.pixelSensitivity << data.output.xyDownsample << data.output.zDownsample << data.brush.square;
    out << data.segmentCount;
    out.writeRawData(data.sampleArray.constData(), data.sampleArraySize * 4);
}

void readSettings(QDataStream &in, SpeData &data)
{
    int wholeZoom = 0;
    int currentMode = 0;
    in >> data.fileNotes;
    in >> data.fileCount;
    in >> data.currentFile >> data.geometry.cwidth >> data.geometry.cheight;
    in >> data.geometry.fwidth >> data.geometry.fheight;
    in >> wholeZoom >> data.geometry.colMonoScale >> data.display.transparency; // the whole zoom is in the tail
    in >> data.display.contrastMin >> data.display.contrastMax;
    in >> data.generation.hiddenMasksLocked;
    in >> data.brush.segmentAppliesMasks;
    in >> data.options.segmentsLocked;
    in >> data.options.curveMarkersAsCrosses >> data.options.curveShapeLocked;
    in >> currentMode >> data.currentSegment >> data.currentRightSegment;
    data.currentMode = static_cast<EditMode>(currentMode);
    in >> data.brush.size >> data.brush.brightenUp >> data.brush.brightenDown;
    in >> data.brush.brightenSoft >> data.display.lastTransparency >> data.display.showThreshold >> data.display.showMasks;
    in >> data.display.showSegments >> data.sampleArraySize >> data.maxUsedMask >> data.selectedMask;
    in >> data.selectedRightMask >> data.selectedCurve >> data.curveCount >> data.outputObjectsCount;
    in >> data.pixPerMM >> data.slicePerMM >> data.display.skewDown >> data.display.skewLeft;
    in >> data.output.firstOutputFile >> data.output.lastOutputFile >> data.output.maxTriangles;
    in >> data.generation.rangeHardFill >> data.generation.rangeSelectedOnly >> data.output.mirroring;
    in >> data.output.pixelSensitivity >> data.output.xyDownsample >> data.output.zDownsample >> data.brush.square;
    in >> data.segmentCount;
    data.sampleArray.resize(data.sampleArraySize * 4);
    in.readRawData(data.sampleArray.data(), data.sampleArraySize * 4);
}

// ---- The fixed part: slice files ----

void writeFiles(QDataStream &out, const SpeData &data)
{
    for (const QString &file : data.files)
    {
        out << file;
    }
}

/// The file names as stored (absolute, from where the file was written): applySpeData() moves them beside the .spe
void readFiles(QDataStream &in, SpeData &data)
{
    data.files.clear();
    for (int i = 0; i < data.fileCount; i++)
    {
        QString file;
        in >> file;
        data.files.append(file);
    }
}

// ---- The fixed part: segments ----

void writeSegment(QDataStream &out, const SpeSegment &segment)
{
    out << segment.name;
    out << segment.colour[0] << segment.colour[1] << segment.colour[2];
    out << segment.linPercent[0] << segment.linPercent[1] << segment.linPercent[2];
    out << segment.linGlobal << segment.linInvert << segment.neighbourBright << segment.neighbourSparse;
    out << segment.neighbourSingle << segment.polyKall << static_cast<double>(segment.polyOrder) << segment.polySparse;
    out << segment.polyRetries << segment.polyConverge << segment.polyScale << segment.polyContrast;
    out << segment.rangeBase << segment.rangeTop << segment.rangeGradient << segment.rangeCenter;
    for (double constant : segment.polyRedConsts)
    {
        out << constant;
    }
    for (double constant : segment.polyGreenConsts)
    {
        out << constant;
    }
    for (double constant : segment.polyBlueConsts)
    {
        out << constant;
    }
    out << segment.listOrder;
    out << segment.locked;
    out << segment.activated;
}

SpeSegment readSegment(QDataStream &in)
{
    SpeSegment segment;
    double polyOrder = 0.0;
    in >> segment.name;
    in >> segment.colour[0] >> segment.colour[1] >> segment.colour[2];
    in >> segment.linPercent[0] >> segment.linPercent[1] >> segment.linPercent[2];
    in >> segment.linGlobal >> segment.linInvert >> segment.neighbourBright >> segment.neighbourSparse;
    in >> segment.neighbourSingle >> segment.polyKall >> polyOrder >> segment.polySparse;
    segment.polyOrder = qRound(polyOrder);
    in >> segment.polyRetries >> segment.polyConverge >> segment.polyScale >> segment.polyContrast;
    in >> segment.rangeBase >> segment.rangeTop >> segment.rangeGradient >> segment.rangeCenter;
    for (double &constant : segment.polyRedConsts)
    {
        in >> constant;
    }
    for (double &constant : segment.polyGreenConsts)
    {
        in >> constant;
    }
    for (double &constant : segment.polyBlueConsts)
    {
        in >> constant;
    }
    in >> segment.listOrder;
    in >> segment.locked;
    in >> segment.activated;
    return segment;
}

// ---- The fixed part: masks ----

void writeMask(QDataStream &out, const SpeMask &mask)
{
    out << mask.name;
    out << mask.foreColour[0] << mask.foreColour[1] << mask.foreColour[2];
    out << mask.backColour[0] << mask.backColour[1] << mask.backColour[2];
    out << mask.show << mask.write << mask.contrast << mask.lock;
    out << mask.listOrder;
}

SpeMask readMask(QDataStream &in)
{
    SpeMask mask;
    in >> mask.name;
    in >> mask.foreColour[0] >> mask.foreColour[1] >> mask.foreColour[2];
    in >> mask.backColour[0] >> mask.backColour[1] >> mask.backColour[2];
    // Early versions wrote very large values for the third colour
    mask.backColour[2] = qMin(mask.backColour[2], 255);
    mask.foreColour[2] = qMin(mask.foreColour[2], 255);
    in >> mask.show >> mask.write >> mask.contrast >> mask.lock;
    in >> mask.listOrder;
    return mask;
}

// ---- The fixed part: curves ----

/// @p curve with its points on the first @p sliceCount slices (the source slices)
void writeCurve(QDataStream &out, const SpeCurve &curve, int sliceCount)
{
    out << curve.name;
    out << curve.colour[0] << curve.colour[1] << curve.colour[2];
    out << curve.closed << curve.filled << curve.segment;
    out << curve.listOrder;
    for (int slice = 0; slice < sliceCount; slice++)
    {
        const PointList &points = curve.points[slice];
        out << points.count;
        for (int node = 0; node < points.count; node++)
        {
            out << points.x[node];
            out << points.y[node];
        }
    }
}

/// A curve with its points on @p sliceCount slices
SpeCurve readCurve(QDataStream &in, int sliceCount)
{
    SpeCurve curve;
    in >> curve.name;
    in >> curve.colour[0] >> curve.colour[1] >> curve.colour[2];
    // Early versions wrote very large values for the third colour
    curve.colour[2] = qMin(curve.colour[2], 255);
    in >> curve.closed >> curve.filled >> curve.segment;
    in >> curve.listOrder;
    for (int slice = 0; slice < sliceCount; slice++)
    {
        PointList points;
        in >> points.count;
        for (int node = 0; node < points.count; node++)
        {
            double value = 0.0;
            in >> value;
            points.x.append(value);
            in >> value;
            points.y.append(value);
        }
        curve.points.append(points);
    }
    return curve;
}

// ---- The fixed part: output objects ----

void writeOutputObject(QDataStream &out, const SpeOutputObject &object)
{
    out << object.name;
    out << object.resample;
    out << object.colour[0] << object.colour[1] << object.colour[2];
    out << static_cast<int>(object.componentMasks.count());
    out << static_cast<int>(object.componentSegments.count());
    out << static_cast<int>(object.curveComponents.count());
    for (int mask : object.componentMasks)
    {
        out << mask;
    }
    for (int segment : object.componentSegments)
    {
        out << segment;
    }
    for (int curve : object.curveComponents)
    {
        out << curve;
    }
    out << object.listOrder;
    out << object.isGroup;
    out << object.parent;
    out << object.key;
    out << object.show;
    out << object.merge;
}

SpeOutputObject readOutputObject(QDataStream &in)
{
    SpeOutputObject object;
    int maskCount = 0;
    int segmentCount = 0;
    int curveCount = 0;
    in >> object.name;
    in >> object.resample;
    in >> object.colour[0] >> object.colour[1] >> object.colour[2];
    in >> maskCount;
    in >> segmentCount;
    in >> curveCount;
    for (int i = 0; i < maskCount; i++)
    {
        int mask = 0;
        in >> mask;
        object.componentMasks.append(mask);
    }
    for (int i = 0; i < segmentCount; i++)
    {
        int segment = 0;
        in >> segment;
        object.componentSegments.append(segment);
    }
    for (int i = 0; i < curveCount; i++)
    {
        int curve = 0;
        in >> curve;
        object.curveComponents.append(curve);
    }
    in >> object.listOrder;
    in >> object.isGroup;
    in >> object.parent;
    in >> object.key;
    in >> object.show;
    in >> object.merge;
    return object;
}

// ---- The fixed part: window layout and panels ----

void writeLayout(QDataStream &out, const SpeData &data)
{
    out << data.windowLayout;
    out << data.panels.showGeneration;
    out << data.panels.showMasks;
    out << data.panels.showSegments;
    out << data.panels.showCurves;
    out << data.panels.showOutput;
    out << data.panels.showToolbox;
    out << data.panels.showSliceSelector;
}

void readLayout(QDataStream &in, SpeData &data)
{
    in >> data.windowLayout;
    in >> data.panels.showGeneration;
    in >> data.panels.showMasks;
    in >> data.panels.showSegments;
    in >> data.panels.showCurves;
    in >> data.panels.showOutput;
    in >> data.panels.showToolbox;
    in >> data.panels.showSliceSelector;
}

// ---- The tail, in the order it grew ----

/**
 *
 * One field of the tail: how it is written and read, and what a file that
 * ends before it means (nothing: the value is kept). Fields that always go
 * together (a list, the radial correction) are one entry.
 *
 **/
struct TailField
{
    void (*write)(QDataStream &out, const SpeData &data);
    void (*read)(QDataStream &in, SpeData &data);
    void (*absent)(SpeData &data);
};

/// Reads the curve interpolation block (version 4) into the curves; drops what does not fit them
void readCurveAutomation(QDataStream &in, SpeData &data);

/// Clears the curve interpolation data of every curve
void clearCurveAutomation(SpeData &data);

/// Clears the curve interpolation data of @p curve
void clearCurveAutomation(SpeCurve &curve);

/**
 *
 * The tail. Closed: new data goes in a chunk (see speformat.h), never in
 * a new entry here, which builds that know the chunk area would read as
 * its marker.
 *
 **/
const TailField TAIL_FIELDS[] =
{
    {
        [](QDataStream &out, const SpeData &data) { out << data.panels.showHistogram; },
        [](QDataStream &in, SpeData &data) { in >> data.panels.showHistogram; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.panels.histogramSelectedOnly; },
        [](QDataStream &in, SpeData &data) { in >> data.panels.histogramSelectedOnly; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.options.curveShapeLocked; }, // also in the fixed part
        [](QDataStream &in, SpeData &data) { in >> data.options.curveShapeLocked; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.options.masksMoveBack; },
        [](QDataStream &in, SpeData &data) { in >> data.options.masksMoveBack; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.options.masksMoveForward; },
        [](QDataStream &in, SpeData &data) { in >> data.options.masksMoveForward; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.panels.showInfo; },
        [](QDataStream &in, SpeData &data) { in >> data.panels.showInfo; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.display.zoom; },
        [](QDataStream &in, SpeData &data) { in >> data.display.zoom; }, // see readTail() for a zoom of 0.1
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.display.showSlicePosition; },
        [](QDataStream &in, SpeData &data) { in >> data.display.showSlicePosition; },
        nullptr
    },
    {
        // The position of every source slice
        [](QDataStream &out, const SpeData &data)
        {
            for (double stretch : data.stretches)
            {
                out << stretch;
            }
        },
        [](QDataStream &in, SpeData &data)
        {
            data.stretches.clear();
            for (int i = 0; i < data.fileCount; i++)
            {
                double stretch = 0.0;
                in >> stretch;
                data.stretches.append(stretch);
            }
        },
        [](SpeData &data) { data.stretches.clear(); }
    },
    {
        // Files from before z sampling use every slice; a stored 0 (never valid) is read as 1
        [](QDataStream &out, const SpeData &data) { out << data.zsparsity; },
        [](QDataStream &in, SpeData &data)
        {
            in >> data.zsparsity;
            data.zsparsity = qMax(1, data.zsparsity);
        },
        [](SpeData &data) { data.zsparsity = 1; }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.brush.threeD; },
        [](QDataStream &in, SpeData &data) { in >> data.brush.threeD; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.brush.sizeY; },
        [](QDataStream &in, SpeData &data) { in >> data.brush.sizeY; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.brush.sizeZ; },
        [](QDataStream &in, SpeData &data) { in >> data.brush.sizeZ; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.display.yaw; },
        [](QDataStream &in, SpeData &data) { in >> data.display.yaw; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.display.pitch; },
        [](QDataStream &in, SpeData &data) { in >> data.display.pitch; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.display.roll; },
        [](QDataStream &in, SpeData &data) { in >> data.display.roll; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.notes; },
        [](QDataStream &in, SpeData &data) { in >> data.notes; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.lceBoost; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.lceBoost; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.lceRadius; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.lceRadius; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.lceAdjust; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.lceAdjust; },
        nullptr
    },
    {
        // The radial correction: centre, radius, adjustment. A centre x of -1 means none: the values are kept
        [](QDataStream &out, const SpeData &data)
        {
            out << data.generation.radialCentreX;
            out << data.generation.radialCentreY;
            out << data.generation.radialRadius;
            out << data.generation.radialAdjust;
        },
        [](QDataStream &in, SpeData &data)
        {
            int centreX = -1;
            int centreY = data.generation.radialCentreY;
            int radius = data.generation.radialRadius;
            int adjust = data.generation.radialAdjust;
            in >> centreX;
            if (!in.atEnd())
            {
                in >> centreY;
            }
            if (!in.atEnd())
            {
                in >> radius;
            }
            if (!in.atEnd())
            {
                in >> adjust;
            }
            if (centreX != -1)
            {
                data.generation.radialCentreX = centreX;
                data.generation.radialCentreY = centreY;
                data.generation.radialRadius = radius;
                data.generation.radialAdjust = adjust;
            }
        },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.gradientDensity; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.gradientDensity; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.gradientMaxDist; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.gradientMaxDist; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.gradientMaxDistValue; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.gradientMaxDistValue; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.gradientMinDist; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.gradientMinDist; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.generation.gradientMinDistValue; },
        [](QDataStream &in, SpeData &data) { in >> data.generation.gradientMinDistValue; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.brush.segmentAppliesLocks; },
        [](QDataStream &in, SpeData &data) { in >> data.brush.segmentAppliesLocks; },
        nullptr
    },
    // The machine-learning settings: one not in the file is not known; one not known is written as the control's default
    {
        [](QDataStream &out, const SpeData &data) { out << data.ml.incrementalSampling.value_or(false); },
        [](QDataStream &in, SpeData &data)
        {
            bool value = false;
            in >> value;
            data.ml.incrementalSampling = value;
        },
        [](SpeData &data) { data.ml.incrementalSampling.reset(); }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.ml.samplePercent.value_or(100); },
        [](QDataStream &in, SpeData &data)
        {
            int value = 0;
            in >> value;
            data.ml.samplePercent = value;
        },
        [](SpeData &data) { data.ml.samplePercent.reset(); }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.ml.treeDepth.value_or(10); },
        [](QDataStream &in, SpeData &data)
        {
            int value = 0;
            in >> value;
            data.ml.treeDepth = value;
        },
        [](SpeData &data) { data.ml.treeDepth.reset(); }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.ml.treeCount.value_or(50); },
        [](QDataStream &in, SpeData &data)
        {
            int value = 0;
            in >> value;
            data.ml.treeCount = value;
        },
        [](SpeData &data) { data.ml.treeCount.reset(); }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.ml.minSampleCount.value_or(2); },
        [](QDataStream &in, SpeData &data)
        {
            int value = 0;
            in >> value;
            data.ml.minSampleCount = value;
        },
        [](SpeData &data) { data.ml.minSampleCount.reset(); }
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.mlFeatureList; },
        [](QDataStream &in, SpeData &data) { in >> data.mlFeatureList; },
        nullptr
    },
    {
        [](QDataStream &out, const SpeData &data) { out << data.panels.show3DPreview; },
        [](QDataStream &in, SpeData &data) { in >> data.panels.show3DPreview; },
        [](SpeData &data) { data.panels.show3DPreview = true; } // older files show the 3D preview
    },
    {
        // Version 4: the curve interpolation block (only version 4 files and newer have it)
        [](QDataStream &out, const SpeData &data)
        {
            out << CURVE_AUTOMATION_MAGIC;
            out << static_cast<quint32>(data.curves.size());
            for (const SpeCurve &curve : data.curves)
            {
                out << curve.automaticallyInterpolated;
                out << curve.automaticStartSlice;
                out << curve.automaticEndSlice;
                out << static_cast<quint32>(curve.points.size());
                for (const PointList &points : curve.points)
                {
                    out << points.fixed;
                }
            }
        },
        readCurveAutomation,
        nullptr
    },
};

void writeTail(QDataStream &out, const SpeData &data)
{
    for (const TailField &field : TAIL_FIELDS)
    {
        field.write(out, data);
    }
}

void readTail(QDataStream &in, SpeData &data)
{
    for (const TailField &field : TAIL_FIELDS)
    {
        if (!in.atEnd())
        {
            field.read(in, data);
        }
        else if (field.absent != nullptr)
        {
            field.absent(data);
        }
    }
    if (data.display.zoom == 0.1 && data.version <= 2)
    {
        data.display.zoom = 1.0; // versions up to 2 saved some zooms wrongly as 0.1
    }
}

void clearCurveAutomation(SpeCurve &curve)
{
    curve.automaticallyInterpolated = false;
    curve.automaticStartSlice = -1;
    curve.automaticEndSlice = -1;
    for (PointList &points : curve.points)
    {
        points.fixed.clear();
    }
}

void clearCurveAutomation(SpeData &data)
{
    for (SpeCurve &curve : data.curves)
    {
        clearCurveAutomation(curve);
    }
}

/// Whether @p curve's interpolation data fits its points: start before end, the same nodes on every managed slice, the ends fixed
bool curveAutomationFits(const SpeCurve &curve)
{
    if (!curve.automaticallyInterpolated)
    {
        return true;
    }
    if (curve.automaticStartSlice < 0 || curve.automaticStartSlice >= curve.automaticEndSlice || curve.automaticEndSlice >= curve.points.size())
    {
        return false;
    }
    const int nodeCount = curve.points[curve.automaticStartSlice].count;
    if (nodeCount <= 0)
    {
        return false;
    }
    for (int slice = curve.automaticStartSlice; slice <= curve.automaticEndSlice; slice++)
    {
        const PointList &points = curve.points[slice];
        if (points.count != nodeCount || points.fixed.size() != nodeCount)
        {
            return false;
        }
    }
    return !curve.points[curve.automaticStartSlice].fixed.contains(char(0)) && !curve.points[curve.automaticEndSlice].fixed.contains(char(0));
}

void readCurveAutomation(QDataStream &in, SpeData &data)
{
    if (data.version < 4)
    {
        return;
    }
    quint32 magic = 0;
    quint32 storedCurveCount = 0;
    in >> magic;
    in >> storedCurveCount;
    if (magic != CURVE_AUTOMATION_MAGIC || storedCurveCount != static_cast<quint32>(data.curves.size()))
    {
        qCWarning(lcIo) << "Ignoring incompatible automatic curve metadata";
        return;
    }
    bool metadataValid = true;
    for (SpeCurve &curve : data.curves)
    {
        quint32 storedSliceCount = 0;
        in >> curve.automaticallyInterpolated;
        in >> curve.automaticStartSlice;
        in >> curve.automaticEndSlice;
        in >> storedSliceCount;
        if (in.status() != QDataStream::Ok || storedSliceCount != static_cast<quint32>(curve.points.size()))
        {
            metadataValid = false;
            break;
        }
        for (PointList &points : curve.points)
        {
            in >> points.fixed;
        }
        if (in.status() != QDataStream::Ok || !curveAutomationFits(curve))
        {
            qCWarning(lcIo) << "Ignoring invalid automatic curve metadata for" << curve.name;
            clearCurveAutomation(curve);
        }
    }
    if (!metadataValid)
    {
        qCWarning(lcIo) << "Ignoring truncated or incompatible automatic curve metadata";
        clearCurveAutomation(data);
    }
}

}

/**
 *
 * The chunk area: SPE_CHUNK_AREA_MARKER and every chunk, written only when
 * there is one, so a file with none is as builds before chunks wrote it.
 *
 **/
static void writeChunks(QDataStream &out, const SpeData &data)
{
    if (data.keptChunks.isEmpty() && data.healthChecks.isEmpty())
    {
        return;
    }
    out << static_cast<quint32>(SPE_CHUNK_AREA_MARKER);
    if (!data.healthChecks.isEmpty())
    {
        QByteArray payload;
        QDataStream checks(&payload, QIODevice::WriteOnly);
        setUpSpeStream(checks);
        checks << static_cast<quint32>(data.healthChecks.size());
        for (const ProjectHealthCheck &check : data.healthChecks)
        {
            checks << check.name;
            checks << static_cast<qint32>(check.version);
            checks << check.passed;
            checks << static_cast<qint64>(check.when.isValid() ? check.when.toMSecsSinceEpoch() : -1);
        }
        out << static_cast<quint32>(SPE_CHUNK_HEALTH_CHECKS);
        out << static_cast<quint32>(payload.size());
        out.writeRawData(payload.constData(), static_cast<int>(payload.size()));
    }
    for (const SpeChunk &chunk : data.keptChunks)
    {
        out << chunk.id;
        out << static_cast<quint32>(chunk.payload.size());
        out.writeRawData(chunk.payload.constData(), static_cast<int>(chunk.payload.size()));
    }
}

/**
 *
 * Reads the chunk area, if the file has one. Each chunk's bytes are read
 * whole before anything looks inside them, so a chunk that is wrong or
 * unknown cannot upset the rest. Stops without a word at anything that is
 * not a chunk area (a curve interpolation block that was not read whole
 * leaves the stream elsewhere) or at a chunk cut short.
 *
 **/
/// The checks in the payload of chunk SPE_CHUNK_HEALTH_CHECKS; stops at the first that is not whole
static QList<ProjectHealthCheck> readHealthChecks(const QByteArray &payload)
{
    QList<ProjectHealthCheck> checks;
    QDataStream in(payload);
    setUpSpeStream(in);
    quint32 count = 0;
    in >> count;
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; i++)
    {
        ProjectHealthCheck check;
        qint32 version = 0;
        qint64 when = -1;
        in >> check.name;
        in >> version;
        in >> check.passed;
        in >> when;
        if (in.status() != QDataStream::Ok)
        {
            break;
        }
        check.version = version;
        check.when = when < 0 ? QDateTime() : QDateTime::fromMSecsSinceEpoch(when, QTimeZone::UTC);
        checks.append(check);
    }
    return checks;
}

static void readChunks(QDataStream &in, SpeData &data)
{
    data.keptChunks.clear();
    data.healthChecks.clear();
    if (in.atEnd())
    {
        return;
    }
    quint32 marker = 0;
    in >> marker;
    if (in.status() != QDataStream::Ok || marker != SPE_CHUNK_AREA_MARKER)
    {
        return;
    }
    QList<quint32> seenIds;
    while (!in.atEnd())
    {
        quint32 id = 0;
        quint32 length = 0;
        in >> id;
        in >> length;
        if (in.status() != QDataStream::Ok || length > static_cast<quint64>(in.device()->bytesAvailable()))
        {
            return;
        }
        QByteArray payload(static_cast<qsizetype>(length), Qt::Uninitialized);
        if (in.readRawData(payload.data(), static_cast<int>(length)) != static_cast<int>(length))
        {
            return;
        }
        if (seenIds.contains(id))
        {
            continue; // the first of the same id is used
        }
        seenIds.append(id);
        // A known id is read here, from its own stream (setUpSpeStream()) if it has bytes, before the copy-safe
        // branch so it never lands in keptChunks
        if (id == SPE_CHUNK_HEALTH_CHECKS)
        {
            data.healthChecks = readHealthChecks(payload);
            continue;
        }
        if ((id & SPE_CHUNK_COPY_SAFE) != 0)
        {
            data.keptChunks.append({id, payload});
        }
    }
}

void writeSpe(QDataStream &out, const SpeData &data)
{
    writeHeader(out, data);
    writeSettings(out, data);
    writeFiles(out, data);
    for (const SpeSegment &segment : data.segments)
    {
        writeSegment(out, segment);
    }
    for (const SpeMask &mask : data.masks)
    {
        writeMask(out, mask);
    }
    for (const SpeCurve &curve : data.curves)
    {
        writeCurve(out, curve, data.fileCount);
    }
    for (const SpeOutputObject &object : data.outputObjects)
    {
        writeOutputObject(out, object);
    }
    writeLayout(out, data);
    writeTail(out, data);
    writeChunks(out, data);
}

bool readSpeHeader(QDataStream &in, int &version)
{
    QString text;
    in >> text;
    if (text != QStringLiteral(SPE_FILE_TEXT))
    {
        return false;
    }
    in >> version;
    return true;
}

void readSpe(QDataStream &in, SpeData &data)
{
    in >> data.settingsFileName;
    readSettings(in, data);
    readFiles(in, data);
    data.segments.clear();
    for (int i = 0; i < data.segmentCount; i++)
    {
        data.segments.append(readSegment(in));
    }
    data.masks.clear();
    for (int i = 0; i <= data.maxUsedMask; i++)
    {
        data.masks.append(readMask(in));
    }
    data.curves.clear();
    for (int i = 0; i < data.curveCount; i++)
    {
        data.curves.append(readCurve(in, data.fileCount));
    }
    data.outputObjects.clear();
    for (int i = 0; i < data.outputObjectsCount; i++)
    {
        data.outputObjects.append(readOutputObject(in));
    }
    readLayout(in, data);
    readTail(in, data);
    readChunks(in, data);
}
