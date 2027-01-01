/**
 * @file
 * Header: Independent acceptance tests for incremental slice surfaces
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

#include "project/meshdata.h"
#include "surfacing/slicesurfacer.h"
#include "surfacing/surfacepatches.h"

#include <QByteArray>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QTest>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace {

using Volume = QVector<QByteArray>;

/**
 *
 * Keep these small tests cheap on machines with very large pools, and restore the caller's setting even on a failed assertion.
 *
 **/
class PoolLimit
{
public:
    explicit PoolLimit(int count) : m_previous(QThreadPool::globalInstance()->maxThreadCount())
    {
        QThreadPool::globalInstance()->setMaxThreadCount(count);
    }

    ~PoolLimit()
    {
        QThreadPool::globalInstance()->waitForDone();
        QThreadPool::globalInstance()->setMaxThreadCount(m_previous);
    }

private:
    int m_previous;
};

template<typename Value>
bool sameBytes(const QVector<Value> &left, const QVector<Value> &right)
{
    return left.size() == right.size()
           && (left.isEmpty() || std::memcmp(left.constData(), right.constData(), size_t(left.size()) * sizeof(Value)) == 0);
}

bool sameSlab(const SurfaceSlab &left, const SurfaceSlab &right)
{
    return left.vertices == right.vertices && left.triangles == right.triangles
           && left.inPlaneVertexCount == right.inPlaneVertexCount && left.voxelCount == right.voxelCount;
}

bool sameSlabs(const QVector<SurfaceSlab> &left, const QVector<SurfaceSlab> &right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (qsizetype i = 0; i < left.size(); ++i)
    {
        if (!sameSlab(left[i], right[i]))
        {
            return false;
        }
    }
    return true;
}

bool samePatch(const SurfacePatch &left, const SurfacePatch &right)
{
    return sameBytes(left.vertices, right.vertices) && sameBytes(left.indices, right.indices)
           && std::memcmp(left.lowest, right.lowest, sizeof(left.lowest)) == 0
           && std::memcmp(left.highest, right.highest, sizeof(left.highest)) == 0;
}

bool sameGroups(const QVector<SlabGroup> &left, const QVector<SlabGroup> &right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (qsizetype i = 0; i < left.size(); ++i)
    {
        if (left[i].firstSlab != right[i].firstSlab || left[i].endSlab != right[i].endSlab || left[i].patches.size() != right[i].patches.size())
        {
            return false;
        }
        for (qsizetype j = 0; j < left[i].patches.size(); ++j)
        {
            if (!samePatch(left[i].patches[j], right[i].patches[j]))
            {
                return false;
            }
        }
    }
    return true;
}

SliceSurfacer::SliceLoader loader(const Volume &volume)
{
    return [&volume](int slice, unsigned char *pixels)
    {
        std::memcpy(pixels, volume[slice].constData(), size_t(volume[slice].size()));
        return true;
    };
}

QVector<SurfaceSlab> fresh(const Volume &volume, int width, int height, qint64 *voxels = nullptr)
{
    SliceSurfacer surfacer(width, height, int(volume.size()));
    surfacer.surface(loader(volume));
    if (voxels)
    {
        *voxels = surfacer.voxelCount();
    }
    return surfacer.takeSlabs();
}

/**
 *
 * Uneven slice spacing, mirrored x, skew, and irrational scale; pure and safe on worker threads.
 *
 **/
void placeVertices(const int *input, int count, float *output)
{
    const double scale = std::sqrt(2.0);
    for (int i = 0; i < count; ++i)
    {
        const double slice = input[3 * i + 2] * 0.5;
        const double lower = std::floor(slice);
        const auto spacing = [](double number) { return number * number * 0.17 + number * 0.83; };
        const double stretched = spacing(lower) + (slice - lower) * (spacing(lower + 1.0) - spacing(lower));
        output[3 * i] = float((-input[3 * i] * 0.5 + stretched * 0.23) * scale);
        output[3 * i + 1] = float((input[3 * i + 1] * 0.5 - stretched * 0.31) / scale);
        output[3 * i + 2] = float(stretched * scale);
    }
}

/**
 *
 * Deliberately simple reference: lay out all owned vertices, append the next slab's in-plane vertices, then translate references.
 *
 **/
