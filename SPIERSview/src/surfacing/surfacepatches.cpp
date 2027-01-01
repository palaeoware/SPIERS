/**
 * @file
 * Source: Surface Patches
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

#include "surfacing/surfacepatches.h"

#include <QThreadPool>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace {

const qsizetype TRIANGLES_PER_CHUNK = 16384; /// Triangles whose lowest and highest vertex are noted together
const qsizetype MIN_VERTICES_PER_RANGE = 32768; /// Fewer vertices than this are not worth a task of their own
const int RANGES_PER_THREAD = 4; /// So that threads finishing early find more to do
const float SHORTEST_NORMAL = 1e-6f; /// Normals no longer than this are left as they are
const qsizetype FLOATS_PER_PATCH_VERTEX = 6; /// Position and normal
const quint32 NOT_NUMBERED = std::numeric_limits<quint32>::max();
const qsizetype MAX_TABLE_ENTRIES_PER_CORNER = 8; /// A patch whose vertices are spread wider is numbered by sorting

/// The lowest and highest vertex used by a chunk of triangles
struct ChunkReach
{
    int lowest = std::numeric_limits<int>::max();
    int highest = -1;
};

/// The vertices one task works out
struct VertexRange
{
    qsizetype first;
    qsizetype end;
};

/**
 *
 * Calls work(item) for every item, on the pool's threads if isThreaded. Code already on one of those threads must
 * not ask for more of them: if all of them do, each waits for ever for the others.
 *
 **/
template<typename Item, typename Work>
void forEachItem(QVector<Item> &items, bool isThreaded, Work work)
{
    if (isThreaded) QtConcurrent::blockingMap(items, work);
    else std::for_each(items.begin(), items.end(), work);
}

/**
 *
 * Works out the normals of a range of vertices. It adds up the triangles in the mesh's order, whatever the ranges
 * are, so the result does not depend on the number of threads.
 *
 **/
void sumNormals(const QVector<float> &vertices, const QVector<int> &triangles, const QVector<ChunkReach> &chunks, const VertexRange &range, float *normals)
{
    const float *position = vertices.constData();
    const int *triangleCorners = triangles.constData();
    const qsizetype triangleCount = triangles.size() / 3;
    const auto isInRange = [&range](int vertex)
    {
        return vertex >= range.first && vertex < range.end;
    };

    for (qsizetype chunk = 0; chunk < chunks.size(); chunk++)
    {
        if (chunks.at(chunk).highest < range.first || chunks.at(chunk).lowest >= range.end) continue;

        const qsizetype end = std::min(triangleCount, (chunk + 1) * TRIANGLES_PER_CHUNK);
        for (qsizetype triangle = chunk * TRIANGLES_PER_CHUNK; triangle < end; triangle++)
        {
            const int *corners = triangleCorners + triangle * 3;
            if (!isInRange(corners[0]) && !isInRange(corners[1]) && !isInRange(corners[2])) continue;

            const float *p0 = position + static_cast<qsizetype>(corners[0]) * 3;
            const float *p1 = position + static_cast<qsizetype>(corners[1]) * 3;
            const float *p2 = position + static_cast<qsizetype>(corners[2]) * 3;
            const double ax = static_cast<double>(p1[0]) - static_cast<double>(p0[0]);
            const double ay = static_cast<double>(p1[1]) - static_cast<double>(p0[1]);
            const double az = static_cast<double>(p1[2]) - static_cast<double>(p0[2]);
            const double bx = static_cast<double>(p2[0]) - static_cast<double>(p0[0]);
            const double by = static_cast<double>(p2[1]) - static_cast<double>(p0[1]);
            const double bz = static_cast<double>(p2[2]) - static_cast<double>(p0[2]);
            const float faceX = static_cast<float>(ay * bz - az * by);
            const float faceY = static_cast<float>(az * bx - ax * bz);
            const float faceZ = static_cast<float>(ax * by - ay * bx);

            for (int corner = 0; corner < 3; corner++)
            {
                if (!isInRange(corners[corner])) continue;
                float *normal = normals + static_cast<qsizetype>(corners[corner]) * 3;
                normal[0] += faceX;
                normal[1] += faceY;
                normal[2] += faceZ;
            }
        }
    }

    for (qsizetype vertex = range.first; vertex < range.end; vertex++)
    {
        float *normal = normals + vertex * 3;
        const float length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (length > SHORTEST_NORMAL)
        {
            normal[0] /= length;
            normal[1] /= length;
            normal[2] /= length;
        }
    }
}

