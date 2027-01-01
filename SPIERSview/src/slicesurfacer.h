/**
 * @file
 * Header: Surface extraction from a stack of binary slices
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

#ifndef SLICESURFACER_H
#define SLICESURFACER_H

#include <QVector>
#include <QtGlobal>

#include <functional>

/**
 *
 * The part of a surface that belongs to one slice: its vertices, and the triangles between it and the next slice.
 *
 * A slab owns the vertices lying in its slice, numbered first, and then those half way to the next slice. Its
 * triangles use its own vertices and the in-plane ones of the next slab. So a slab depends only on its slice and
 * the next, and a change to one slice changes only two slabs. Keep that numbering: the slab before a rebuilt one
 * still refers to its in-plane vertices.
 *
 **/
struct SurfaceSlab
{
    QVector<int> vertices;      /// x, y, z of each vertex, in half pixels and half slices
    QVector<int> triangles;     /// Three vertices each: n is vertex n of this slab, a negative r is vertex ~r of the next slab
    int inPlaneVertexCount = 0; /// How many vertices lie in the slice itself
    qint64 voxelCount = 0;      /// Pixels inside in the slice; 0 for the last slice, which has never been counted

    int vertexCount() const
    {
        return static_cast<int>(vertices.size() / 3);
    }

    int triangleCount() const
    {
        return static_cast<int>(triangles.size() / 3);
    }
};

/**
 *
 * Extracts the surface of a stack of binary slices with marching cubes, on several threads.
 *
 * Slices are packed to one bit a pixel, so cells the surface crosses are found 64 at a time, and a vertex number
 * comes from counting bits: no table of edges is needed, and every slab is independent of the others.
 * Uses no GUI and no global state.
 *
 **/
class SliceSurfacer
{
public:
    /// Fills in width * height bytes, row by row (0 is outside), or returns false for an empty slice. The buffer
    /// arrives zeroed. Called once a slice, from several threads at once.
    using SliceLoader = std::function<bool(int slice, unsigned char *pixels)>;

    /// Told the slices done and triangles made so far, on the thread that called surface()
    using ProgressHandler = std::function<void(int slicesDone, qint64 triangles)>;

    SliceSurfacer(int width, int height, int sliceCount);

    void surface(const SliceLoader &loadSlice, const ProgressHandler &progress = ProgressHandler());
    QVector<int> updateSlabs(QVector<SurfaceSlab> &slabs, const QVector<int> &changedSlices, const SliceLoader &loadSlice) const;
    void setSlicesPerBatch(int slices);
    QVector<SurfaceSlab> takeSlabs();
    qint64 triangleCount() const;
    qint64 voxelCount() const;

private:
    /// A slice, one bit a pixel, m_wordsPerRow words a row. No words at all: an empty slice
    using BitSlice = QVector<quint64>;

    /// The pixels whose edge in one direction the surface crosses, and how many come before each word
    struct EdgeSet
    {
        QVector<quint64> crossed;
        QVector<int> countBefore;
    };

    /// The crossed edges starting at a slice's pixels. No words in the sets: none are crossed
    struct SliceEdges
    {
        EdgeSet alongX;
        EdgeSet alongY;
        EdgeSet alongZ;
        int inPlaneCount = 0;
        int count = 0;
    };

    void makeSlabs(int firstSlab, int endSlab, SurfaceSlab *slabs, const SliceLoader &loadSlice, const std::function<void(int slabsDone)> &batchDone = {}) const;
    BitSlice packSlice(const unsigned char *pixels) const;
    void findInPlaneEdges(const BitSlice &slice, SliceEdges &edges) const;
    void findEdgesToNext(const BitSlice &slice, const BitSlice &next, SliceEdges &edges) const;
    int countCrossed(EdgeSet &set, int firstNumber) const;
    int vertexNumber(const EdgeSet &set, int x, int y) const;
    int *writeVertices(const EdgeSet &set, int xOffset, int yOffset, int z, int *vertex) const;
    void makeVertices(const SliceEdges &edges, int slice, SurfaceSlab &slab) const;
    void makeTriangles(const BitSlice &slice, const BitSlice &next, const SliceEdges &edges, const SliceEdges &nextEdges, SurfaceSlab &slab) const;

    int m_width;                 /// Pixels in a row
    int m_height;                /// Rows in a slice
    int m_sliceCount;            /// Slices in the volume
    int m_wordsPerRow;           /// 64-bit words holding a row of pixels
    int m_slicesPerBatch;        /// Slices worked on at a time: limits the memory for the working tables
    qint64 m_triangleCount = 0;  /// Triangles in the surface
    qint64 m_voxelCount = 0;     /// Pixels inside, all slices but the last
    QVector<SurfaceSlab> m_slabs;
};

#endif // SLICESURFACER_H
