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

#include "mainwindow.h"
#include "globals.h"
#include "curves.h"
#include "projectundohistory.h"
#include "threedstroke.h"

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
    int Type = 0;           /// -3 masks, -2 locks, 0 and up the segment's grey image
    QByteArray Change;      /// qCompress()ed before XOR after
};

/**
 *
 * How one curve changed in an undo step, against the step before: its points
 * on one stored slice (StoredSlice, an index into Curve::SplinePoints, so the
 * working slice times zsparsity) or, with StoredSlice -1, its settings: its
 * properties (name, colour, shape, segment, place in the list) and whether
 * and over which slices it is automatically interpolated. Undo puts back the
 * Before values, Redo the After values. The point lists share their data with the
 * curves and the other steps until one of them is edited.
 *
 **/
struct UndoCurveChange
{
    int CurveId = -1;                   /// The curve's Curve::Id (its index changes when a curve before it is deleted)
    int StoredSlice = -1;               /// Index into the curve's SplinePoints; -1: the automatic range changed
    PointList Before;                   /// The points before the step
    PointList After;                    /// The points after it
    CurveAutomation AutomationBefore;   /// The automatic range before the step (StoredSlice -1)
    CurveAutomation AutomationAfter;    /// The automatic range after it (StoredSlice -1)
    CurveProperties PropertiesBefore;   /// The properties before the step (StoredSlice -1)
    CurveProperties PropertiesAfter;    /// The properties after it (StoredSlice -1)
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
    int Index = -1;                 /// Its place in Project::curves()
    int Id = -1;                    /// Curve::Id
    CurveProperties Properties;     /// Its name, colour, shape, segment and place in the panel
    CurveAutomation Automation;     /// The automatic range
    QList<PointList> Points;        /// Its points on each stored slice
};

/**
 *
 * An output object's saved fields, as an undo step keeps them (the fields
 * written to the .spe; not the export's working data).
 *
 **/
struct UndoOutputObjectRecord
{
    QString Name;                   /// OutputObject::Name
    int Resample = 100;             /// OutputObject::Resample
    int Colour[3] = {0, 0, 0};      /// OutputObject::Colour
    QList<int> ComponentMasks;      /// OutputObject::ComponentMasks
    QList<int> ComponentSegments;   /// OutputObject::ComponentSegments
    QList<int> CurveComponents;     /// OutputObject::CurveComponents (curve indices)
    int ListOrder = 0;              /// OutputObject::ListOrder
    bool IsGroup = false;           /// OutputObject::IsGroup
    int Parent = -1;                /// OutputObject::Parent
    uchar Key = 0;                  /// OutputObject::Key
    bool Show = true;               /// OutputObject::Show
    bool Merge = false;             /// OutputObject::Merge
    bool Expanded = false;          /// OutputObject::Expanded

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
    int Id = -1;                    /// Mask::Id: which mask these are
    QString Name;                   /// Mask::Name
    int ForeColour[3] = {0, 0, 0};  /// Mask::ForeColour
    int BackColour[3] = {0, 0, 0};  /// Mask::BackColour
    bool Show = true;               /// Mask::Show
    bool Write = true;              /// Mask::Write
    int Contrast = 0;               /// Mask::Contrast
    bool Lock = false;              /// Mask::Lock
    int ListOrder = 0;              /// Mask::ListOrder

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
    int Id = -1;                    /// Segment::Id: which segment these are
    QString Name;                   /// Segment::Name
    int Colour[3] = {0, 0, 0};      /// Segment::Colour
    bool Locked = false;            /// Segment::Locked
    bool Activated = true;          /// Segment::Activated
    int ListOrder = 0;              /// Segment::ListOrder

    bool operator==(const UndoSegmentProperties &other) const;
    bool operator!=(const UndoSegmentProperties &other) const
    {
        return !(*this == other);
    }
};

/// How one mask's settings changed in an undo step, naming the mask by its Mask::Id (not its place in the list)
struct UndoMaskChange
{
    int Id = -1;                    /// Mask::Id
    UndoMaskProperties Before;      /// Its settings before the step
    UndoMaskProperties After;       /// Its settings after it
};

