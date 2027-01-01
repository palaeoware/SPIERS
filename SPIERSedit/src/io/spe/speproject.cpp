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

namespace {

SpeSegment speSegment(const Segment &segment)
{
    SpeSegment saved;
    saved.name = segment.name;
    std::copy(segment.colour, segment.colour + 3, saved.colour);
    std::copy(segment.linPercent, segment.linPercent + 3, saved.linPercent);
    saved.linGlobal = segment.linGlobal;
    saved.linInvert = segment.linInvert;
    saved.neighbourBright = segment.neighbourBright;
    saved.neighbourSparse = segment.neighbourSparse;
    saved.neighbourSingle = segment.neighbourSingle;
    saved.polyKall = segment.polyKall;
    saved.polyOrder = segment.polyOrder;
    saved.polySparse = segment.polySparse;
    saved.polyRetries = segment.polyRetries;
    saved.polyConverge = segment.polyConverge;
    saved.polyScale = segment.polyScale;
    saved.polyContrast = segment.polyContrast;
    saved.rangeBase = segment.rangeBase;
    saved.rangeTop = segment.rangeTop;
    saved.rangeGradient = segment.rangeGradient;
    saved.rangeCenter = segment.rangeCenter;
    std::copy(segment.polyRedConsts, segment.polyRedConsts + 10, saved.polyRedConsts);
    std::copy(segment.polyGreenConsts, segment.polyGreenConsts + 10, saved.polyGreenConsts);
    std::copy(segment.polyBlueConsts, segment.polyBlueConsts + 10, saved.polyBlueConsts);
    saved.listOrder = segment.listOrder;
    saved.locked = segment.locked;
    saved.activated = segment.activated;
    return saved;
}

SpeMask speMask(const Mask &mask)
{
    SpeMask saved;
    saved.name = mask.name;
    std::copy(mask.foreColour, mask.foreColour + 3, saved.foreColour);
    std::copy(mask.backColour, mask.backColour + 3, saved.backColour);
    saved.show = mask.show;
    saved.write = mask.write;
    saved.contrast = mask.contrast;
    saved.lock = mask.lock;
    saved.listOrder = mask.listOrder;
    return saved;
}

SpeCurve speCurve(const Curve &curve)
{
    SpeCurve saved;
    saved.name = curve.name;
    std::copy(curve.colour, curve.colour + 3, saved.colour);
    saved.closed = curve.closed;
    saved.filled = curve.filled;
    saved.segment = curve.segment;
    saved.listOrder = curve.listOrder;
    for (const PointList *points : curve.splinePoints)
    {
        saved.points.append(*points);
    }
    saved.automaticallyInterpolated = curve.automaticallyInterpolated;
    saved.automaticStartSlice = curve.automaticStartSlice;
    saved.automaticEndSlice = curve.automaticEndSlice;
    return saved;
}

SpeOutputObject speOutputObject(const OutputObject &object)
{
    SpeOutputObject saved;
    saved.name = object.name;
    saved.resample = object.resample;
    std::copy(object.colour, object.colour + 3, saved.colour);
    saved.componentMasks = object.componentMasks;
    saved.componentSegments = object.componentSegments;
    saved.curveComponents = object.curveComponents;
    saved.listOrder = object.listOrder;
    saved.isGroup = object.isGroup;
    saved.parent = object.parent;
    saved.key = object.key;
    saved.show = object.show;
    saved.merge = object.merge;
    return saved;
}

void applySegment(Segment &segment, const SpeSegment &saved)
{
    segment.name = saved.name;
    std::copy(saved.colour, saved.colour + 3, segment.colour);
    std::copy(saved.linPercent, saved.linPercent + 3, segment.linPercent);
    segment.linGlobal = saved.linGlobal;
    segment.linInvert = saved.linInvert;
    segment.neighbourBright = saved.neighbourBright;
    segment.neighbourSparse = saved.neighbourSparse;
    segment.neighbourSingle = saved.neighbourSingle;
    segment.polyKall = saved.polyKall;
    segment.polyOrder = saved.polyOrder;
    segment.polySparse = saved.polySparse;
    segment.polyRetries = saved.polyRetries;
    segment.polyConverge = saved.polyConverge;
    segment.polyScale = saved.polyScale;
    segment.polyContrast = saved.polyContrast;
    segment.rangeBase = saved.rangeBase;
    segment.rangeTop = saved.rangeTop;
    segment.rangeGradient = saved.rangeGradient;
    segment.rangeCenter = saved.rangeCenter;
    std::copy(saved.polyRedConsts, saved.polyRedConsts + 10, segment.polyRedConsts);
    std::copy(saved.polyGreenConsts, saved.polyGreenConsts + 10, segment.polyGreenConsts);
    std::copy(saved.polyBlueConsts, saved.polyBlueConsts + 10, segment.polyBlueConsts);
    segment.listOrder = saved.listOrder;
    segment.locked = saved.locked;
    segment.activated = saved.activated;
}

void applyMask(Mask &mask, const SpeMask &saved)
{
    mask.name = saved.name;
    std::copy(saved.foreColour, saved.foreColour + 3, mask.foreColour);
    std::copy(saved.backColour, saved.backColour + 3, mask.backColour);
    mask.show = saved.show;
    mask.write = saved.write;
    mask.contrast = saved.contrast;
    mask.lock = saved.lock;
    mask.listOrder = saved.listOrder;
}

/// @p saved into @p curve, made for the project's source slices
void applyCurve(Curve &curve, const SpeCurve &saved)
{
    curve.name = saved.name;
    std::copy(saved.colour, saved.colour + 3, curve.colour);
    curve.closed = saved.closed;
    curve.filled = saved.filled;
    curve.segment = saved.segment;
    curve.listOrder = saved.listOrder;
    for (int slice = 0; slice < saved.points.size() && slice < curve.splinePoints.size(); slice++)
    {
        *curve.splinePoints[slice] = saved.points[slice];
    }
    curve.automaticallyInterpolated = saved.automaticallyInterpolated;
    curve.automaticStartSlice = saved.automaticStartSlice;
    curve.automaticEndSlice = saved.automaticEndSlice;
}

void applyOutputObject(OutputObject &object, const SpeOutputObject &saved)
{
    object.name = saved.name;
    object.resample = saved.resample;
    std::copy(saved.colour, saved.colour + 3, object.colour);
    object.componentMasks = saved.componentMasks;
    object.componentSegments = saved.componentSegments;
    object.curveComponents = saved.curveComponents;
    object.listOrder = saved.listOrder;
    object.isGroup = saved.isGroup;
    object.parent = saved.parent;
    object.key = saved.key;
    object.show = saved.show;
    object.merge = saved.merge;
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
    data.healthChecks = project.healthChecks();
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
    project.setHealthChecks(data.healthChecks);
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
