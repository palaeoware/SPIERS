/**
 * @file
 * Header: SpeData, everything a .spe file holds, apart from the project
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

#ifndef SPEDATA_H
#define SPEDATA_H

#include "app/globals.h"
#include "project/pointlist.h"
#include "project/project.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

/// The saved fields of a segment (Segment)
struct SpeSegment
{
    QString name;
    int colour[3] = {0, 0, 0};
    int linPercent[3] = {0, 0, 0};
    int linGlobal = 0;
    bool linInvert = false;
    double neighbourBright = 0.0;
    int neighbourSparse = 0;
    bool neighbourSingle = false;
    double polyKall = 0.0;
    int polyOrder = 0;            /// Saved as a double
    int polySparse = 0;
    int polyRetries = 0;
    int polyConverge = 0;
    double polyScale = 0.0;
    int polyContrast = 0;
    int rangeBase = 0;
    int rangeTop = 0;
    double rangeGradient = 0.0;
    double rangeCenter = 0.0;
    double polyRedConsts[10] = {};
    double polyGreenConsts[10] = {};
    double polyBlueConsts[10] = {};
    int listOrder = 0;
    bool locked = false;
    bool activated = false;
};

/// The saved fields of a mask (Mask)
struct SpeMask
{
    QString name;
    int foreColour[3] = {0, 0, 0};
    int backColour[3] = {0, 0, 0};
    bool show = false;
    bool write = false;
    int contrast = 0;
    bool lock = false;
    int listOrder = 0;
};

/// The saved fields of a curve (Curve), with its points on every slice
struct SpeCurve
{
    QString name;
    int colour[3] = {0, 0, 0};
    bool closed = false;
    bool filled = false;
    int segment = 0;
    int listOrder = 0;
    QList<PointList> points;                /// Its points on each slice (every source slice)
    bool automaticallyInterpolated = false; /// Kept in the curve interpolation block (version 4)
    int automaticStartSlice = -1;
    int automaticEndSlice = -1;
};

/// The saved fields of an output object (OutputObject)
struct SpeOutputObject
{
    QString name;
    int resample = 0;
    int colour[3] = {0, 0, 0};
    QList<int> componentMasks;
    QList<int> componentSegments;
    QList<int> curveComponents;
    int listOrder = 0;
    bool isGroup = false;
    int parent = -1;
    uchar key = 0;
    bool show = false;
    bool merge = false;
};

/**
 *
 * Everything a .spe file holds, as values: no project, no widgets. The
 * writer (writeSpe()) writes it; the reader (readSpe()) reads into it, and a
 * field the file does not reach (an older or shorter file) keeps the value
 * it had, so read over a copy of the project (speDataFromProject()) to keep
 * the project's values for those. applySpeData() puts it into the project.
 *
 * The groups of settings are the project's own structs; the reader and
 * writer use only the fields the file holds.
 *
 **/
struct SpeData
{
    int version = SPEFILEVERSION;  /// The version written, or the one the file says
    QString settingsFileName;      /// The project name when the file was written
    QString fileNotes;
    int fileCount = 0;             /// Source slices (fullFiles) when written
    int currentFile = 0;
    ProjectGeometry geometry;      /// cwidth, cheight, fwidth, fheight, colMonoScale
    ProjectDisplaySettings display;
    ProjectBrushSettings brush;
    ProjectGenerationSettings generation;
    ProjectEditingOptions options;
    ProjectPanelSettings panels;
    ProjectOutputSettings output;
    EditMode currentMode = EditMode::Brighten;
    int currentSegment = 0;
    int currentRightSegment = 0;
    int sampleArraySize = 0;       /// 4-byte entries of sampleArray
    QByteArray sampleArray;
    int maxUsedMask = 0;           /// The masks are maxUsedMask + 1
    int selectedMask = 0;
    int selectedRightMask = 0;
    int selectedCurve = 0;
    int curveCount = 0;
    int outputObjectsCount = 0;
    int segmentCount = 0;
    double pixPerMM = 0.0;
    double slicePerMM = 0.0;
    QStringList files;             /// Every source slice file (the project's fullFiles)
    QList<double> stretches;       /// Position of every source slice (fullStretches)
    int zsparsity = 1;
    QString notes;
    QByteArray windowLayout;
    ProjectMLSettings ml;
    QByteArray mlFeatureList;
    QList<SpeSegment> segments;
    QList<SpeMask> masks;
    QList<SpeCurve> curves;
    QList<SpeOutputObject> outputObjects;
    QList<SpeChunk> keptChunks;    /// Unknown chunks safe to copy: read from the file, written back (see speformat.h)
    QList<ProjectHealthCheck> healthChecks; /// The checks of the project's files that have run (chunk SPE_CHUNK_HEALTH_CHECKS)
};

#endif // SPEDATA_H