MeshData referenceJoin(const QVector<SurfaceSlab> &slabs, qsizetype first, qsizetype end)
{
    MeshData mesh;
    QVector<int> offsets(slabs.size() + 1, 0);
    for (qsizetype i = first; i < end; ++i)
    {
        offsets[i] = int(mesh.vertices.size() / 3);
        QVector<float> placed(slabs[i].vertices.size());
        placeVertices(slabs[i].vertices.constData(), slabs[i].vertexCount(), placed.data());
        mesh.vertices += placed;
    }
    offsets[end] = int(mesh.vertices.size() / 3);
    if (end < slabs.size())
    {
        QVector<float> placed(3 * slabs[end].inPlaneVertexCount);
        placeVertices(slabs[end].vertices.constData(), slabs[end].inPlaneVertexCount, placed.data());
        mesh.vertices += placed;
    }
    for (qsizetype i = first; i < end; ++i)
    {
        for (int reference : slabs[i].triangles)
        {
            mesh.triangles.append(reference >= 0 ? offsets[i] + reference : offsets[i + 1] + ~reference);
        }
    }
    return mesh;
}

QVector<qsizetype> referenceTriangleStarts(const QVector<SurfaceSlab> &slabs, qsizetype first, qsizetype end)
{
    QVector<qsizetype> starts{0};
    for (qsizetype i = first; i < end; ++i)
    {
        starts.append(starts.last() + slabs[i].triangleCount());
    }
    return starts;
}

QVector<qsizetype> referenceGroupStarts(const QVector<SurfaceSlab> &slabs, qsizetype first, qsizetype end, qsizetype limit)
{
    QVector<qsizetype> starts{first};
    qsizetype position = first;
    while (position < end)
    {
        qsizetype triangles = slabs[position++].triangleCount();
        if (triangles <= limit)
        {
            while (position < end && triangles + slabs[position].triangleCount() <= limit)
            {
                triangles += slabs[position++].triangleCount();
            }
        }
        starts.append(position);
    }
    return starts;
}

QVector<qsizetype> referenceRemakes(const QVector<qsizetype> &starts, const QVector<int> &rebuilt)
{
    QVector<qsizetype> result;
    for (qsizetype group = 0; group + 1 < starts.size(); ++group)
    {
        for (int slab : rebuilt)
        {
            if (qsizetype(slab) + 1 >= starts[group] && qsizetype(slab) - 1 < starts[group + 1])
            {
                result.append(group);
                break;
            }
        }
    }
    return result;
}

QVector<int> referenceRebuilt(int slices, const QVector<int> &changed)
{
    QVector<int> result;
    for (int slab = 0; slab < slices; ++slab)
    {
        for (int slice : changed)
        {
            if (slice >= 0 && slice < slices && (slab == slice || slab == slice - 1))
            {
                result.append(slab);
                break;
            }
        }
    }
    return result;
}

QVector<qsizetype> boundaries(const QVector<SlabGroup> &groups)
{
    QVector<qsizetype> starts{0};
    for (const SlabGroup &group : groups)
    {
        starts.append(group.endSlab);
    }
    return starts;
}

/**
 *
 * The pattern cycle guarantees every edit shape; the seed varies locations, radii and byte values within it.
 *
 **/