/// How one segment's settings changed in an undo step, naming the segment by its Segment::Id
struct UndoSegmentChange
{
    int Id = -1;                    /// Segment::Id
    UndoSegmentProperties Before;   /// Its settings before the step
    UndoSegmentProperties After;    /// Its settings after it
};

/// A segment's generation settings (Segment's fields of the same names; machine learning's are not kept)
struct UndoSegmentGeneration
{
    int Id = -1;                    /// Segment::Id: which segment these are
    int LinPercent[3] = {0, 0, 0};  /// Segment::LinPercent
    int LinGlobal = 0;              /// Segment::LinGlobal
    bool LinInvert = false;         /// Segment::LinInvert
    int RangeBase = 0;              /// Segment::RangeBase
    int RangeTop = 0;               /// Segment::RangeTop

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
    QList<UndoSegmentGeneration> Segments;  /// Each segment's, by index
    ProjectGenerationSettings Project;      /// Project::generationSettings()
    int RadialCentreX = 0;                  /// MainWindow::GetRadialCentreX()
    int RadialCentreY = 0;                  /// MainWindow::GetRadialCentreY()
    int RadialRadius = 0;                   /// MainWindow::GetRadialRadius()
    int RadialAdjust = 0;                   /// MainWindow::GetRadialAdjust()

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
    UndoEvent(int Dfrom, int Dto);
    /// Bytes of data stored by this step (the undo history counts them)
    qint64 dataSize() const;
    void Undo(MainWindow *m);
    void Redo(MainWindow *m);
    int FileNumber; //if this ISN'T -1 then it's index of file moved to - a move event in fact
    int FileTo; //move To this (for redo)
    QList<UndoCurveChange> CurveChanges;    /// How the curves changed since the step before (on any slice)
    QList<UndoCurveRecord> CurvesRemoved;   /// Curves the step deleted, as they were: Undo puts them back at their place
    QList<UndoCurveRecord> CurvesAdded;     /// Curves the step added, as they were: Redo puts them back at their place
    bool StoredOutputObjects = false;       /// The step changed the output objects: both lists below are kept
    QList<UndoOutputObjectRecord> OutputObjectsBefore; /// Every output object before the step
    QList<UndoOutputObjectRecord> OutputObjectsAfter;  /// Every output object after it
    QList<UndoMaskChange> MaskChanges;      /// Masks whose settings the step changed
    QList<UndoSegmentChange> SegmentChanges;    /// Segments whose settings the step changed
    bool StoredOutputSettings = false;      /// The step changed the output settings: both below are kept
    UndoOutputSettings OutputSettingsBefore;    /// The output settings before the step
    UndoOutputSettings OutputSettingsAfter;     /// The output settings after it
    bool StoredGenerationSettings = false;  /// The step changed the generation settings: both below are kept
    UndoGenerationSettings GenerationSettingsBefore;    /// The generation settings before the step
    UndoGenerationSettings GenerationSettingsAfter;     /// The generation settings after it
    quint64 MergeRevision = 0;              /// History revision when a merging step was stored or extended: its run goes on only while unchanged
    QList<UndoPixelChange> PixelChanges;    /// How the pixel buffers changed since the step before
    bool StoredPixels = false;  /// The step recorded the pixel buffers (every step but a slice change): Undo and Redo mark them changed
    int SegmentsStored = 0;     /// The number of segments then
    QList<ThreeDStrokeSlice> OtherSlices; /// A 3D stroke's step: the part of each other slice it changed, before and after
    QString Description;    /// What made the step, for the undo history panel ("Edited masks", "Go to slice 4", "3D stroke ...")
    int Slice = -1;         /// The current slice (0-based) when the step was made
    QDateTime Created;      /// When the step was made
};

/// Add a new step to the current project's undo history, which takes ownership
void StoreUndoEvent(UndoEvent *event);

/// Makes the editor's pixel buffers the undo history's pixel baseline (after a step, Undo, Redo or loading another slice)
void CaptureUndoBaseline();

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
bool ResetToUndoBaseline();

