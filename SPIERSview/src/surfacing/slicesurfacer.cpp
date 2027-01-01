/**
 * @file
 * Source: Surface extraction from a stack of binary slices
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

#include "surfacing/marchingcubestables.h"
#include "surfacing/slicesurfacer.h"

#include <QThreadPool>
#include <QtAlgorithms>
#include <QtConcurrent/QtConcurrent>

#include <algorithm>
#include <numeric>

namespace {

const int BITS_PER_WORD = 64;
const int MIN_SLICES_PER_BATCH = 16;
const int SLICES_PER_THREAD = 4;

/**
 *
 * Runs work(i) for each i from first up to (not including) last on the pool's threads, and waits for them all.
 *
 **/
template<typename Work>
void forEachInParallel(int first, int last, Work work)
{
    if (last <= first) return;
    QVector<int> indices(last - first);
    std::iota(indices.begin(), indices.end(), first);
    QtConcurrent::blockingMap(indices, [&work](int &index)
    {
        work(index);
    });
}

}

/**
 *
 * Construct a surfacer for a volume of sliceCount slices of width x height pixels.
 *
 **/
SliceSurfacer::SliceSurfacer(int width, int height, int sliceCount)
{
    m_width = width;
    m_height = height;
    m_sliceCount = sliceCount;
    m_wordsPerRow = (qMax(width, 0) + BITS_PER_WORD - 1) / BITS_PER_WORD;
    m_slicesPerBatch = qMax(MIN_SLICES_PER_BATCH, SLICES_PER_THREAD * QThreadPool::globalInstance()->maxThreadCount());
}

/**
 *
 * Set how many slices are worked on at a time. The surface does not depend on it.
 *
 **/
void SliceSurfacer::setSlicesPerBatch(int slices)
{
    m_slicesPerBatch = qMax(1, slices);
}

/**
 *
 * Extract the surface.
 *
 **/
void SliceSurfacer::surface(const SliceLoader &loadSlice, const ProgressHandler &progress)
{
    m_slabs.clear();
    m_triangleCount = 0;
    m_voxelCount = 0;
    if (m_width < 2 || m_height < 2 || m_sliceCount < 2) return;

    m_slabs.resize(m_sliceCount);
    const SurfaceSlab *slabs = m_slabs.data();
    int countedSlabs = 0;
    makeSlabs(0, m_sliceCount, m_slabs.data(), loadSlice, [&](int slabsDone)
    {
        for (; countedSlabs < slabsDone; countedSlabs++)
        {
            m_triangleCount += slabs[countedSlabs].triangleCount();
            m_voxelCount += slabs[countedSlabs].voxelCount;
        }
        if (progress) progress(slabsDone, m_triangleCount);
    });
}

/**
 *
 * Bring slabs that surface() made up to date with slices that have changed since. A slab depends on its slice and
 * the next, so each changed slice has two slabs made again: its own and the one before. The slab before those
 * refers to in-plane vertices whose slice has not changed, so their numbers still hold.
 *
 * Returns the slabs made again, in rising order: none if slabs is not a surface of this size.
 *
 **/
QVector<int> SliceSurfacer::updateSlabs(QVector<SurfaceSlab> &slabs, const QVector<int> &changedSlices, const SliceLoader &loadSlice) const
{
    QVector<int> staleSlabs;
    if (m_width < 2 || m_height < 2 || m_sliceCount < 2 || slabs.size() != m_sliceCount) return staleSlabs;

    for (const int slice : changedSlices)
    {
        if (slice < 0 || slice >= m_sliceCount) continue;
        if (slice > 0) staleSlabs.append(slice - 1);
        staleSlabs.append(slice);
    }
    std::sort(staleSlabs.begin(), staleSlabs.end());
    staleSlabs.erase(std::unique(staleSlabs.begin(), staleSlabs.end()), staleSlabs.end());

    // Each run of neighbouring slabs at once, so that no slice is loaded twice
    SurfaceSlab *slabData = slabs.data();
    for (qsizetype start = 0; start < staleSlabs.size();)
    {
        qsizetype end = start + 1;
        while (end < staleSlabs.size() && staleSlabs.at(end) == staleSlabs.at(end - 1) + 1) end++;
        makeSlabs(staleSlabs.at(start), staleSlabs.at(end - 1) + 1, slabData, loadSlice);
        start = end;
    }
    return staleSlabs;
}

