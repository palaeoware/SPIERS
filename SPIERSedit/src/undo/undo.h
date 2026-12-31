/**
 * @file
 * Header: Undo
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

#ifndef __UNDO_H__
#define __UNDO_H__

#include <QImage>
#include <QByteArray>
#include <QDateTime>
#include <QList>

#include <functional>

#include "app/globals.h"
#include "project/project.h"
#include "processing/curves.h"
#include "undo/projectundohistory.h"
#include "undo/threedstroke.h"

/**
 *
 * How one pixel buffer of the current slice changed in an undo step: the
 * buffer before XOR after, compressed. Mostly zeros, it compresses to about
 * the size of what was painted; applying it again turns either state into
 * the other.
 *
 **/
struct UndoPixelChange
{
    int type = 0;           /// -3 masks, -2 locks, 0 and up the segment's grey image
    QByteArray change;      /// qCompress()ed before XOR after
};

/**
 *
 * How one curve changed in an undo step, against the step before: its points
 * on one stored slice (StoredSlice, an index into Curve::splinePoints, so the
 * working slice times zsparsity) or, with StoredSlice -1, its settings: its
 * properties (name, colour, shape, segment, place in the list) and whether
 * and over which slices it is automatically interpolated. Undo puts back the
 * Before values, Redo the After values. The point lists share their data with the
 * curves and the other steps until one of them is edited.
 *
 **/
struct UndoCurveChange
{
    int curveId = -1;                   /// The curve's Curve::id (its index changes when a curve before it is deleted)
    int storedSlice = -1;               /// Index into the curve's SplinePoints; -1: the automatic range changed
    PointList before;                   /// The points before the step
    PointList after;                    /// The points after it
    CurveAutomation automationBefore;   /// The automatic range before the step (StoredSlice -1)
    CurveAutomation automationAfter;    /// The automatic range after it (StoredSlice -1)
    CurveProperties propertiesBefore;   /// The properties before the step (StoredSlice -1)
    CurveProperties propertiesAfter;    /// The properties after it (StoredSlice -1)
};

/**
 *
 * A curve as an undo step keeps it when the step adds or deletes it: its
 * place in the list, its identity, every saved field and its points on every
 * stored slice (the lists are shared with the curve until it is edited).
 *
 **/
struct UndoCurveRecord
{
    int index = -1;                 /// Its place in Project::curves()
    int id = -1;                    /// Curve::id
    CurveProperties properties;     /// Its name, colour, shape, segment and place in the panel
    CurveAutomation automation;     /// The automatic range
    QList<PointList> points;        /// Its points on each stored slice
};

/**
 *
 * An output object's saved fields, as an undo step keeps them (the fields
 * written to the .spe; not the export's working data).
 *
 **/
struct UndoOutputObjectRecord
{
    QString name;                   /// OutputObject::name
    int resample = 100;             /// OutputObject::resample
    int colour[3] = {0, 0, 0};      /// OutputObject::colour
    QList<int> componentMasks;      /// OutputObject::componentMasks
    QList<int> componentSegments;   /// OutputObject::componentSegments
    QList<int> curveComponents;     /// OutputObject::curveComponents (curve indices)
    int listOrder = 0;              /// OutputObject::listOrder
    bool isGroup = false;           /// OutputObject::isGroup
    int parent = -1;                /// OutputObject::parent
    uchar key = 0;                  /// OutputObject::key
    bool show = true;               /// OutputObject::show
    bool merge = false;             /// OutputObject::merge
    bool expanded = false;          /// OutputObject::expanded

    bool operator==(const UndoOutputObjectRecord &other) const;
    bool operator!=(const UndoOutputObjectRecord &other) const
    {
        return !(*this == other);
    }
};

/**
 *
 * A mask's settings shown in the Masks panel (Mask's fields of the same names).
 *
 **/
struct UndoMaskProperties
{
    int id = -1;                    /// Mask::id: which mask these are
    QString name;                   /// Mask::name
    int foreColour[3] = {0, 0, 0};  /// Mask::foreColour
    int backColour[3] = {0, 0, 0};  /// Mask::backColour
    bool show = true;               /// Mask::show
    bool write = true;              /// Mask::write
    int contrast = 0;               /// Mask::contrast
    bool lock = false;              /// Mask::lock
    int listOrder = 0;              /// Mask::listOrder

    bool operator==(const UndoMaskProperties &other) const;
    bool operator!=(const UndoMaskProperties &other) const
    {
        return !(*this == other);
    }
};

/**
 *
 * A segment's settings shown in the Segments panel (Segment's fields of the
 * same names; not its generation settings).
 *
 **/