/**
 *
 * SurfacePatches::vertexNormals(), on the pool's threads or on this one alone.
 *
 **/
QVector<float> sumAllNormals(const QVector<float> &vertices, const QVector<int> &triangles, bool isThreaded)
{
    QVector<float> normals(vertices.size(), 0.0f);
    const qsizetype vertexCount = vertices.size() / 3;
    const qsizetype triangleCount = triangles.size() / 3;
    if (triangleCount == 0) return normals;

    // Which vertices each chunk of triangles uses
    QVector<ChunkReach> chunks((triangleCount + TRIANGLES_PER_CHUNK - 1) / TRIANGLES_PER_CHUNK);
    ChunkReach *firstChunk = chunks.data();
    forEachItem(chunks, isThreaded, [&triangles, firstChunk](ChunkReach &chunk)
    {
        const qsizetype start = (&chunk - firstChunk) * TRIANGLES_PER_CHUNK * 3;
        const qsizetype end = std::min(triangles.size() / 3 * 3, start + TRIANGLES_PER_CHUNK * 3);
        const auto [lowest, highest] = std::minmax_element(triangles.constData() + start, triangles.constData() + end);
        chunk.lowest = *lowest;
        chunk.highest = *highest;
    });

    // Share the vertices out. The surface is in slice order, so each range of them is used by few chunks
    const qsizetype threadCount = isThreaded ? std::max(1, QThreadPool::globalInstance()->maxThreadCount()) : 1;
    const qsizetype rangeCount = isThreaded ? std::clamp(vertexCount / MIN_VERTICES_PER_RANGE, qsizetype(1), threadCount * RANGES_PER_THREAD) : 1;
    QVector<VertexRange> ranges(rangeCount);
    qsizetype chunksToWalk = 0;
    for (qsizetype i = 0; i < rangeCount; i++)
    {
        ranges[i] = {vertexCount * i / rangeCount, vertexCount * (i + 1) / rangeCount};
        for (const ChunkReach &chunk : std::as_const(chunks))
            if (chunk.highest >= ranges.at(i).first && chunk.lowest < ranges.at(i).end) chunksToWalk++;
    }

    // A mesh in no particular order: every range would walk most of it, so sharing it out gains little
    if (chunksToWalk > chunks.size() * std::max(qsizetype(2), threadCount / 2)) ranges = {{0, vertexCount}};

    float *normalData = normals.data();
    forEachItem(ranges, isThreaded, [&vertices, &triangles, &chunks, normalData](const VertexRange &range)
    {
        sumNormals(vertices, triangles, chunks, range, normalData);
    });
    return normals;
}

/**
 *
 * SurfacePatches::joinSlabs(), on the pool's threads or on this one alone.
 *
 **/
