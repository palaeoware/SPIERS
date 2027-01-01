/**
 * @file
 * Source: Surface Layout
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

#include "surfacing/surfacelayout.h"
#include "surfacing/surfacepatches.h"

#include <algorithm>

/**
 *
 * Starts a new surface of groups with no patches yet. groupStarts is the first slab of each, then the number of
 * slabs; {0, 0} makes the one group of a surface that does not follow the slabs.
 *
 **/
void SurfaceLayout::setGroups(const QVector<qsizetype> &groupStarts)
{
    clear();
    for (qsizetype i = 0; i + 1 < groupStarts.size(); i++)
    {
        Group group;
        group.firstSlab = groupStarts.at(i);
        group.endSlab = groupStarts.at(i + 1);
        m_groups.append(group);
    }
}

/**
 *
 * Notes a patch as the next one of a group.
 *
 **/
void SurfaceLayout::add(qsizetype group, const SurfacePatch &patch)
{
    m_groups[group].patches.append(boundsOf(patch));
}

/**
 *
 * Puts new groups, which cover the same slabs, in the place of one. The numbers of the groups after it change if
 * there is more than one.
 *
 **/
void SurfaceLayout::replaceGroup(qsizetype group, const QVector<SlabGroup> &newGroups)
{
    m_groups.removeAt(group);
    for (const SlabGroup &newGroup : newGroups)
    {
        Group replacement;
        replacement.firstSlab = newGroup.firstSlab;
        replacement.endSlab = newGroup.endSlab;
        for (const SurfacePatch &patch : newGroup.patches)
            replacement.patches.append(boundsOf(patch));
        m_groups.insert(group++, replacement);
    }
}

/**
 *
 * Forgets the surface.
 *
 **/
void SurfaceLayout::clear()
{
    m_groups = QList<Group>();
}

/**
 *
 * The first slab of each group, then the slab after the last group's. Empty if there is no surface.
 *
 **/
QVector<qsizetype> SurfaceLayout::groupStarts() const
{
    QVector<qsizetype> starts;
    for (const Group &group : m_groups)
        starts.append(group.firstSlab);
    if (!m_groups.isEmpty()) starts.append(m_groups.last().endSlab);
    return starts;
}

/**
 *
 * How many slabs the groups cover: 0 if there is no surface, or it does not follow the slabs.
 *
 **/
qsizetype SurfaceLayout::slabCount() const
{
    return m_groups.isEmpty() ? 0 : m_groups.last().endSlab;
}

/**
 *
 * Gives the lowest and highest x, then y, then z of the surface, or returns false if it has no patches.
 *
 **/
bool SurfaceLayout::bounds(double *limits) const
{
    bool hasTriangles = false;
    for (const Group &group : m_groups)
    {
        for (const PatchBounds &patch : group.patches)
        {
            for (int axis = 0; axis < 3; axis++)
            {
                const double lowest = static_cast<double>(patch.lowest[axis]);
                const double highest = static_cast<double>(patch.highest[axis]);
                limits[axis * 2] = hasTriangles ? std::min(limits[axis * 2], lowest) : lowest;
                limits[axis * 2 + 1] = hasTriangles ? std::max(limits[axis * 2 + 1], highest) : highest;
            }
            hasTriangles = true;
        }
    }
    return hasTriangles;
}

/**
 *
 * The bounds a patch's vertices lie in.
 *
 **/
SurfaceLayout::PatchBounds SurfaceLayout::boundsOf(const SurfacePatch &patch)
{
    PatchBounds bounds;
    std::copy_n(patch.lowest, 3, bounds.lowest);
    std::copy_n(patch.highest, 3, bounds.highest);
    return bounds;
}
