/**
 * @file
 * Source: SpeData taken from and put into the project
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

#include "io/spe/speproject.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/project.h"
#include "project/segment.h"

#include <algorithm>

namespace
{

SpeSegment speSegment(const Segment &segment)
{
    SpeSegment saved;
    saved.name = segment.Name;
    std::copy(segment.Colour, segment.Colour + 3, saved.colour);
    std::copy(segment.LinPercent, segment.LinPercent + 3, saved.linPercent);
    saved.linGlobal = segment.LinGlobal;
    saved.linInvert = segment.LinInvert;
    saved.neighbourBright = segment.NeighbourBright;
    saved.neighbourSparse = segment.NeighbourSparse;
    saved.neighbourSingle = segment.NeighbourSingle;
    saved.polyKall = segment.PolyKall;
    saved.polyOrder = segment.PolyOrder;
    saved.polySparse = segment.PolySparse;
    saved.polyRetries = segment.PolyRetries;
    saved.polyConverge = segment.PolyConverge;
    saved.polyScale = segment.PolyScale;
    saved.polyContrast = segment.PolyContrast;
    saved.rangeBase = segment.RangeBase;
    saved.rangeTop = segment.RangeTop;
    saved.rangeGradient = segment.RangeGradient;
    saved.rangeCenter = segment.RangeCenter;
    std::copy(segment.PolyRedConsts, segment.PolyRedConsts + 10, saved.polyRedConsts);
    std::copy(segment.PolyGreenConsts, segment.PolyGreenConsts + 10, saved.polyGreenConsts);
    std::copy(segment.PolyBlueConsts, segment.PolyBlueConsts + 10, saved.polyBlueConsts);
    saved.listOrder = segment.ListOrder;
    saved.locked = segment.Locked;
    saved.activated = segment.Activated;
    return saved;
}

SpeMask speMask(const Mask &mask)
{
    SpeMask saved;
    saved.name = mask.Name;
    std::copy(mask.ForeColour, mask.ForeColour + 3, saved.foreColour);
    std::copy(mask.BackColour, mask.BackColour + 3, saved.backColour);
    saved.show = mask.Show;
    saved.write = mask.Write;
    saved.contrast = mask.Contrast;
    saved.lock = mask.Lock;
    saved.listOrder = mask.ListOrder;
    return saved;
}

SpeCurve speCurve(const Curve &curve)
{
    SpeCurve saved;
    saved.name = curve.Name;
    std::copy(curve.Colour, curve.Colour + 3, saved.colour);
    saved.closed = curve.Closed;
    saved.filled = curve.Filled;
    saved.segment = curve.Segment;
    saved.listOrder = curve.ListOrder;
    for (const PointList *points : curve.SplinePoints)
    {
        saved.points.append(*points);
    }
    saved.automaticallyInterpolated = curve.AutomaticallyInterpolated;
    saved.automaticStartSlice = curve.AutomaticStartSlice;
    saved.automaticEndSlice = curve.AutomaticEndSlice;
    return saved;
}

SpeOutputObject speOutputObject(const OutputObject &object)
{
    SpeOutputObject saved;
    saved.name = object.Name;
    saved.resample = object.Resample;
    std::copy(object.Colour, object.Colour + 3, saved.colour);
    saved.componentMasks = object.ComponentMasks;
    saved.componentSegments = object.ComponentSegments;
    saved.curveComponents = object.CurveComponents;
    saved.listOrder = object.ListOrder;
    saved.isGroup = object.IsGroup;
    saved.parent = object.Parent;
    saved.key = object.Key;
    saved.show = object.Show;
    saved.merge = object.Merge;
    return saved;
}

void applySegment(Segment &segment, const SpeSegment &saved)
{
    segment.Name = saved.name;
    std::copy(saved.colour, saved.colour + 3, segment.Colour);
    std::copy(saved.linPercent, saved.linPercent + 3, segment.LinPercent);
    segment.LinGlobal = saved.linGlobal;
    segment.LinInvert = saved.linInvert;
    segment.NeighbourBright = saved.neighbourBright;
    segment.NeighbourSparse = saved.neighbourSparse;
    segment.NeighbourSingle = saved.neighbourSingle;
    segment.PolyKall = saved.polyKall;
    segment.PolyOrder = saved.polyOrder;
    segment.PolySparse = saved.polySparse;
    segment.PolyRetries = saved.polyRetries;
    segment.PolyConverge = saved.polyConverge;
    segment.PolyScale = saved.polyScale;
    segment.PolyContrast = saved.polyContrast;
    segment.RangeBase = saved.rangeBase;
    segment.RangeTop = saved.rangeTop;
    segment.RangeGradient = saved.rangeGradient;
    segment.RangeCenter = saved.rangeCenter;
    std::copy(saved.polyRedConsts, saved.polyRedConsts + 10, segment.PolyRedConsts);
    std::copy(saved.polyGreenConsts, saved.polyGreenConsts + 10, segment.PolyGreenConsts);
    std::copy(saved.polyBlueConsts, saved.polyBlueConsts + 10, segment.PolyBlueConsts);
    segment.ListOrder = saved.listOrder;
    segment.Locked = saved.locked;
    segment.Activated = saved.activated;
}

void applyMask(Mask &mask, const SpeMask &saved)
{
    mask.Name = saved.name;
    std::copy(saved.foreColour, saved.foreColour + 3, mask.ForeColour);
    std::copy(saved.backColour, saved.backColour + 3, mask.BackColour);
    mask.Show = saved.show;
    mask.Write = saved.write;
    mask.Contrast = saved.contrast;
    mask.Lock = saved.lock;
    mask.ListOrder = saved.listOrder;
}

/// @p saved into @p curve, made for the project's source slices
void applyCurve(Curve &curve, const SpeCurve &saved)
{
    curve.Name = saved.name;
    std::copy(saved.colour, saved.colour + 3, curve.Colour);
    curve.Closed = saved.closed;
    curve.Filled = saved.filled;
    curve.Segment = saved.segment;
    curve.ListOrder = saved.listOrder;
    for (int slice = 0; slice < saved.points.size() && slice < curve.SplinePoints.size(); slice++)
    {
        *curve.SplinePoints[slice] = saved.points[slice];
    }
    curve.AutomaticallyInterpolated = saved.automaticallyInterpolated;
    curve.AutomaticStartSlice = saved.automaticStartSlice;
    curve.AutomaticEndSlice = saved.automaticEndSlice;
}

void applyOutputObject(OutputObject &object, const SpeOutputObject &saved)
{
    object.Name = saved.name;
    object.Resample = saved.resample;
    std::copy(saved.colour, saved.colour + 3, object.Colour);
    object.ComponentMasks = saved.componentMasks;
    object.ComponentSegments = saved.componentSegments;
    object.CurveComponents = saved.curveComponents;
    object.ListOrder = saved.listOrder;
    object.IsGroup = saved.isGroup;
    object.Parent = saved.parent;
    object.Key = saved.key;
    object.Show = saved.show;
    object.Merge = saved.merge;
}

/// @p file moved into @p folder: the folder and name, whichever separator the file was written with
QString inFolder(const QString &folder, const QString &file)
{
    return folder + file.mid(qMax(file.lastIndexOf("\\"), file.lastIndexOf("/")));
}

}

SpeData speDataFromProject(Project &project)
{
    const ProjectSlices slices = project.slices();
    SpeData data;
    data.settingsFileName = project.settingsFileName();
    data.fileNotes = project.fileNotes();
    data.fileCount = static_cast<int>(slices.fullFiles.count());
    data.currentFile = project.currentFile();
    data.geometry = project.geometry();
    data.display = project.displaySettings();
    data.brush = project.brushSettings();
    data.generation = project.generationSettings();
    data.options = project.editingOptions();
    data.panels = project.panelSettings();
    data.output = project.outputSettings();
    data.currentMode = project.currentMode();
    data.currentSegment = project.currentSegment();
    data.currentRightSegment = project.currentRightSegment();
    data.sampleArraySize = project.sampleArraySize();
    data.sampleArray = project.sampleArray();
    data.maxUsedMask = project.maxUsedMask();
    data.selectedMask = project.selectedMask();
    data.selectedRightMask = project.selectedRightMask();
    data.selectedCurve = project.selectedCurve();
    data.curveCount = project.curveCount();
    data.outputObjectsCount = project.outputObjectsCount();
    data.segmentCount = project.segmentCount();
    data.pixPerMM = project.pixPerMM();
    data.slicePerMM = project.slicePerMM();
    data.files = slices.fullFiles;
    data.stretches = slices.fullStretches;
    data.zsparsity = slices.zsparsity;
    data.notes = project.notes();
    data.windowLayout = project.windowLayout();
    data.ml = project.mlSettings();
    data.mlFeatureList = project.mlFeatureList();
    data.keptChunks = project.keptSpeChunks();
    for (const Segment *segment : project.segments())
    {
        data.segments.append(speSegment(*segment));
    }
    for (const Mask *mask : project.maskSettings())
    {
        data.masks.append(speMask(*mask));
    }
    for (const Curve *curve : project.curves())
    {
        data.curves.append(speCurve(*curve));
    }
    for (const OutputObject *object : project.outputObjects())
    {
        data.outputObjects.append(speOutputObject(*object));
    }
    return data;
}

void applySpeData(Project &project, const SpeData &data, const QString &speFolder)
{
    project.setFileNotes(data.fileNotes);
    project.setCurrentFile(data.currentFile);
    project.updateGeometry([&data](ProjectGeometry &geometry)
    {
        geometry.cwidth = data.geometry.cwidth;
        geometry.cheight = data.geometry.cheight;
        geometry.colMonoScale = data.geometry.colMonoScale;
        geometry.fwidth = data.geometry.fwidth;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(data.geometry.fwidth); // in step with fwidth for every reader
        geometry.fheight = data.geometry.fheight;
    });
    project.updateDisplaySettings([&data](ProjectDisplaySettings &display)
    {
        display = data.display;
    });
    project.updateGenerationSettings([&data](ProjectGenerationSettings &generation)
    {
        generation = data.generation;
    });
    project.updateBrushSettings([&data](ProjectBrushSettings &brush)
    {
        brush = data.brush;
    });
    project.updateEditingOptions([&data](ProjectEditingOptions &options)
    {
        options = data.options;
    });
    project.updatePanelSettings([&data](ProjectPanelSettings &panels)
    {
        panels = data.panels;
    });
    project.setOutputSettings(data.output);
    project.setCurrentMode(data.currentMode);
    project.setCurrentSegment(data.currentSegment);
    project.setCurrentRightSegment(data.currentRightSegment);
    project.setSelectedMask(data.selectedMask);
    project.setMaxUsedMask(data.maxUsedMask);
    project.setSampleArraySize(data.sampleArraySize);
    project.setSampleArray(data.sampleArray);
    project.setSelectedRightMask(data.selectedRightMask);
    project.setSelectedCurve(data.selectedCurve);
    project.setCurveCount(data.curveCount);
    project.setOutputObjectsCount(data.outputObjectsCount);
    project.setPixPerMM(data.pixPerMM);
    project.setSlicePerMM(data.slicePerMM);
    project.setSegmentCount(data.segmentCount);

    // The slice files beside the .spe (Linux does not like backslashes), then the working slices
    QStringList files;
    for (const QString &file : data.files)
    {
        files.append(inFolder(speFolder, file).replace("\\", "/"));
    }
    project.updateSlices([&](ProjectSlices &slices)
    {
        slices.fileCount = data.fileCount;
        slices.fullFiles = files;
        slices.files.clear();
        for (const QString &file : files)
        {
            slices.files.append(inFolder(speFolder, file));
        }
        slices.fullStretches = data.stretches;
        slices.zsparsity = data.zsparsity;
        if (slices.zsparsity > 1)
        {
            slices.files.clear();
            for (int i = 0; i < slices.fullFiles.count(); i += slices.zsparsity)
            {
                slices.files.append(slices.fullFiles[i]);
            }
            slices.fileCount = static_cast<int>(slices.files.count());
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else
        {
            slices.stretches = slices.fullStretches;
        }
    });

    qDeleteAll(project.takeSegments());
    for (const SpeSegment &saved : data.segments)
    {
        Segment *segment = new Segment(project, "Default");
        project.addSegment(segment);
        applySegment(*segment, saved);
    }
    qDeleteAll(project.takeMaskSettings());
    for (const SpeMask &saved : data.masks)
    {
        Mask *mask = new Mask(project, "Default");
        project.addMaskSetting(mask);
        applyMask(*mask, saved);
    }
    qDeleteAll(project.takeCurves());
    for (const SpeCurve &saved : data.curves)
    {
        Curve *curve = new Curve(project, "Default");
        project.addCurve(curve);
        applyCurve(*curve, saved);
    }
    qDeleteAll(project.takeOutputObjects());
    for (const SpeOutputObject &saved : data.outputObjects)
    {
        OutputObject *object = new OutputObject(project, "Default");
        project.addOutputObject(object);
        applyOutputObject(*object, saved);
    }

    project.setWindowLayout(data.windowLayout); // setUpGUIFromSettings() restores it
    project.setNotes(data.notes);
    project.setMlSettings(data.ml);             // setUpGUIFromSettings() shows them
    project.setMlFeatureList(data.mlFeatureList);
    project.setKeptSpeChunks(data.keptChunks);
}

int dropMasksPastTheLimit(SpeData &data)
{
    const int held = data.masks.count();
    if (held <= MAX_MASKS) return 0;
    data.masks.resize(MAX_MASKS);
    data.maxUsedMask = MAX_MASKS - 1;
    if (data.selectedMask >= MAX_MASKS) data.selectedMask = 0;
    for (SpeOutputObject &object : data.outputObjects)
    {
        for (int i = object.componentMasks.count() - 1; i >= 0; i--)
        {
            if (object.componentMasks.at(i) < MAX_MASKS) continue;
            object.componentMasks.removeAt(i);
            if (i < object.componentSegments.count()) object.componentSegments.removeAt(i);
        }
    }
    return held;
}
