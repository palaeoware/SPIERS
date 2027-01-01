/**
 * @file
 * Header: What an SPV export of a project holds, as values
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

#ifndef OUTPUTMODEL_H
#define OUTPUTMODEL_H

#include "io/slicecomposer.h"
#include "project/composedslice.h"
#include "project/project.h"

#include <QList>
#include <QString>

class QIODevice;

/// An output object or group as an SPV file lists it
struct OutputModelEntry
{
    int id = 0;               /// OutputObject::id
    QString name;
    uchar key = 0;            /// OutputObject::NO_KEY for none
    int colour[3] = {0, 0, 0};
    int resample = 100;       /// Fidelity, percent
    bool isGroup = false;
    bool isMerged = false;    /// A group exported as one object
    int parent = -1;          /// Place of its group in the list, or -1
    int object = -1;          /// Its number among the objects with voxels, or -1 (a group)
    QList<ComposerPart> parts; /// What it is made of: itself, or a merged group's members
};

/**
 *
 * What an SPV export of a project holds, apart from the voxels: a copy by
 * value of the settings, slices and visible output objects, made on the GUI
 * thread, that any thread can then work from.
 *
 **/
class OutputModel
{
public:
    /// The model of @p project as it is now; it has no objects if there is nothing to export
    static OutputModel fromProject(Project &project);

    /// Whether there is nothing to export: no visible object, or fewer slices than one output slice needs
    bool isEmpty() const;
    /// Number of objects with voxels, in the order files hold them
    int objectCount() const;
    /// The entry of object number @p object
    const OutputModelEntry &object(int object) const;
    const QList<OutputModelEntry> &entries() const;

    /// Number of output slices
    int sliceCount() const;
    /// The working slices output slice @p slice is made from
    QList<int> workingSlicesOf(int slice) const;
    /// The output slices that use working slice @p workingSlice
    QList<int> outputSlicesUsing(int workingSlice) const;

    /// A composer for this model's slices
    SliceComposer composer() const;

    /// Uses the segments that were on in @p earlier; one it does not know keeps its own state
    void keepActivationOf(const OutputModel &earlier);
    /// Whether slices of this model fit one built as @p earlier: the same objects made of the same parts, settings and
    /// slices (names, keys and colours apart), and no mask or segment taken away
    bool isSameBuildAs(const OutputModel &earlier) const;
    /// Whether the names, keys and colours are the same too
    bool looksTheSame(const OutputModel &other) const;

    /// What the slices of object number @p object are made from, apart from the images: slices kept from an export fit only while it is the same
    QByteArray madeFrom(int object) const;

    /// Writes an SPV file: @p slices holds each object's output slices. False if the device failed.
    bool write(QIODevice &device, const QList<QList<ComposedSlice>> &slices) const;

private:
    ProjectGeometry m_geometry;
    ProjectOutputSettings m_output;
    ProjectSlices m_slices;
    double m_pixPerMM = 0;
    double m_slicePerMM = 0;
    double m_skewDown = 0;
    double m_skewLeft = 0;
    QList<int> m_maskIds;       /// Mask::id of every mask
    QList<int> m_segmentIds;    /// Segment::id of every segment
    QList<bool> m_activated;    /// Whether each segment is on
    QList<int> m_sliceStarts;   /// First working slice of each output slice, in file order
    QList<OutputModelEntry> m_entries;
    QList<int> m_objectEntries; /// The entry of each object with voxels

    QList<double> slicePositions() const;
};

/// The curves of segments that have points on working slice @p workingSlice, copied
extern QList<ComposerCurve> segmentCurvesOnSlice(Project &project, int workingSlice);

#endif // OUTPUTMODEL_H
