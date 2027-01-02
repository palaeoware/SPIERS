/**
 * @file
 * Header: Surface Uploads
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

#ifndef SURFACEUPLOADS_H
#define SURFACEUPLOADS_H

#include <QVector>
#include <QVector3D>

struct SlabGroup;
struct SurfacePatch;

/**
 *
 * Where objects send their surfaces and bounding boxes to be drawn: the 3D view (GlWidget), which keeps them on the
 * graphics card keyed by SVObject::id. MainWindow gives the project its view (Project::setSurfaceUploads()); with
 * none, as in the unit tests, nothing is sent. The model keeps what it needs to know about the drawn surface in
 * SurfaceLayout, so it never reads anything back.
 *
 * Each call makes the view's context current itself. GUI thread only.
 *
 **/
class SurfaceUploads
{
public:
    virtual ~SurfaceUploads() = default;

    /// Starts a new surface for the object: groups with no patches yet (SurfaceLayout::setGroups())
    virtual void setGroups(int objectId, const QVector<qsizetype> &groupStarts) = 0;
    /// Sends a patch, as the next one of a group
    virtual void addPatch(int objectId, qsizetype group, const SurfacePatch &patch) = 0;
    /// Puts new groups, covering the same slabs, in the place of one
    virtual void replaceGroup(int objectId, qsizetype group, const QVector<SlabGroup> &newGroups) = 0;
    /// Frees the object's surface
    virtual void clearSurface(int objectId) = 0;
    /// Sends the object's bounding box: 24 vertices, a pair a line
    virtual void setBox(int objectId, const QVector<QVector3D> &lineVertices) = 0;
    /// Frees the object's bounding box
    virtual void removeBox(int objectId) = 0;
    /// Frees everything the object sent: it is being deleted
    virtual void forget(int objectId) = 0;
};

#endif // SURFACEUPLOADS_H