MeshData join(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab, const SurfacePatches::VertexPlacer &placeVertices, bool isThreaded)
{
    MeshData mesh;
    if (endSlab <= firstSlab) return mesh;

    // Where each slab's vertices and triangles go in the mesh
    const qsizetype slabCount = endSlab - firstSlab;
    const QVector<qsizetype> triangleBases = SurfacePatches::slabTriangleStarts(slabs, firstSlab, endSlab);
    QVector<qsizetype> vertexBases(slabCount + 1, 0);
    for (qsizetype i = 0; i < slabCount; i++)
        vertexBases[i + 1] = vertexBases.at(i) + slabs.at(firstSlab + i).vertexCount();
    const int borderVertices = endSlab < slabs.size() ? slabs.at(endSlab).inPlaneVertexCount : 0;

    mesh.vertices.resize((vertexBases.last() + borderVertices) * 3);
    mesh.triangles.resize(triangleBases.last() * 3);
    float *meshVertices = mesh.vertices.data();
    int *meshTriangles = mesh.triangles.data();

    QVector<qsizetype> slabNumbers(slabCount);
    std::iota(slabNumbers.begin(), slabNumbers.end(), 0);
    forEachItem(slabNumbers, isThreaded, [&](const qsizetype &slabNumber)
    {
        const SurfaceSlab &slab = slabs.at(firstSlab + slabNumber);
        placeVertices(slab.vertices.constData(), slab.vertexCount(), meshVertices + vertexBases.at(slabNumber) * 3);

        // Numbers in the slab become numbers in the mesh; a negative one is a vertex of the next slab
        const int ownBase = static_cast<int>(vertexBases.at(slabNumber));
        const int nextBase = static_cast<int>(vertexBases.at(slabNumber + 1));
        int *meshTriangle = meshTriangles + triangleBases.at(slabNumber) * 3;
        for (const int reference : slab.triangles)
            *meshTriangle++ = reference >= 0 ? ownBase + reference : nextBase + ~reference;
    });
    if (borderVertices > 0) placeVertices(slabs.at(endSlab).vertices.constData(), borderVertices, meshVertices + vertexBases.last() * 3);
    return mesh;
}

}

/**
 *
 * The normal of each vertex: the sum of its triangles' normals, larger triangles counting for more, made one long.
 * Works on several threads, with the same result to the last bit as one going through the triangles in order.
 *
 **/
QVector<float> SurfacePatches::vertexNormals(const QVector<float> &vertices, const QVector<int> &triangles)
{
    return sumAllNormals(vertices, triangles, true);
}

/**
 *
 * Shares triangles out into patches of up to maxTriangles: returns the first triangle of each, then triangleCount.
 * slabStarts is the first triangle of each slab, then triangleCount, or empty if there are no slabs. A patch holds
 * whole slabs, so an edit to a slab changes few patches; only a slab too large for one patch is split.
 *
 **/
QVector<qsizetype> SurfacePatches::patchStarts(qsizetype triangleCount, const QVector<qsizetype> &slabStarts, qsizetype maxTriangles)
{
    QVector<qsizetype> starts = {0};
    const auto splitUpTo = [&starts, maxTriangles](qsizetype end)
    {
        while (end - starts.last() > maxTriangles)
            starts.append(starts.last() + maxTriangles);
        if (end > starts.last()) starts.append(end);
    };

    for (qsizetype slab = 0; slab + 1 < slabStarts.size(); slab++)
    {
        const qsizetype slabStart = slabStarts.at(slab);
        const qsizetype slabEnd = slabStarts.at(slab + 1);
        if (slabEnd - starts.last() > maxTriangles && slabStart > starts.last()) starts.append(slabStart);
        if (slabEnd - slabStart > maxTriangles) splitUpTo(slabEnd);
    }
    splitUpTo(triangleCount);
    return starts;
}

/**
 *
 * Makes a patch of the triangles from firstTriangle up to, not including, endTriangle, in the same order. Its
 * vertices are the ones they use, in the mesh's order. Called on several threads at once.
 *
 **/
