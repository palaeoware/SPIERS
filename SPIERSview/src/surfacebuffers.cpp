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

#include "surfacebuffers.h"
#include "surfacepatches.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>

namespace {

const int BYTES_PER_VERTEX = 6 * static_cast<int>(sizeof(GLfloat));  /// Position and normal
const int NORMAL_OFFSET = 3 * static_cast<int>(sizeof(GLfloat));     /// Where a vertex's normal starts

}

/**
 *
 * Copies a patch to the graphics card.
 *
 **/
void SurfaceBuffers::add(const SurfacePatch &patch)
{
    PatchBuffers buffers;
    buffers.indexCount = static_cast<int>(patch.indices.size());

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

    m_patches.append(buffers);
}

/**
 *
 * Frees the graphics card's copy of the surface.
 *
 **/
void SurfaceBuffers::clear()
{
    m_patches = QList<PatchBuffers>();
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
    for (PatchBuffers &patch : m_patches)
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