QVector<int> edit(Volume &volume, int width, int height, int step, QRandomGenerator &random)
{
    enum class Operation { Paint, Erase, Clear, Fill, Noise, Unchanged };
    const Operation operation = static_cast<Operation>(step % 6);
    const int slices = int(volume.size());
    QVector<int> changed;
    switch ((step / 6) % 7)
    {
    case 0:
        changed = {int(random.bounded(quint32(slices)))};
        break;
    case 1:
        changed = {slices - 1, 0};
        break;
    case 2:
        changed = {slices - 2, 1, slices / 2};
        break;
    case 3:
        changed = {3, 2, 1};
        break;
    case 4:
        for (int i = slices - 1; i >= 0; --i)
        {
            changed.append(i);
        }
        break;
    case 5:
        changed = {slices / 2, -1, slices / 2, slices + 4, 0, slices / 2};
        break;
    case 6:
        changed = {-100, slices, slices + 1};
        break;
    }
    for (int slice : changed)
    {
        if (slice < 0 || slice >= slices)
        {
            continue;
        }
        QByteArray &pixels = volume[slice];
        if (operation == Operation::Clear || operation == Operation::Fill)
        {
            pixels.fill(operation == Operation::Clear ? char(0) : char(255));
        }
        else if (operation == Operation::Noise)
        {
            for (char &pixel : pixels)
            {
                pixel = random.bounded(3u) == 0 ? char(0) : char(1 + random.bounded(255u));
            }
        }
        else if (operation != Operation::Unchanged)
        {
            const int centreX = int(random.bounded(quint32(width)));
            const int centreY = int(random.bounded(quint32(height)));
            const int radius = 1 + int(random.bounded(4u));
            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                {
                    if ((x - centreX) * (x - centreX) + (y - centreY) * (y - centreY) <= radius * radius)
                    {
                        pixels[y * width + x] = operation == Operation::Paint ? char(127) : char(0);
                    }
                }
            }
        }
    }
    return changed;
}

}

class SliceUpdatesTest : public QObject
{
    Q_OBJECT

private slots:
    void updateChains_data();
    void updateChains();
    void wrongSlabCount();
    void referenceHelpers();
    void viewer_data();
    void viewer();
    void stream();
    void concurrentRemakes();

private:
    void checkViewer(const QVector<SurfaceSlab> &slabs, const QVector<SlabGroup> &groups, qsizetype limit);
    void replaceGroups(const QVector<SurfaceSlab> &slabs, QVector<SlabGroup> &groups, const QVector<int> &rebuilt, qsizetype limit);
};

void SliceUpdatesTest::updateChains_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("initial");
    for (int width : {2, 3, 63, 64, 65, 128, 130})
    {
        for (int initial = 0; initial < 3; ++initial)
        {
            QTest::newRow(qPrintable(QStringLiteral("width%1-start%2").arg(width).arg(initial))) << width << initial;
        }
    }
}

void SliceUpdatesTest::updateChains()
{
    QFETCH(int, width);
    QFETCH(int, initial);
    const PoolLimit pool(4);
    const int height = 4;
    const int slices = 7;
    QRandomGenerator random(0x51ab1234u + quint32(width * 3 + initial));
    Volume volume(slices, QByteArray(width * height, initial == 1 ? char(255) : char(0)));
    if (initial == 2)
    {
        for (QByteArray &pixels : volume)
        {
            for (char &pixel : pixels)
            {
                pixel = random.bounded(2u) ? char(255) : char(0);
            }
        }
    }
    QVector<QVector<SurfaceSlab>> versions;
    for (int batch : {1, 2, 0})
    {
        SliceSurfacer surfacer(width, height, slices);
        if (batch)
        {
            surfacer.setSlicesPerBatch(batch);
        }
        surfacer.surface(loader(volume));
        versions.append(surfacer.takeSlabs());
    }
    for (int step = 0; step < 84; ++step)
    {
        const QVector<int> changed = edit(volume, width, height, step, random);
        const QVector<int> expectedRebuilt = referenceRebuilt(slices, changed);
        qint64 expectedVoxels = 0;
        const QVector<SurfaceSlab> expected = fresh(volume, width, height, &expectedVoxels);
        for (int version = 0; version < 3; ++version)
        {
            SliceSurfacer surfacer(width, height, slices);
            if (version < 2)
            {
                surfacer.setSlicesPerBatch(version + 1);
            }
            QVector<SurfaceSlab> &slabs = versions[version];
            slabs.detach();
            QVector<const int *> vertexPointers;
            QVector<const int *> trianglePointers;
            for (SurfaceSlab &slab : slabs)
            {
                slab.vertices.detach();
                slab.triangles.detach();
                vertexPointers.append(slab.vertices.constData());
                trianglePointers.append(slab.triangles.constData());
            }
            QMutex mutex;
            QVector<int> calls(slices, 0);
            bool invalidLoad = false;
            const auto countedLoader = [&](int slice, unsigned char *pixels)
            {
                {
                    QMutexLocker<QMutex> lock(&mutex);
                    if (slice < 0 || slice >= slices)
                    {
                        invalidLoad = true;
                        return false;
                    }
                    ++calls[slice];
                }
                std::memcpy(pixels, volume[slice].constData(), size_t(width * height));
                return true;
            };
            QCOMPARE(surfacer.updateSlabs(slabs, changed, countedLoader), expectedRebuilt);
            QVERIFY(!invalidLoad);
            QVERIFY2(sameSlabs(slabs, expected), qPrintable(QStringLiteral("step %1, batch variant %2").arg(step).arg(version)));
            qint64 totalVoxels = 0;
            for (int slice = 0; slice < slices; ++slice)
            {
                bool allowed = false;
                for (int changedSlice : changed)
                {
                    allowed |= changedSlice >= 0 && changedSlice < slices && std::abs(slice - changedSlice) <= 1;
                }
                QVERIFY(calls[slice] <= 1);
                QVERIFY(allowed || calls[slice] == 0);
                totalVoxels += slabs[slice].voxelCount;
                if (!expectedRebuilt.contains(slice))
                {
                    QCOMPARE(slabs[slice].vertices.constData(), vertexPointers[slice]);
                    QCOMPARE(slabs[slice].triangles.constData(), trianglePointers[slice]);
                }
            }
            QCOMPARE(totalVoxels, expectedVoxels);
        }
    }
}