/// Applies @p event's pixel changes to the editor's buffers (either direction: before XOR change gives after)
void ApplyUndoPixelChanges(const UndoEvent &event);

/// Makes every curve, on every slice, the undo history's curve baseline (after a step, Undo and Redo)
void CaptureCurveUndoBaseline();

/// Whether any curve differs from the undo history's curve baseline (true if there is no baseline)
bool CurvesDifferFromUndoBaseline();

/**
 *
 * Puts the curves @p event changed back to their state before it (@p after
 * false) or after it (@p after true). Returns whether a curve's properties
 * changed: the Curves and Output panels then need rebuilding.
 *
 **/
bool ApplyUndoCurveChanges(const UndoEvent &event, bool after);

/// Every curve as an undo record (place, Id, saved fields, points), in list order
QList<UndoCurveRecord> CurrentCurveRecords();

/// Every output object's saved fields, in list order
QList<UndoOutputObjectRecord> CurrentOutputObjectRecords();

/// A new Curve as @p record describes it, with the record's Id (the caller adds it to the project)
Curve *CurveFromRecord(const UndoCurveRecord &record);

/// A new OutputObject as @p record describes it (the caller adds it to the project)
OutputObject *OutputObjectFromRecord(const UndoOutputObjectRecord &record);

/// The Output panel's settings as they are now
UndoOutputSettings CurrentOutputSettings();

/// Every mask's panel settings, by index
QList<UndoMaskProperties> CurrentMaskProperties();

/// The generation settings as they are now
UndoGenerationSettings CurrentGenerationSettings();

/**
 *
 * Whether to keep undo for work whose undo data may need @p estimate bytes
 * (a 3D stroke, Generate over many slices). At or below
 * GuiState::threeDUndoAskBytes() (1 GB) it is kept; above it the user is
 * asked @p question (it explains Keep undo and No undo) in a box titled
 * @p title, unless "Don't ask again" was ticked earlier in the session.
 *
 **/
bool KeepLargeUndo(qint64 estimate, const QString &title, const QString &question);

/// Every segment's panel settings, by index
QList<UndoSegmentProperties> CurrentSegmentProperties();

/**
 *
 * A command (on curves or output objects) as one undo step. Made before the command changes
 * anything, it stores edits not yet stored as their own step and notes the
 * curves and output objects; when it goes out of scope, it stores what the
 * command changed (points on every slice, curves added or deleted, the output
 * objects, the output settings, mask and segment settings) as a step
 * labelled @p description (no step
 * if nothing changed). Undo and Redo then work as for any edit.
 *
 * With @p mergeRuns (a setting changed by a spin box), a change that only
 * changes the output settings and follows a step of the same label, with
 * nothing in between, extends that step instead: a drag is one step. Such a
 * step records nothing while the program is not active (a project being
 * set up fills in the controls).
 *
 * A step made while another is open (one command calling another, or a
 * control changing another) records nothing: the outer step has it all.
 *
 **/
class CommandStep
{
public:
    CommandStep(MainWindow *window, const QString &description, bool mergeRuns = false);
    ~CommandStep();

private:
    Q_DISABLE_COPY(CommandStep)
    MainWindow *m_window;   /// Stores the steps
    QString m_description;  /// The command's step label
    bool m_mergeRuns;       /// A run of changes with this label is one step
    bool m_recording;       /// False inside another step, or for a merging step while the program is not active
    UndoOutputSettings m_settingsBefore;                    /// The output settings before the command
    QList<UndoMaskProperties> m_masksBefore;                /// The masks' settings before the command
    QList<UndoSegmentProperties> m_segmentsBefore;          /// The segments' settings before the command
    UndoGenerationSettings m_generationBefore;              /// The generation settings before the command
    QList<UndoCurveRecord> m_curvesBefore;                  /// The curves before the command
    QList<UndoOutputObjectRecord> m_outputObjectsBefore;    /// The output objects before the command
};

#endif // __UNDO_H__
