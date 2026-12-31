/**
 * @file
 * Header: Surface Patches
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

#ifndef SURFACEPATCHES_H
#define SURFACEPATCHES_H

#include <QVector>

/**
 *
 * A piece of a surface as the graphics card takes it. Its corners share vertices; a vertex on the border of two
 * patches is in both, with the same normal, so no seam shows.
 *
 **/
struct SurfacePatch
{
    QVector<float> vertices;  /// x, y, z, then the normal's x, y, z, of each vertex
    QVector<quint32> indices; /// Three a triangle: numbers of vertices in this patch
};

/**
 *
 * Turns a mesh (x, y, z of each vertex; three vertex numbers a triangle) into normals and patches for drawing.
 * Uses no GUI and no global state.
 *
 **/
namespace SurfacePatches {

QVector<float> vertexNormals(const QVector<float> &vertices, const QVector<int> &triangles);
QVector<qsizetype> patchStarts(qsizetype triangleCount, const QVector<qsizetype> &slabStarts, qsizetype maxTriangles);
SurfacePatch makePatch(const QVector<float> &vertices, const QVector<float> &normals, const QVector<int> &triangles, qsizetype firstTriangle, qsizetype endTriangle);

}

#endif // SURFACEPATCHES_H