void SliceUpdatesTest::wrongSlabCount()
{
    const PoolLimit pool(2);
    SliceSurfacer surfacer(4, 3, 5);
    for (int count : {0, 1, 4, 6})
    {
        QVector<SurfaceSlab> slabs(count);
        for (SurfaceSlab &slab : slabs)
        {
            slab.vertices = {7, 8, 9};
            slab.triangles = {0, 0, 0};
            slab.inPlaneVertexCount = 1;
            slab.voxelCount = 37;
        }
        const QVector<SurfaceSlab> before = slabs;
        std::atomic<int> calls{0};
        QVERIFY(surfacer.updateSlabs(slabs, {4, 0, 2}, [&](int, unsigned char *) { ++calls; return false; }).isEmpty());
        QVERIFY(sameSlabs(slabs, before));
        QCOMPARE(calls.load(), 0);
    }
    const Volume volume(5, QByteArray(12, char(0)));
    QVector<SurfaceSlab> slabs = fresh(volume, 4, 3);
    const QVector<SurfaceSlab> before = slabs;
    std::atomic<int> calls{0};
    QVERIFY(surfacer.updateSlabs(slabs, {}, [&](int, unsigned char *) { ++calls; return false; }).isEmpty());
    QCOMPARE(calls.load(), 0);
    QVERIFY(sameSlabs(slabs, before));
}

