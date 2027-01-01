/**
 * @file
 * Header: Works out what each output object holds on a slice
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

#ifndef SLICECOMPOSER_H
#define SLICECOMPOSER_H

#include "project/composedslice.h"
#include "project/pointlist.h"
#include "project/project.h"

#include <QByteArray>
#include <QImage>
#include <QList>

/// qCompress() level of composed slices: the same everywhere, so that equal slices have equal bytes
constexpr int COMPOSED_SLICE_COMPRESSION = 9;

/// A curve that belongs to a segment, on one slice
struct ComposerCurve
{
    PointList points;    /// Its points on the slice
    bool closed = false; /// Joined into a loop
    bool filled = false; /// Its inside belongs to it too
    int segment = 0;     /// Its segment (0-based)
};

/// What one object is made of: the masks and segments used, by index
struct ComposerPart
{
    QList<int> masks;
    QList<int> segments;

    bool operator==(const ComposerPart &other) const
    {
        return masks == other.masks && segments == other.segments;
    }
};

/**
 *
 * Works out the output slices of a project's objects, for the SPV export and the live link to SPIERSview (so the two
 * cannot differ). It uses only the values it is given: no Project and no user interface, so any thread can use one.
 *
 * For each output slice: setWorkingSlice() for each working slice it is made from (zDownsample of them), then
 * compose() for each object. compose() may be called from several threads at once.
 *
 * A voxel belongs to an object if its mask is one of the object's, and the activated segment with the highest value
 * there (128 or more; the last of equals) is one of the object's. Then the curves of segments are drawn: into the
 * objects that hold the segment, out of the others. The members of a merged group are worked out apart and joined.
 *
 **/
class SliceComposer
{
public:
    /// @p activated: whether each segment is on
    SliceComposer(const ProjectGeometry &geometry, const ProjectOutputSettings &output, const QList<bool> &activated);

    /// Size of an output slice in voxels
    int width() const;
    int height() const;

    /// Gives the pixels of working slice @p place (0 to zDownsample - 1) of the output slice: each segment's image and the masks
    void setWorkingSlice(int place, const QList<QImage> &segmentImages, const QByteArray &masks, const QList<ComposerCurve> &curves);

    /// The output slice of the object made of @p parts, compressed at @p compressionLevel
    ComposedSlice compose(const QList<ComposerPart> &parts, int compressionLevel) const;

private:
    struct WorkingSlice
    {
        QList<quint16> winners;      /// The segment each pixel belongs to plus one, or 0; top row first
        QByteArray masks;            /// Bottom row first
        QList<ComposerCurve> curves;
    };

    ProjectGeometry m_geometry;
    ProjectOutputSettings m_output;
    QList<bool> m_activated;
    QList<WorkingSlice> m_slices; /// One for each working slice of an output slice

    void addPart(const ComposerPart &part, QByteArray &voxels) const;
    QByteArray downsampled(const QByteArray &voxels) const;
};

#endif // SLICECOMPOSER_H