/**
 *
 * Make the slabs from firstSlab up to, not including, endSlab. Each batch loads its slices, finds the crossed edges
 * (which numbers the vertices), then makes the triangles. The slice after the batch is loaded too, and kept for the
 * next batch. slabs is the first slab of the whole surface.
 *
 **/
void SliceSurfacer::makeSlabs(int firstSlab, int endSlab, SurfaceSlab *slabs, const SliceLoader &loadSlice, const std::function<void(int slabsDone)> &batchDone) const
{
    BitSlice carriedSlice;
    int loadedSlices = firstSlab;

    for (int first = firstSlab; first < endSlab; first += qMin(m_slicesPerBatch, endSlab - first))
    {
        const int last = first + qMin(m_slicesPerBatch, endSlab - first);

        // One more than the batch: the slice after it, or an empty one after the last slice
        QVector<BitSlice> sliceStore(last - first + 1);
        QVector<SliceEdges> edgeStore(last - first + 1);
        BitSlice *slices = sliceStore.data();
        SliceEdges *edges = edgeStore.data();

        slices[0] = carriedSlice;
        const int loadEnd = qMin(last + 1, m_sliceCount);
        forEachInParallel(loadedSlices, loadEnd, [&](int slice)
        {
            QByteArray pixels(static_cast<qsizetype>(m_width) * m_height, 0);
            unsigned char *pixelData = reinterpret_cast<unsigned char *>(pixels.data());
            if (loadSlice(slice, pixelData)) slices[slice - first] = packSlice(pixelData);
        });
        loadedSlices = loadEnd;

        forEachInParallel(first, last + 1, [&](int slice)
        {
            const int index = slice - first;
            findInPlaneEdges(slices[index], edges[index]);
            if (slice == last) return;

            slabs[slice] = SurfaceSlab();
            if (slice + 1 < m_sliceCount)
            {
                findEdgesToNext(slices[index], slices[index + 1], edges[index]);
                qint64 voxels = 0;
                for (const quint64 word : std::as_const(slices[index])) voxels += qPopulationCount(word);
                slabs[slice].voxelCount = voxels;
            }
            makeVertices(edges[index], slice, slabs[slice]);
        });

        forEachInParallel(first, qMin(last, m_sliceCount - 1), [&](int slice)
        {
            const int index = slice - first;
            makeTriangles(slices[index], slices[index + 1], edges[index], edges[index + 1], slabs[slice]);
        });

        carriedSlice = slices[last - first];
        if (batchDone) batchDone(last);
    }
}

/**
 *
 * Hand over the surface, one slab a slice, leaving none here.
 *
 **/
QVector<SurfaceSlab> SliceSurfacer::takeSlabs()
{
    QVector<SurfaceSlab> slabs;
    slabs.swap(m_slabs);
    m_triangleCount = 0;
    m_voxelCount = 0;
    return slabs;
}

/**
 *
 * The number of triangles in the surface.
 *
 **/
qint64 SliceSurfacer::triangleCount() const
{
    return m_triangleCount;
}

/**
 *
 * The number of pixels inside, over all the slices but the last (which has never been counted).
 *
 **/
qint64 SliceSurfacer::voxelCount() const
{
    return m_voxelCount;
}

/**
 *
 * Pack a slice's bytes to one bit a pixel. A slice with nothing in it gives no words.
 *
 **/
SliceSurfacer::BitSlice SliceSurfacer::packSlice(const unsigned char *pixels) const
{
    BitSlice packed(static_cast<qsizetype>(m_wordsPerRow) * m_height, 0);
    quint64 *word = packed.data();
    quint64 anything = 0;
    for (int y = 0; y < m_height; y++)
    {
        const unsigned char *row = pixels + static_cast<qsizetype>(y) * m_width;
        for (int start = 0; start < m_width; start += BITS_PER_WORD)
        {
            const int bits = qMin(BITS_PER_WORD, m_width - start);
            quint64 value = 0;
            for (int bit = 0; bit < bits; bit++) value |= static_cast<quint64>(row[start + bit] != 0) << bit;
            anything |= value;
            *word++ = value;
        }
    }
    if (!anything) packed.clear();
    return packed;
}

/**
 *
 * Find the crossed edges lying in a slice, and number them: along x first, then along y.
 *
 **/