void SliceUpdatesTest::referenceHelpers()
{
    const PoolLimit pool(2);
    QRandomGenerator random(0x77992u);
    Volume volume(7, QByteArray(5 * 4, char(0)));
    for (int step = 0; step < 30; ++step)
    {
        edit(volume, 5, 4, step, random);
        const QVector<SurfaceSlab> slabs = fresh(volume, 5, 4);
        for (qsizetype first = 0; first <= slabs.size(); ++first)
        {
            for (qsizetype end = first; end <= slabs.size(); ++end)
            {
                const MeshData actual = SurfacePatches::joinSlabs(slabs, first, end, placeVertices);
                // For an empty range inside the volume the treatment of the next slab's vertices is not explicit.
                if (first != end || end == slabs.size())
                {
                    const MeshData expected = referenceJoin(slabs, first, end);
                    QVERIFY(sameBytes(actual.vertices, expected.vertices));
                    QCOMPARE(actual.triangles, expected.triangles);
                }
                else
                {
                    QVERIFY(actual.triangles.isEmpty());
                }
                QCOMPARE(SurfacePatches::slabTriangleStarts(slabs, first, end), referenceTriangleStarts(slabs, first, end));
            }
        }
    }
    // Count-only slabs isolate grouping from marching cubes and include empty runs, oversized slabs and middle ranges.
    QVector<SurfaceSlab> counts(9);
    const QVector<int> triangleCounts{0, 2, 0, 3, 0, 17, 0, 1, 0};
    for (qsizetype i = 0; i < counts.size(); ++i)
    {
        counts[i].triangles.resize(3 * triangleCounts[i]);
    }
    for (qsizetype limit : {qsizetype(1), qsizetype(7), qsizetype(50), qsizetype(500)})
    {
        for (qsizetype first = 0; first <= counts.size(); ++first)
        {
            for (qsizetype end = first; end <= counts.size(); ++end)
            {
                QCOMPARE(SurfacePatches::groupStarts(counts, first, end, limit), referenceGroupStarts(counts, first, end, limit));
                const auto groups = referenceGroupStarts(counts, first, end, limit);
                const auto triangles = referenceTriangleStarts(counts, first, end);
                QVector<qsizetype> groupCuts{0};
                for (qsizetype group = 0; group + 1 < groups.size(); ++group)
                {
                    const qsizetype offset = triangles[groups[group] - first];
                    const qsizetype count = triangles[groups[group + 1] - first] - offset;
                    const auto cuts = SurfacePatches::patchStarts(count, {}, limit);
                    for (qsizetype cut = 1; cut < cuts.size(); ++cut)
                    {
                        groupCuts.append(offset + cuts[cut]);
                    }
                }
                QCOMPARE(groupCuts, SurfacePatches::patchStarts(triangles.last(), triangles, limit));
            }
        }
        const QVector<qsizetype> starts = referenceGroupStarts(counts, 0, counts.size(), limit);
        for (const QVector<int> &rebuilt : QVector<QVector<int>>{{}, {0}, {8}, {4}, {7, 1, 7, 4}, {0, 1, 2, 3, 4, 5, 6, 7, 8}})
        {
            QCOMPARE(SurfacePatches::groupsToRemake(starts, rebuilt), referenceRemakes(starts, rebuilt));
        }
    }
    QCOMPARE(SurfacePatches::groupsToRemake({0}, {}), QVector<qsizetype>{});
    const SurfacePatch empty = SurfacePatches::makePatch({}, {}, {}, 0, 0);
    QVERIFY(empty.vertices.isEmpty());
    QVERIFY(empty.indices.isEmpty());
    for (int axis = 0; axis < 3; ++axis)
    {
        QCOMPARE(empty.lowest[axis], 0.0f);
        QCOMPARE(empty.highest[axis], 0.0f);
    }
}

void SliceUpdatesTest::replaceGroups(const QVector<SurfaceSlab> &slabs, QVector<SlabGroup> &groups, const QVector<int> &rebuilt, qsizetype limit)
{
    const QVector<qsizetype> starts = boundaries(groups);
    const QVector<qsizetype> remakes = SurfacePatches::groupsToRemake(starts, rebuilt);
    QCOMPARE(remakes, referenceRemakes(starts, rebuilt));
    for (qsizetype i = remakes.size(); i > 0; --i)
    {
        const qsizetype group = remakes[i - 1];
        const qsizetype first = groups[group].firstSlab;
        const qsizetype end = groups[group].endSlab;
        const auto replacement = SurfacePatches::remakeGroup(slabs, first, end, placeVertices, limit);
        qsizetype triangleCount = 0;
        for (qsizetype slab = first; slab < end; ++slab)
        {
            triangleCount += slabs[slab].triangleCount();
        }
        const QVector<qsizetype> expected = end - first > 1 && triangleCount > limit
                                              ? referenceGroupStarts(slabs, first, end, std::max(qsizetype(1), limit / 2))
                                              : QVector<qsizetype>{first, end};
        QCOMPARE(replacement.size(), expected.size() - 1);
        for (qsizetype j = 0; j < replacement.size(); ++j)
        {
            QCOMPARE(replacement[j].firstSlab, expected[j]);
            QCOMPARE(replacement[j].endSlab, expected[j + 1]);
        }
        groups.removeAt(group);
        for (qsizetype j = replacement.size(); j > 0; --j)
        {
            groups.insert(group, replacement[j - 1]);
        }
    }
}

