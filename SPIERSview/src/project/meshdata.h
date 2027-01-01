/**
 * @file
 * Header: MeshData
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

#ifndef MESHDATA_H
#define MESHDATA_H

#include <QVector>

/**
 * @brief Plain C++ replacement for vtkPolyData.
 * Holds triangle mesh geometry as flat arrays of vertices and triangle indices,
 * plus per-vertex normals computed without VTK.
 */
struct MeshData
{
    QVector<float> vertices;   // x,y,z per vertex (3 floats each)
    QVector<float> normals;    // nx,ny,nz per vertex (3 floats each)
    QVector<int>   triangles;  // 3 vertex indices per triangle

    void clear() { vertices.clear(); normals.clear(); triangles.clear(); }
    int vertexCount()   const { return vertices.size()  / 3; }
    int triangleCount() const { return triangles.size() / 3; }
};

#endif // MESHDATA_H
