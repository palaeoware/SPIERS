/**
 * @file
 * Header: Surface Layout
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

#ifndef SURFACELAYOUT_H
#define SURFACELAYOUT_H

#include <QList>
#include <QVector>

struct SlabGroup;
struct SurfacePatch;

/**
 *
 * The groups of an object's surface as drawn, and the bounds of each patch in them: what the model needs to know
 * about the surface on the graphics card, as plain data (no OpenGL). Kept in step with the buffers: every call made
 * to the buffers is made here too.
 *
 * The groups are drawn from some of the object's slabs (SurfacePatches::groupStarts()), so that an edit remakes only
 * the groups it reaches. A surface that does not follow the slabs is one group of no slabs.
 *
 **/
class SurfaceLayout
{
public:
    void setGroups(const QVector<qsizetype> &groupStarts);
    void add(qsizetype group, const SurfacePatch &patch);
    void replaceGroup(qsizetype group, const QVector<SlabGroup> &newGroups);
    void clear();
    QVector<qsizetype> groupStarts() const;
    qsizetype slabCount() const;
    bool bounds(double *limits) const;

private:
    struct PatchBounds
    {
        float lowest[3] = {};  /// Lowest x, y and z of its vertices
        float highest[3] = {}; /// Highest x, y and z of its vertices
    };

    struct Group
    {
        qsizetype firstSlab = 0;
        qsizetype endSlab = 0; /// The slab after its last
        QList<PatchBounds> patches;
    };

    static PatchBounds boundsOf(const SurfacePatch &patch);

    QList<Group> m_groups;
};

#endif // SURFACELAYOUT_H