void SliceUpdatesTest::checkViewer(const QVector<SurfaceSlab> &slabs, const QVector<SlabGroup> &groups, qsizetype limit)
{
    // Independent whole-surface oracle: never use remakeGroup to decide the expected drawing.
    const MeshData mesh = referenceJoin(slabs, 0, slabs.size());
    const QVector<float> normals = SurfacePatches::vertexNormals(mesh.vertices, mesh.triangles);
    const QVector<qsizetype> triangleStarts = referenceTriangleStarts(slabs, 0, slabs.size());
    qsizetype next = 0;
    for (const SlabGroup &group : groups)
    {
        QCOMPARE(group.firstSlab, next);
        QVERIFY(group.endSlab > group.firstSlab);
        QVERIFY(group.endSlab <= slabs.size());
        next = group.endSlab;
        const qsizetype first = triangleStarts[group.firstSlab];
        const qsizetype count = triangleStarts[group.endSlab] - first;
        QVERIFY(group.endSlab - group.firstSlab == 1 || count <= limit);
        const QVector<qsizetype> cuts = SurfacePatches::patchStarts(count, {}, limit);
        QCOMPARE(group.patches.size(), cuts.size() - 1);
        for (qsizetype i = 0; i < group.patches.size(); ++i)
        {
            const SurfacePatch expected = SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, first + cuts[i], first + cuts[i + 1]);
            const SurfacePatch &patch = group.patches[i];
            QVERIFY(samePatch(patch, expected));
            QVERIFY(patch.indices.size() / 3 <= limit);
            // Bounds have a separate oracle, including the defined zero bounds for an empty patch.
            for (int axis = 0; axis < 3; ++axis)
            {
                float lowest = patch.vertices.isEmpty() ? 0.0f : patch.vertices[axis];
                float highest = lowest;
                for (qsizetype vertex = 0; vertex < patch.vertices.size(); vertex += 6)
                {
                    lowest = std::min(lowest, patch.vertices[vertex + axis]);
                    highest = std::max(highest, patch.vertices[vertex + axis]);
                }
                QCOMPARE(patch.lowest[axis], lowest);
                QCOMPARE(patch.highest[axis], highest);
            }
        }
    }
    QCOMPARE(next, slabs.size());
}

void SliceUpdatesTest::viewer_data()
{
    QTest::addColumn<int>("limit");
    QTest::addColumn<bool>("growth");
    for (int limit : {1, 7, 50, 500})
    {
        QTest::newRow(qPrintable(QStringLiteral("edits-limit%1").arg(limit))) << limit << false;
        QTest::newRow(qPrintable(QStringLiteral("growth-limit%1").arg(limit))) << limit << true;
    }
}

void SliceUpdatesTest::viewer()
{
    QFETCH(int, limit);
    QFETCH(bool, growth);
    const PoolLimit pool(4);
    const int width = 12;
    const int height = 5;
    const int slices = 13;
    QRandomGenerator random(0x88122u);
    Volume volume(slices, QByteArray(width * height, char(0)));
    QVector<SurfaceSlab> slabs = fresh(volume, width, height);
    QVector<SlabGroup> groups;
    const auto starts = SurfacePatches::groupStarts(slabs, 0, slabs.size(), limit);
    for (qsizetype i = 0; i + 1 < starts.size(); ++i)
    {
        groups += SurfacePatches::remakeGroup(slabs, starts[i], starts[i + 1], placeVertices, limit);
    }
    checkViewer(slabs, groups, limit);
    QVERIFY(!QTest::currentTestFailed());
    for (int step = 0; step < 84; ++step)
    {
        QVector<int> changed;
        if (growth)
        {
            // Isolated dots spread across slices: monotonic growth, repeatedly crossing grouping thresholds.
            const int slice = (step % (slices - 2)) + 1;
            const int column = 1 + 2 * ((step / (slices - 2)) % 5);
            const int row = 1 + 2 * ((step / (5 * (slices - 2))) % 2);
            volume[slice][row * width + column] = char(255);
            changed = {slice};
        }
        else
        {
            changed = edit(volume, width, height, step, random);
        }
        SliceSurfacer surfacer(width, height, slices);
        const QVector<int> rebuilt = surfacer.updateSlabs(slabs, changed, loader(volume));
        QVERIFY(sameSlabs(slabs, fresh(volume, width, height)));
        replaceGroups(slabs, groups, rebuilt, limit);
        QVERIFY(!QTest::currentTestFailed());
        checkViewer(slabs, groups, limit);
        QVERIFY2(!QTest::currentTestFailed(), qPrintable(QStringLiteral("viewer step %1").arg(step)));
        if (growth)
        {
            qsizetype triangles = 0;
            for (const SurfaceSlab &slab : slabs)
            {
                triangles += slab.triangleCount();
            }
            // Splitting at half the limit allows slack, but not fragmentation proportional to the edit count.
            QVERIFY(groups.size() <= 2 * ((triangles + std::max(1, limit / 2) - 1) / std::max(1, limit / 2)) + 1);
            const auto before = boundaries(groups);
            replaceGroups(slabs, groups, rebuilt, limit);
            QVERIFY(!QTest::currentTestFailed());
            QCOMPARE(boundaries(groups), before);
            checkViewer(slabs, groups, limit);
            QVERIFY(!QTest::currentTestFailed());
        }
    }
}