SurfacePatch SurfacePatches::makePatch(const QVector<float> &vertices, const QVector<float> &normals, const QVector<int> &triangles, qsizetype firstTriangle, qsizetype endTriangle)
{
    SurfacePatch patch;
    if (endTriangle <= firstTriangle) return patch;

    const int *corners = triangles.constData() + firstTriangle * 3;
    const qsizetype cornerCount = (endTriangle - firstTriangle) * 3;
    const auto [lowestCorner, highestCorner] = std::minmax_element(corners, corners + cornerCount);
    const qsizetype lowest = *lowestCorner;
    const qsizetype span = *highestCorner - lowest + 1;

    patch.indices.resize(cornerCount);
    quint32 *indices = patch.indices.data();
    QVector<int> used; // the mesh's number of each of the patch's vertices, rising
    if (span <= cornerCount * MAX_TABLE_ENTRIES_PER_CORNER)
    {
        QVector<quint32> numbers(span, NOT_NUMBERED);
        quint32 *number = numbers.data();
        for (qsizetype i = 0; i < cornerCount; i++)
            number[corners[i] - lowest] = 0;
        for (qsizetype i = 0; i < span; i++)
        {
            if (number[i] == NOT_NUMBERED) continue;
            number[i] = static_cast<quint32>(used.size());
            used.append(static_cast<int>(lowest + i));
        }
        for (qsizetype i = 0; i < cornerCount; i++)
            indices[i] = number[corners[i] - lowest];
    }
    else
    {
        used = QVector<int>(corners, corners + cornerCount);
        std::sort(used.begin(), used.end());
        used.erase(std::unique(used.begin(), used.end()), used.end());
        for (qsizetype i = 0; i < cornerCount; i++)
            indices[i] = static_cast<quint32>(std::lower_bound(used.constBegin(), used.constEnd(), corners[i]) - used.constBegin());
    }

    patch.vertices.resize(used.size() * FLOATS_PER_PATCH_VERTEX);
    float *patchVertex = patch.vertices.data();
    for (const int vertex : std::as_const(used))
    {
        const qsizetype start = static_cast<qsizetype>(vertex) * 3;
        patchVertex = std::copy_n(vertices.constData() + start, 3, patchVertex);
        patchVertex = std::copy_n(normals.constData() + start, 3, patchVertex);
    }

    const float *position = patch.vertices.constData();
    std::copy_n(position, 3, patch.lowest);
    std::copy_n(position, 3, patch.highest);
    for (qsizetype vertex = 1; vertex < used.size(); vertex++)
    {
        position += FLOATS_PER_PATCH_VERTEX;
        for (int axis = 0; axis < 3; axis++)
        {
            patch.lowest[axis] = std::min(patch.lowest[axis], position[axis]);
            patch.highest[axis] = std::max(patch.highest[axis], position[axis]);
        }
    }
    return patch;
}

/**
 *
 * Joins the slabs from firstSlab up to, not including, endSlab into one mesh: their vertices and triangles in slab
 * order. Their last triangles use vertices lying in the slice of slab endSlab, so those come after the rest.
 *
 **/
MeshData SurfacePatches::joinSlabs(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab, const VertexPlacer &placeVertices)
{
    return join(slabs, firstSlab, endSlab, placeVertices, true);
}

/**
 *
 * The first triangle of each slab in the mesh joinSlabs() makes of them, then the number of triangles.
 *
 **/
QVector<qsizetype> SurfacePatches::slabTriangleStarts(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab)
{
    QVector<qsizetype> starts = {0};
    for (qsizetype slab = firstSlab; slab < endSlab; slab++)
        starts.append(starts.last() + slabs.at(slab).triangleCount());
    return starts;
}

/**
 *
 * Shares slabs out into groups of up to maxTriangles, each as large as fits: returns the first slab of each, then
 * endSlab. A slab with more triangles than that is a group of its own.
 *
 **/
QVector<qsizetype> SurfacePatches::groupStarts(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab, qsizetype maxTriangles)
{
    QVector<qsizetype> starts = {firstSlab};
    qsizetype triangles = 0;
    for (qsizetype slab = firstSlab; slab < endSlab; slab++)
    {
        const qsizetype slabTriangles = slabs.at(slab).triangleCount();
        if (triangles + slabTriangles > maxTriangles && slab > starts.last())
        {
            starts.append(slab);
            triangles = 0;
        }
        triangles += slabTriangles;
    }
    if (endSlab > firstSlab) starts.append(endSlab);
    return starts;
}