struct UndoSegmentProperties
{
    int id = -1;                    /// Segment::id: which segment these are
    QString name;                   /// Segment::name
    int colour[3] = {0, 0, 0};      /// Segment::colour
    bool locked = false;            /// Segment::locked
    bool activated = true;          /// Segment::activated
    int listOrder = 0;              /// Segment::listOrder

    bool operator==(const UndoSegmentProperties &other) const;
    bool operator!=(const UndoSegmentProperties &other) const
    {
        return !(*this == other);
    }
};

/// How one mask's settings changed in an undo step, naming the mask by its Mask::id (not its place in the list)
struct UndoMaskChange
{
    int id = -1;                    /// Mask::id
    UndoMaskProperties before;      /// Its settings before the step
    UndoMaskProperties after;       /// Its settings after it
};

/// How one segment's settings changed in an undo step, naming the segment by its Segment::id
struct UndoSegmentChange
{
    int id = -1;                    /// Segment::id
    UndoSegmentProperties before;   /// Its settings before the step
    UndoSegmentProperties after;    /// Its settings after it
};

/// A segment's generation settings (Segment's fields of the same names; machine learning's are not kept)
struct UndoSegmentGeneration
{
    int id = -1;                    /// Segment::id: which segment these are
    int linPercent[3] = {0, 0, 0};  /// Segment::linPercent
    int linGlobal = 0;              /// Segment::linGlobal
    bool linInvert = false;         /// Segment::linInvert
    int rangeBase = 0;              /// Segment::rangeBase
    int rangeTop = 0;               /// Segment::rangeTop

    bool operator==(const UndoSegmentGeneration &other) const;
};

/**
 *
 * The generation settings, as an undo step keeps them: each segment's, the
 * project's (local contrast, range, gradient, hidden masks locked) and the
 * radial correction's (kept in its controls). Not machine learning's.
 *
 **/
struct UndoGenerationSettings
{
    QList<UndoSegmentGeneration> segments;  /// Each segment's, by index
    ProjectGenerationSettings project;      /// Project::generationSettings() (with the radial correction's values)

    bool operator==(const UndoGenerationSettings &other) const;
    bool operator!=(const UndoGenerationSettings &other) const
    {
        return !(*this == other);
    }
};

/**
 *
 * The Output panel's settings, as an undo step keeps them.
 *
 **/
struct UndoOutputSettings
{
    double slicePerMM = 0;      /// Project::slicePerMM()
    double pixPerMM = 0;        /// Project::pixPerMM()
    double skewDown = 0;        /// ProjectDisplaySettings::skewDown
    double skewLeft = 0;        /// ProjectDisplaySettings::skewLeft
    bool mirroring = false;     /// ProjectOutputSettings::mirroring
    int firstOutputFile = 0;    /// ProjectOutputSettings::firstOutputFile
    int lastOutputFile = 0;     /// ProjectOutputSettings::lastOutputFile
    int xyDownsample = 1;       /// ProjectOutputSettings::xyDownsample
    int zDownsample = 1;        /// ProjectOutputSettings::zDownsample
    int pixelSensitivity = 0;   /// ProjectOutputSettings::pixelSensitivity

    bool operator==(const UndoOutputSettings &other) const;
    bool operator!=(const UndoOutputSettings &other) const
    {
        return !(*this == other);
    }
};

/**
 *
 * One step of the undo history: the state of the current slice when it was
 * made. A step does not copy the slice: it keeps how the pixel buffers
 * changed since the step before (PixelChanges, against the history's pixel
 * baseline) and how the curves changed, on any slice (CurveChanges, against
 * the curve baseline). Undo applies the newest step's changes to the
 * editor's buffers and the curves, which gives the state of the step under
 * it; Redo applies the redone step's changes. A start step (and the step
 * after a slice change) changes nothing: its state is the slice as loaded.
 * A slice change itself (FileNumber not -1) only moves the slice.
 *
 **/