void SliceUpdatesTest::stream()
{
    const PoolLimit pool(4);
    const int width = 65;
    const int height = 3;
    Volume volume(7, QByteArray(width * height, char(0)));
    QRandomGenerator random(0x123772u);
    for (int round = 0; round < 12; ++round)
    {
        const Volume initial = volume;
        QVector<SurfaceSlab> sequential = fresh(initial, width, height);
        QVector<int> allChanges;
        QVector<int> latestChanges;
        for (int step = 0; step < 18; ++step)
        {
            const int slice = (step % 3 == 0) ? 0 : ((step % 3 == 1) ? 3 : 6);
            volume[slice].fill(char(0));
            for (int pixel = 0; pixel < width * height; ++pixel)
            {
                volume[slice][pixel] = random.bounded(4u) ? char(0) : char(255);
            }
            allChanges.append(slice);
            if (!latestChanges.contains(slice))
            {
                latestChanges.append(slice);
            }
            SliceSurfacer surfacer(width, height, int(volume.size()));
            surfacer.updateSlabs(sequential, {slice}, loader(volume));
        }
        QVector<SurfaceSlab> batched = fresh(initial, width, height);
        QVector<SurfaceSlab> latest = fresh(initial, width, height);
        SliceSurfacer surfacer(width, height, int(volume.size()));
        QCOMPARE(surfacer.updateSlabs(batched, allChanges, loader(volume)), surfacer.updateSlabs(latest, latestChanges, loader(volume)));
        QVERIFY(sameSlabs(batched, latest));
        QVERIFY(sameSlabs(batched, sequential));
        QVERIFY(sameSlabs(batched, fresh(volume, width, height)));
    }
}

void SliceUpdatesTest::concurrentRemakes()
{
    const PoolLimit initialPool(4);
    QRandomGenerator random(0x66227u);
    Volume volume(9, QByteArray(9 * 5, char(0)));
    for (int step = 0; step < 12; ++step)
    {
        edit(volume, 9, 5, step + 24, random);
    }
    const QVector<SurfaceSlab> slabs = fresh(volume, 9, 5);
    for (int limit : {1, 7, 50, 500})
    {
        const auto starts = referenceGroupStarts(slabs, 0, slabs.size(), limit);
        QVector<QVector<SlabGroup>> serial;
        for (qsizetype i = 0; i + 1 < starts.size(); ++i)
        {
            serial.append(SurfacePatches::remakeGroup(slabs, starts[i], starts[i + 1], placeVertices, limit));
        }
        for (int threads : {1, 2, 8})
        {
            const PoolLimit pool(threads);
            struct Job
            {
                qsizetype number;
                QVector<SlabGroup> result;
            };
            QVector<Job> jobs;
            for (qsizetype i = 0; i + 1 < starts.size(); ++i)
            {
                jobs.append(Job{i, {}});
            }
            QtConcurrent::blockingMap(jobs, [&](Job &job)
            {
                job.result = SurfacePatches::remakeGroup(slabs, starts[job.number], starts[job.number + 1], placeVertices, limit);
            });
            QVector<SlabGroup> allGroups;
            for (const Job &job : jobs)
            {
                QVERIFY(sameGroups(job.result, serial[job.number]));
                allGroups += job.result;
            }
            checkViewer(slabs, allGroups, limit);
            QVERIFY(!QTest::currentTestFailed());
        }
    }
}

QTEST_GUILESS_MAIN(SliceUpdatesTest)
#include "tst_sliceupdates.moc"