void SliceSurfacer::findInPlaneEdges(const BitSlice &slice, SliceEdges &edges) const
{
    if (slice.isEmpty()) return;

    edges.alongX.crossed.resize(slice.size());
    edges.alongY.crossed.resize(slice.size());
    const quint64 *words = slice.constData();
    quint64 *crossedX = edges.alongX.crossed.data();
    quint64 *crossedY = edges.alongY.crossed.data();

    // The last pixel of a row has no neighbour to its right
    const quint64 lastWordMask = ~(quint64(1) << ((m_width - 1) % BITS_PER_WORD));
    const int lastWord = m_wordsPerRow - 1;

    for (int y = 0; y < m_height; y++)
    {
        const qsizetype rowStart = static_cast<qsizetype>(y) * m_wordsPerRow;
        for (int w = 0; w < m_wordsPerRow; w++)
        {
            const qsizetype index = rowStart + w;
            const quint64 here = words[index];
            const quint64 fromNextWord = (w < lastWord) ? words[index + 1] << (BITS_PER_WORD - 1) : 0;
            crossedX[index] = here ^ ((here >> 1) | fromNextWord);
            crossedY[index] = (y + 1 < m_height) ? here ^ words[index + m_wordsPerRow] : 0;
        }
        crossedX[rowStart + lastWord] &= lastWordMask;
    }

    edges.inPlaneCount = countCrossed(edges.alongY, countCrossed(edges.alongX, 0));
    edges.count = edges.inPlaneCount;
}

/**
 *
 * Find the crossed edges from a slice to the next, numbered after the in-plane ones.
 *
 **/
void SliceSurfacer::findEdgesToNext(const BitSlice &slice, const BitSlice &next, SliceEdges &edges) const
{
    if (slice.isEmpty() && next.isEmpty()) return;

    QVector<quint64> &crossed = edges.alongZ.crossed;
    if (slice.isEmpty()) crossed = next;
    else
    {
        crossed = slice;
        if (!next.isEmpty())
        {
            quint64 *words = crossed.data();
            const quint64 *nextWords = next.constData();
            for (qsizetype i = 0; i < crossed.size(); i++) words[i] ^= nextWords[i];
        }
    }
    edges.count = countCrossed(edges.alongZ, edges.inPlaneCount);
}

/**
 *
 * Number a set's edges from firstNumber up, and return the number after the last.
 *
 **/
int SliceSurfacer::countCrossed(EdgeSet &set, int firstNumber) const
{
    set.countBefore.resize(set.crossed.size());
    const quint64 *crossed = set.crossed.constData();
    int *countBefore = set.countBefore.data();
    int number = firstNumber;
    for (qsizetype i = 0; i < set.crossed.size(); i++)
    {
        countBefore[i] = number;
        number += static_cast<int>(qPopulationCount(crossed[i]));
    }
    return number;
}

/**
 *
 * The number of the vertex on the edge starting at pixel (x, y). The edge must be a crossed one.
 *
 **/
inline int SliceSurfacer::vertexNumber(const EdgeSet &set, int x, int y) const
{
    const qsizetype index = static_cast<qsizetype>(y) * m_wordsPerRow + x / BITS_PER_WORD;
    const quint64 earlierBits = (quint64(1) << (x % BITS_PER_WORD)) - 1;
    return set.countBefore.constData()[index] + static_cast<int>(qPopulationCount(set.crossed.constData()[index] & earlierBits));
}

/**
 *
 * Write the positions of a set's vertices, in number order, and return where the next one goes.
 *
 **/
int *SliceSurfacer::writeVertices(const EdgeSet &set, int xOffset, int yOffset, int z, int *vertex) const
{
    if (set.crossed.isEmpty()) return vertex;
    const quint64 *crossed = set.crossed.constData();
    for (int y = 0; y < m_height; y++)
    {
        for (int w = 0; w < m_wordsPerRow; w++)
        {
            for (quint64 left = *crossed++; left; left &= left - 1)
            {
                const int x = w * BITS_PER_WORD + static_cast<int>(qCountTrailingZeroBits(left));
                *vertex++ = 2 * x + xOffset;
                *vertex++ = 2 * y + yOffset;
                *vertex++ = z;
            }
        }
    }
    return vertex;
}

/**
 *
 * Make a slab's vertices: half way along each crossed edge.
 *
 **/
void SliceSurfacer::makeVertices(const SliceEdges &edges, int slice, SurfaceSlab &slab) const
{
    slab.inPlaneVertexCount = edges.inPlaneCount;
    slab.vertices.resize(3 * static_cast<qsizetype>(edges.count));
    int *vertex = slab.vertices.data();
    vertex = writeVertices(edges.alongX, 1, 0, 2 * slice, vertex);
    vertex = writeVertices(edges.alongY, 0, 1, 2 * slice, vertex);
    writeVertices(edges.alongZ, 0, 0, 2 * slice + 1, vertex);
}

