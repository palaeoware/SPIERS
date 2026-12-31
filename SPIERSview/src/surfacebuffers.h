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

class QOpenGLShaderProgram;
struct SurfacePatch;

/**
 *
 * One object's surface on the graphics card, in patches. Needs the drawing widget's context to be current for
 * every call, and when it is destroyed.
 *
 **/
class SurfaceBuffers
{
public:
    void add(const SurfacePatch &patch);
    void clear();
    void draw(QOpenGLShaderProgram &program, bool isUsingNormals);

private:
    struct PatchBuffers
    {
        QOpenGLBuffer vertices = QOpenGLBuffer(QOpenGLBuffer::VertexBuffer); /// Position and normal of each vertex
        QOpenGLBuffer indices = QOpenGLBuffer(QOpenGLBuffer::IndexBuffer);   /// Three vertex numbers a triangle
        int indexCount = 0;
    };

    QList<PatchBuffers> m_patches;
};

#endif // SURFACEBUFFERS_H