/**
 *
 * The groups, in rising order, that look different once some slabs have been rebuilt. Triangles of the slabs on
 * either side of a rebuilt one share vertices with it, so their shading changes too.
 *
 **/
QVector<qsizetype> SurfacePatches::groupsToRemake(const QVector<qsizetype> &groupStarts, const QVector<int> &rebuiltSlabs)
{
    QVector<qsizetype> groups;
    if (groupStarts.size() < 2) return groups;

    for (const int rebuiltSlab : rebuiltSlabs)
    {
        for (qsizetype slab = std::max(qsizetype(0), qsizetype(rebuiltSlab) - 1); slab <= qsizetype(rebuiltSlab) + 1 && slab < groupStarts.last(); slab++)
            groups.append(std::upper_bound(groupStarts.constBegin(), groupStarts.constEnd(), slab) - groupStarts.constBegin() - 1);
    }
    std::sort(groups.begin(), groups.end());
    groups.erase(std::unique(groups.begin(), groups.end()), groups.end());
    return groups;
}

/**
 *
 * The first slab of each group that one should become, then endSlab: itself, unless it has grown past maxTriangles.
 * It is then split into groups half that size, so that they have room to grow.
 *
 **/
QVector<qsizetype> SurfacePatches::splitGroup(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab, qsizetype maxTriangles)
{
    if (slabTriangleStarts(slabs, firstSlab, endSlab).last() <= maxTriangles) return {firstSlab, endSlab};
    return groupStarts(slabs, firstSlab, endSlab, std::max(qsizetype(1), maxTriangles / 2));
}

/**
 *
 * Makes the patches of a group again from its slabs, the same to the last bit as from the whole surface: of the
 * groups it is split into, if it has grown too large (splitGroup()).
 * Uses only the thread it is called on, so that several groups can be made at once on the pool's.
 *
 **/
QVector<SlabGroup> SurfacePatches::remakeGroup(const QVector<SurfaceSlab> &slabs, qsizetype firstSlab, qsizetype endSlab, const VertexPlacer &placeVertices, qsizetype maxTriangles)
{
    // One slab more either side: together they hold every triangle at any vertex of the group, so its normals are right
    const qsizetype firstJoined = std::max(qsizetype(0), firstSlab - 1);
    const qsizetype endJoined = std::min(slabs.size(), endSlab + 1);
    const MeshData mesh = join(slabs, firstJoined, endJoined, placeVertices, false);
    const QVector<float> normals = sumAllNormals(mesh.vertices, mesh.triangles, false);
    const QVector<qsizetype> slabStarts = slabTriangleStarts(slabs, firstJoined, endJoined);

    const QVector<qsizetype> newStarts = splitGroup(slabs, firstSlab, endSlab, maxTriangles);

    QVector<SlabGroup> groups;
    for (qsizetype i = 0; i + 1 < newStarts.size(); i++)
    {
        SlabGroup group;
        group.firstSlab = newStarts.at(i);
        group.endSlab = newStarts.at(i + 1);
        const qsizetype firstTriangle = slabStarts.at(group.firstSlab - firstJoined);
        const QVector<qsizetype> starts = patchStarts(slabStarts.at(group.endSlab - firstJoined) - firstTriangle, QVector<qsizetype>(), maxTriangles);
        for (qsizetype patch = 0; patch + 1 < starts.size(); patch++)
            group.patches.append(makePatch(mesh.vertices, normals, mesh.triangles, firstTriangle + starts.at(patch), firstTriangle + starts.at(patch + 1)));
        groups.append(group);
    }
    return groups;
}