class UndoEvent
{
public:
    UndoEvent(Project &project, int fromFile, int toFile);
    /// Bytes of data stored by this step (the undo history counts them)
    qint64 dataSize() const;
    /// Marks this step's state changed, or, for a slice change, goes back to its slice through @p goToSlice (the slice index)
    void undo(Project &project, const std::function<void(int)> &goToSlice);
    /// As undo(), forward: a slice change goes to the slice it moved to
    void redo(Project &project, const std::function<void(int)> &goToSlice);
    int fileNumber; //if this ISN'T -1 then it's index of file moved to - a move event in fact
    QList<UndoCurveChange> curveChanges;    /// How the curves changed since the step before (on any slice)
    QList<UndoCurveRecord> curvesRemoved;   /// Curves the step deleted, as they were: Undo puts them back at their place
    QList<UndoCurveRecord> curvesAdded;     /// Curves the step added, as they were: Redo puts them back at their place
    bool storedOutputObjects = false;       /// The step changed the output objects: both lists below are kept
    QList<UndoOutputObjectRecord> outputObjectsBefore; /// Every output object before the step
    QList<UndoOutputObjectRecord> outputObjectsAfter;  /// Every output object after it
    QList<UndoMaskChange> maskChanges;      /// Masks whose settings the step changed
    QList<UndoSegmentChange> segmentChanges;    /// Segments whose settings the step changed
    bool storedOutputSettings = false;      /// The step changed the output settings: both below are kept
    UndoOutputSettings outputSettingsBefore;    /// The output settings before the step
    UndoOutputSettings outputSettingsAfter;     /// The output settings after it
    bool storedGenerationSettings = false;  /// The step changed the generation settings: both below are kept
    UndoGenerationSettings generationSettingsBefore;    /// The generation settings before the step
    UndoGenerationSettings generationSettingsAfter;     /// The generation settings after it
    quint64 mergeRevision = 0;              /// History revision when a merging step was stored or extended: its run goes on only while unchanged
    QList<UndoPixelChange> pixelChanges;    /// How the pixel buffers changed since the step before
    QList<ThreeDStrokeSlice> otherSlices; /// A 3D stroke's step: the part of each other slice it changed, before and after
    QString description;    /// What made the step, for the undo history panel ("Edited masks", "Go to slice 4", "3D stroke ...")
    int slice = -1;         /// The current slice (0-based) when the step was made
    QDateTime created;      /// When the step was made

private:
    int fileTo; //move To this (for redo)
    bool storedPixels = false;  /// The step recorded the pixel buffers (every step but a slice change): Undo and Redo mark them changed
    int segmentsStored = 0;     /// The number of segments then
};

/// Add a new step to the current project's undo history, which takes ownership
void storeUndoEvent(Project &project, UndoEvent *event);

/// Makes the editor's pixel buffers the undo history's pixel baseline (after a step, Undo, Redo or loading another slice)
void captureUndoBaseline(Project &project);

/**
 *
 * Puts the editor's pixel buffers back to the undo history's pixel baseline
 * if they differ from it: before a step's changes are applied, the buffers
 * must be the state of the newest step. (Changes not stored in a step are
 * dropped, as the old full copies overwrote them.) Returns false, with a
 * warning, if there is no baseline of the current slice: a change applied
 * then would turn the slice into garbage, so the caller must not apply it.
 *
 **/
bool resetToUndoBaseline(Project &project);

/// Applies @p event's pixel changes to the editor's buffers (either direction: before XOR change gives after)
void applyUndoPixelChanges(Project &project, const UndoEvent &event);

/// Makes every curve, on every slice, the undo history's curve baseline (after a step, Undo and Redo)
void captureCurveUndoBaseline(Project &project);

/// Whether any curve differs from the undo history's curve baseline (true if there is no baseline)
bool curvesDifferFromUndoBaseline(Project &project);

/**
 *
 * Puts the curves @p event changed back to their state before it (@p after
 * false) or after it (@p after true). Returns whether a curve's properties
 * changed: the Curves and Output panels then need rebuilding.
 *
 **/
bool applyUndoCurveChanges(Project &project, const UndoEvent &event, bool after);

/// Every curve as an undo record (place, Id, saved fields, points), in list order
QList<UndoCurveRecord> currentCurveRecords(Project &project);

/// Every output object's saved fields, in list order
QList<UndoOutputObjectRecord> currentOutputObjectRecords(Project &project);

/// A new Curve as @p record describes it, with the record's Id (the caller adds it to the project)
Curve *curveFromRecord(Project &project, const UndoCurveRecord &record);

/// A new OutputObject as @p record describes it (the caller adds it to the project)
OutputObject *outputObjectFromRecord(Project &project, const UndoOutputObjectRecord &record);

/// The Output panel's settings as they are now
UndoOutputSettings currentOutputSettings(Project &project);

/// Every mask's panel settings, by index
QList<UndoMaskProperties> currentMaskProperties(Project &project);

/// The generation settings as they are now
UndoGenerationSettings currentGenerationSettings(Project &project);

/// How the editor's buffers differ from the pixel baseline (empty if it is of another slice)
QList<UndoPixelChange> pixelChangesSinceBaseline(Project &project);

/// Adds how the editor's buffers differ from the baseline to @p step's pixel changes (a run of one setting)
void mergePixelChangesIntoStep(Project &project, UndoEvent *step);

/// Every segment's panel settings, by index
QList<UndoSegmentProperties> currentSegmentProperties(Project &project);

#endif // __UNDO_H__