/**
 *
 * Make the triangles between a slice and the next. A cell's corners 0 to 3 are pixels (x, y), (x + 1, y),
 * (x + 1, y - 1) and (x, y - 1) of this slice, and 4 to 7 the same of the next.
 *
 **/
void SliceSurfacer::makeTriangles(const BitSlice &slice, const BitSlice &next, const SliceEdges &edges, const SliceEdges &nextEdges, SurfaceSlab &slab) const
{
    if (slice.isEmpty() && next.isEmpty()) return;

    const QVector<quint64> blankRow(m_wordsPerRow, 0);
    const int lastWord = m_wordsPerRow - 1;
    const int lastWordCells = (m_width - 1) % BITS_PER_WORD;
    const quint64 lastWordMask = (quint64(1) << lastWordCells) - 1;

    // A closed surface has about two triangles a vertex
    slab.triangles.reserve(6 * static_cast<qsizetype>(edges.count));

    for (int y = 1; y < m_height; y++)
    {
        const qsizetype rowStart = static_cast<qsizetype>(y) * m_wordsPerRow;
        const quint64 *front = slice.isEmpty() ? blankRow.constData() : slice.constData() + rowStart;
        const quint64 *back = slice.isEmpty() ? blankRow.constData() : front - m_wordsPerRow;
        const quint64 *nextFront = next.isEmpty() ? blankRow.constData() : next.constData() + rowStart;
        const quint64 *nextBack = next.isEmpty() ? blankRow.constData() : nextFront - m_wordsPerRow;

        for (int w = 0; w < m_wordsPerRow; w++)
        {
            // The pixels to the right of each row's, lined up with it
            auto shifted = [w, lastWord](const quint64 *row)
            {
                return (row[w] >> 1) | ((w < lastWord) ? row[w + 1] << (BITS_PER_WORD - 1) : 0);
            };
            const quint64 corners[8] =
            {
                front[w], shifted(front), shifted(back), back[w],
                nextFront[w], shifted(nextFront), shifted(nextBack), nextBack[w]
            };

            // The surface crosses a cell whose corners are neither all outside nor all inside
            quint64 anyInside = 0;
            quint64 allInside = ~quint64(0);
            for (const quint64 corner : corners)
            {
                anyInside |= corner;
                allInside &= corner;
            }
            quint64 cells = anyInside & ~allInside;
            if (w == lastWord) cells &= lastWordMask;

            for (; cells; cells &= cells - 1)
            {
                const int bit = static_cast<int>(qCountTrailingZeroBits(cells));
                const int x = w * BITS_PER_WORD + bit;
                int cellCase = 0;
                for (int corner = 0; corner < 8; corner++) cellCase |= static_cast<int>((corners[corner] >> bit) & 1) << corner;

                int references[15];
                int count = 0;
                for (const int *edge = MARCHING_CUBES_TRIANGLES[cellCase]; *edge != -1; edge++)
                {
                    int reference = 0;
                    switch (*edge)
                    {
                    case 0: reference = vertexNumber(edges.alongX, x, y); break;
                    case 1: reference = vertexNumber(edges.alongY, x + 1, y - 1); break;
                    case 2: reference = vertexNumber(edges.alongX, x, y - 1); break;
                    case 3: reference = vertexNumber(edges.alongY, x, y - 1); break;
                    case 4: reference = ~vertexNumber(nextEdges.alongX, x, y); break;
                    case 5: reference = ~vertexNumber(nextEdges.alongY, x + 1, y - 1); break;
                    case 6: reference = ~vertexNumber(nextEdges.alongX, x, y - 1); break;
                    case 7: reference = ~vertexNumber(nextEdges.alongY, x, y - 1); break;
                    case 8: reference = vertexNumber(edges.alongZ, x, y); break;
                    case 9: reference = vertexNumber(edges.alongZ, x + 1, y); break;
                    case 10: reference = vertexNumber(edges.alongZ, x + 1, y - 1); break;
                    case 11: reference = vertexNumber(edges.alongZ, x, y - 1); break;
                    }
                    references[count++] = reference;
                }
                const qsizetype size = slab.triangles.size();
                slab.triangles.resize(size + count);
                std::copy(references, references + count, slab.triangles.data() + size);
            }
        }
    }
    slab.triangles.squeeze();
}
