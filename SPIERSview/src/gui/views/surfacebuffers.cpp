/**
 * @file
 * Source: Surface Buffers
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

#include "gui/views/surfacebuffers.h"
#include "surfacing/surfacepatches.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>

#include <algorithm>

namespace {

const int BYTES_PER_VERTEX = 6 * static_cast<int>(sizeof(GLfloat));  /// Position and normal
const int NORMAL_OFFSET = 3 * static_cast<int>(sizeof(GLfloat));     /// Where a vertex's normal starts

}

/**
 *
 * Starts a new surface of groups with no patches yet. groupStarts is the first slab of each, then the number of
 * slabs; {0, 0} makes the one group of a surface that does not follow the slabs.
 *
 **/
void SurfaceBuffers::setGroups(const QVector<qsizetype> &groupStarts)
{
    clear();
    for (qsizetype i = 0; i + 1 < groupStarts.size(); i++)
    {
        GroupBuffers group;
        group.firstSlab = groupStarts.at(i);
        group.endSlab = groupStarts.at(i + 1);
        m_groups.append(group);
    }
}

/**
 *
 * Copies a patch to the graphics card, as the next one of a group.
 *
 **/
void SurfaceBuffers::add(qsizetype group, const SurfacePatch &patch)
{
    m_groups[group].patches.append(upload(patch));
}

/**
 *
 * Puts new groups, which cover the same slabs, in the place of one. The numbers of the groups after it change if
 * there is more than one.
 *
 **/
void SurfaceBuffers::replaceGroup(qsizetype group, const QVector<SlabGroup> &newGroups)
{
    m_groups.removeAt(group);
    for (const SlabGroup &newGroup : newGroups)
    {
        GroupBuffers buffers;
        buffers.firstSlab = newGroup.firstSlab;
        buffers.endSlab = newGroup.endSlab;
        for (const SurfacePatch &patch : newGroup.patches)
            buffers.patches.append(upload(patch));
        m_groups.insert(group++, buffers);
    }
}

/**
 *
 * Copies a patch to the graphics card.
 *
 **/
SurfaceBuffers::PatchBuffers SurfaceBuffers::upload(const SurfacePatch &patch)
{
    PatchBuffers buffers;
    buffers.indexCount = static_cast<int>(patch.indices.size());
    buffers.vertexCount = static_cast<int>(patch.vertices.size() / 6);
    std::copy_n(patch.lowest, 3, buffers.lowest);
    std::copy_n(patch.highest, 3, buffers.highest);

    buffers.vertices.create();
    buffers.vertices.setUsagePattern(QOpenGLBuffer::StaticDraw);
    buffers.vertices.bind();
    buffers.vertices.allocate(patch.vertices.constData(), static_cast<int>(patch.vertices.size() * sizeof(GLfloat)));
    buffers.vertices.release();

    buffers.indices.create();
    buffers.indices.setUsagePattern(QOpenGLBuffer::StaticDraw);
    buffers.indices.bind();
    buffers.indices.allocate(patch.indices.constData(), static_cast<int>(patch.indices.size() * sizeof(GLuint)));
    buffers.indices.release();
    return buffers;
}

/**
 *
 * Frees the graphics card's copy of the surface, and forgets its groups.
 *
 **/
void SurfaceBuffers::clear()
{
    m_groups = QList<GroupBuffers>();
}

/**
 *
 * The first slab of each group, then the slab after the last group's. Empty if there is no surface.
 *
 **/
QVector<qsizetype> SurfaceBuffers::groupStarts() const
{
    QVector<qsizetype> starts;
    for (const GroupBuffers &group : m_groups)
        starts.append(group.firstSlab);
    if (!m_groups.isEmpty()) starts.append(m_groups.last().endSlab);
    return starts;
}

/**
 *
 * How many slabs the groups cover: 0 if there is no surface, or it does not follow the slabs.
 *
 **/
qsizetype SurfaceBuffers::slabCount() const
{
    return m_groups.isEmpty() ? 0 : m_groups.last().endSlab;
}

/**
 *
 * Gives the lowest and highest x, then y, then z of the surface, or returns false if it has no triangles.
 *
 **/
bool SurfaceBuffers::bounds(double *limits) const
{
    bool hasTriangles = false;
    for (const GroupBuffers &group : m_groups)
    {
        for (const PatchBuffers &patch : group.patches)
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
 * Draws the surface with a shader program that is already bound and has an attribute "vertex" and, if
 * isUsingNormals, another called "normal". The index buffer in use belongs to the widget's vertex array object, so
 * it is let go after each patch: what is drawn next may have none.
 *
 **/
void SurfaceBuffers::draw(QOpenGLShaderProgram &program, bool isUsingNormals)
{
    QOpenGLFunctions *functions = QOpenGLContext::currentContext()->functions();
    for (GroupBuffers &group : m_groups)
    {
        for (PatchBuffers &patch : group.patches)
        {
            patch.vertices.bind();
            program.setAttributeBuffer("vertex", GL_FLOAT, 0, 3, BYTES_PER_VERTEX);
            program.enableAttributeArray("vertex");
            if (isUsingNormals)
            {
                program.setAttributeBuffer("normal", GL_FLOAT, NORMAL_OFFSET, 3, BYTES_PER_VERTEX);
                program.enableAttributeArray("normal");
            }
            patch.vertices.release();

            patch.indices.bind();
            functions->glDrawElements(GL_TRIANGLES, patch.indexCount, GL_UNSIGNED_INT, nullptr);
            patch.indices.release();
        }
    }
}

/**
 *
 * Each group's slabs and how many patches, indices and vertices it sent to the graphics card. Needs no context.
 *
 **/
QVector<SurfaceBuffers::GroupSummary> SurfaceBuffers::summary() const
{
    QVector<GroupSummary> groups;
    for (const GroupBuffers &group : m_groups)
    {
        GroupSummary summary;
        summary.firstSlab = group.firstSlab;
        summary.endSlab = group.endSlab;
        summary.patchCount = static_cast<int>(group.patches.size());
        for (const PatchBuffers &patch : group.patches)
        {
            summary.indexCount += patch.indexCount;
            summary.vertexCount += patch.vertexCount;
        }
        groups.append(summary);
    }
    return groups;
}
