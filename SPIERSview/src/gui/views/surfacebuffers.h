/**
 * @file
 * Header: Surface Buffers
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

#ifndef SURFACEBUFFERS_H
#define SURFACEBUFFERS_H

#include <QList>
#include <QOpenGLBuffer>
#include <QVector>

class QOpenGLShaderProgram;
struct SlabGroup;
struct SurfacePatch;

/**
 *
 * One object's surface on the graphics card, in patches. Needs the drawing widget's context to be current for
 * every call that adds, removes or draws them, and when it is destroyed.
 *
 * The patches are in groups, each drawn from some of the object's slabs (SurfacePatches::groupStarts()), so that
 * an edit replaces only the groups it reaches. A surface that does not follow the slabs is one group of no slabs.
 *
 **/
class SurfaceBuffers
{
public:
    /// What one group holds on the graphics card (for the tests' dump)
    struct GroupSummary
    {
        qsizetype firstSlab = 0;
        qsizetype endSlab = 0;
        int patchCount = 0;
        qint64 indexCount = 0;
        qint64 vertexCount = 0;
    };

    void setGroups(const QVector<qsizetype> &groupStarts);
    void add(qsizetype group, const SurfacePatch &patch);
    void replaceGroup(qsizetype group, const QVector<SlabGroup> &newGroups);
    void clear();
    QVector<qsizetype> groupStarts() const;
    qsizetype slabCount() const;
    bool bounds(double *limits) const;
    void draw(QOpenGLShaderProgram &program, bool isUsingNormals);
    QVector<GroupSummary> summary() const;

private:
    struct PatchBuffers
    {
        QOpenGLBuffer vertices = QOpenGLBuffer(QOpenGLBuffer::VertexBuffer); /// Position and normal of each vertex
        QOpenGLBuffer indices = QOpenGLBuffer(QOpenGLBuffer::IndexBuffer);   /// Three vertex numbers a triangle
        int indexCount = 0;
        int vertexCount = 0;
        float lowest[3] = {};  /// Lowest x, y and z of its vertices
        float highest[3] = {}; /// Highest x, y and z of its vertices
    };

    struct GroupBuffers
    {
        qsizetype firstSlab = 0;
        qsizetype endSlab = 0; /// The slab after its last
        QList<PatchBuffers> patches;
    };

    static PatchBuffers upload(const SurfacePatch &patch);

    QList<GroupBuffers> m_groups;
};

#endif // SURFACEBUFFERS_H
