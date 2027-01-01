/**
 * @file
 * Header: Independent acceptance tests for the specified SurfacePatches interface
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

#include "surfacing/surfacelayout.h"
#include "surfacing/surfacepatches.h"

#include <QFuture>
#include <QRandomGenerator>
#include <QString>
#include <QTest>
#include <QThreadPool>
#include <QVector>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace {

/**
 *
 * Restore the global pool even when a Qt Test assertion returns early.
 *
 **/
class PoolRestore
{
public:
    PoolRestore() : m_original(QThreadPool::globalInstance()->maxThreadCount())
    {
    }
    ~PoolRestore()
    {
        QThreadPool::globalInstance()->setMaxThreadCount(m_original);
    }
    int original() const
    {
        return m_original;
    }

private:
    int m_original;
};

struct Mesh
{
    QVector<float> vertices;
    QVector<int> triangles;
};

bool sameBits(const QVector<float> &first, const QVector<float> &second)
{
    return first.size() == second.size()
           && (first.isEmpty() || std::memcmp(first.constData(), second.constData(), size_t(first.size()) * sizeof(float)) == 0);
}

/**
 *
 * Plain sequential transcription of the Interface arithmetic, with no production helpers.
 * Each transformed mesh gets its own reference: floating addition is order dependent.
 *
 **/
QVector<float> sequentialNormals(const Mesh &mesh)
{
    QVector<float> result(mesh.vertices.size(), 0.0f);
    for (qsizetype triangle = 0; triangle < mesh.triangles.size(); triangle += 3)
    {
        const qsizetype first = 3 * qsizetype(mesh.triangles[triangle]);
        const qsizetype second = 3 * qsizetype(mesh.triangles[triangle + 1]);
        const qsizetype third = 3 * qsizetype(mesh.triangles[triangle + 2]);
        const double ax = double(mesh.vertices[second]) - double(mesh.vertices[first]);
        const double ay = double(mesh.vertices[second + 1]) - double(mesh.vertices[first + 1]);
        const double az = double(mesh.vertices[second + 2]) - double(mesh.vertices[first + 2]);
        const double bx = double(mesh.vertices[third]) - double(mesh.vertices[first]);
        const double by = double(mesh.vertices[third + 1]) - double(mesh.vertices[first + 1]);
        const double bz = double(mesh.vertices[third + 2]) - double(mesh.vertices[first + 2]);
        const float nx = float(ay * bz - az * by);
        const float ny = float(az * bx - ax * bz);
        const float nz = float(ax * by - ay * bx);
        for (qsizetype corner : {first, second, third})
        {
            result[corner] += nx;
            result[corner + 1] += ny;
            result[corner + 2] += nz;
        }
    }
    for (qsizetype vertex = 0; vertex < result.size(); vertex += 3)
    {
        const float nx = result[vertex];
        const float ny = result[vertex + 1];
        const float nz = result[vertex + 2];
        const float length = ::sqrtf(nx * nx + ny * ny + nz * nz);
        if (length > 1e-6f)
        {
            result[vertex] /= length;
            result[vertex + 1] /= length;
            result[vertex + 2] /= length;
        }
    }
    return result;
}

QString checkNormals(const Mesh &mesh)
{
    const QVector<float> expected = sequentialNormals(mesh);
    PoolRestore restore;
    for (int threads : {1, 2, restore.original()})
    {
        QThreadPool::globalInstance()->setMaxThreadCount(threads);
        const QVector<float> actual = SurfacePatches::vertexNormals(mesh.vertices, mesh.triangles);
        if (!sameBits(actual, expected))
        {
            return QStringLiteral("normal bytes differ with pool count %1").arg(threads);
        }
    }
    return QString();
}

/**
 *
 * 300,000 triangles in local blocks, with nonplanar, mixed-scale coordinates.
 * The hub in each block accumulates many contributions with differing magnitudes.
 *
 **/
Mesh localMesh()
{
    Mesh mesh;
    QRandomGenerator random(0x45d291U);
    for (int block = 0; block < 600; ++block)
    {
        for (int vertex = 0; vertex < 48; ++vertex)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                mesh.vertices.append(float(int(random.bounded(20001U)) - 10000) / float(1U << random.bounded(12U)));
            }
        }
        for (int triangle = 0; triangle < 500; ++triangle)
        {
            mesh.triangles << block * 48 << block * 48 + int(random.bounded(48U)) << block * 48 + int(random.bounded(48U));
        }
    }
    return mesh;
}

/**
 *
 * Check public partition properties rather than prescribing oversized-slab split sizes.
 * Empty slabs are legal repeated input boundaries; output boundaries are strictly rising.
 *
 **/
QString checkStarts(qsizetype count, const QVector<qsizetype> &slabs, qsizetype maximum, const QVector<qsizetype> &starts)
{
    if (starts.isEmpty() || starts.first() != 0 || starts.last() != count || (count == 0 && starts.size() != 1))
    {
        return QStringLiteral("missing endpoints or noncanonical empty result");
    }
    for (qsizetype patch = 0; patch + 1 < starts.size(); ++patch)
    {
        const qsizetype begin = starts[patch];
        const qsizetype end = starts[patch + 1];
        if (begin < 0 || end > count || end <= begin || end - begin > maximum)
        {
            return QStringLiteral("patch size/order/range violated");
        }
        if (slabs.isEmpty())
        {
            if (end < count && end - begin != maximum)
            {
                return QStringLiteral("short nonfinal patch without slabs");
            }
            continue;
        }
        qsizetype lastSlab = -1;
        qsizetype overlaps = 0;
        bool oversized = false;
        for (qsizetype slab = 0; slab + 1 < slabs.size(); ++slab)
        {
            const qsizetype slabBegin = slabs[slab];
            const qsizetype slabEnd = slabs[slab + 1];
            if (slabBegin == slabEnd || slabBegin >= end || slabEnd <= begin)
            {
                continue;
            }
            ++overlaps;
            lastSlab = slab;
            if (slabEnd - slabBegin > maximum)
            {
                oversized = true;
                if (begin < slabBegin || end > slabEnd)
                {
                    return QStringLiteral("oversized slab shares a patch");
                }
            }
            else if (begin > slabBegin || end < slabEnd)
            {
                return QStringLiteral("ordinary slab split");
            }
        }
        if (overlaps == 0 || (oversized && overlaps != 1))
        {
            return QStringLiteral("invalid slab ownership");
        }
        if (!oversized)
        {
            qsizetype next = lastSlab + 1;
            while (next + 1 < slabs.size() && slabs[next] == slabs[next + 1])
            {
                ++next;
            }
            if (next + 1 < slabs.size() && slabs[next + 1] - begin <= maximum)
            {
                return QStringLiteral("whole slabs not greedily packed");
            }
        }
    }
    return QString();
}

/**
 *
 * Verify sorted unique source ownership and decode every corner, comparing bytes.
 * The expected source list depends only on the requested input triangles.
 *
 **/
QString checkPatch(const Mesh &mesh, const QVector<float> &normals, qsizetype first, qsizetype end, const SurfacePatch &patch)
{
    QVector<int> used;
    for (qsizetype corner = 3 * first; corner < 3 * end; ++corner)
    {
        used.append(mesh.triangles[corner]);
    }
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    if (patch.vertices.size() != used.size() * 6 || patch.indices.size() != (end - first) * 3)
    {
        return QStringLiteral("wrong unique vertex or corner count");
    }
    for (qsizetype vertex = 0; vertex < used.size(); ++vertex)
    {
        const qsizetype source = qsizetype(used[vertex]) * 3;
        if (std::memcmp(patch.vertices.constData() + vertex * 6, mesh.vertices.constData() + source, 3 * sizeof(float)) != 0
            || std::memcmp(patch.vertices.constData() + vertex * 6 + 3, normals.constData() + source, 3 * sizeof(float)) != 0)
        {
            return QStringLiteral("vertex/normal bytes or rising source order differ");
        }
    }
    QVector<bool> referenced(used.size(), false);
    for (qsizetype corner = 0; corner < patch.indices.size(); ++corner)
    {
        const quint32 index = patch.indices[corner];
        if (qsizetype(index) >= used.size())
        {
            return QStringLiteral("index out of range");
        }
        referenced[index] = true;
        if (used[index] != mesh.triangles[first * 3 + corner])
        {
            return QStringLiteral("decoded corner differs");
        }
    }
    if (std::find(referenced.cbegin(), referenced.cend(), false) != referenced.cend())
    {
        return QStringLiteral("unused patch vertex");
    }
    return QString();
}

/**
 *
 * Distinct bit patterns make accidental equality of different source vertices unlikely.
 * Include negative zero and quiet NaNs with different signs and payloads in both arrays.
 *
 **/
void payloadMesh(Mesh &mesh, QVector<float> &normals, int vertexCount)
{
    mesh.vertices.resize(qsizetype(vertexCount) * 3);
    normals.resize(mesh.vertices.size());
    for (qsizetype value = 0; value < mesh.vertices.size(); ++value)
    {
        quint32 positionBits = 0x3e800000U + quint32(value);
        quint32 normalBits = 0xbe800000U + quint32(value);
        if (value % 11 == 0)
        {
            positionBits = 0x80000000U;
            normalBits = 0x7fc12345U;
        }
        else if (value % 13 == 0)
        {
            positionBits = 0xffc54321U;
            normalBits = 0x80000000U;
        }
        std::memcpy(mesh.vertices.data() + value, &positionBits, sizeof(float));
        std::memcpy(normals.data() + value, &normalBits, sizeof(float));
    }
}

}

class SurfacePatchesTest : public QObject
{
    Q_OBJECT

private slots:
    void normalsEmptyTriangleAndUnusedVertices();
    void normalsRepeatedCornersZeroAreaAndThreshold();
    void normalsLargeLocalShuffledRenumberedAndDistantSharing();
    void patchStartsHandWorked();
    void patchStartsRandomProperties();
    void makePatchPreservesBitsAndCornerOrder();
    void makePatchEmptyRanges();
    void makePatchPartitionsCoverWholeMesh();
    void makePatchWidelySpreadVerticesAndConcurrentCalls();
    void layoutFollowsGroupsAndBounds();
    void layoutReplacesAGroupWithSeveral();
};

void SurfacePatchesTest::normalsEmptyTriangleAndUnusedVertices()
{
    const QVector<Mesh> meshes =
    {
        {},
        {{1, 2, 3, 4, 5, 6}, {}},
        {{0, 0, 0, 1, 0, 0, 0, 1, 0}, {0, 1, 2}},
        {{17, 18, 19, 0, 0, 0, 1, 0, 0, 9, 8, 7, 0, 1, 0, -1, -2, -3}, {1, 2, 4}}
    };
    for (const Mesh &mesh : meshes)
    {
        const QString error = checkNormals(mesh);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }
}

void SurfacePatchesTest::normalsRepeatedCornersZeroAreaAndThreshold()
{
    const Mesh mesh =
    {
        {0, 0, 0, 1, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.0000005f, 0, 0, 0.000001f, 0, 0, 0.000002f, 0},
        {0, 0, 0, 0, 1, 1, 2, 0, 2, 0, 1, 2, 0, 1, 3, 0, 4, 1, 0, 3, 1, 1, 0, 3}
    };
    const QString error = checkNormals(mesh);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    // Separate triangles leave sums below, exactly at, and above the normalisation threshold.
    for (float height : {0.0000005f, 0.000001f, 0.000002f})
    {
        const Mesh tiny = {{0, 0, 0, 1, 0, 0, 0, height, 0}, {0, 1, 2}};
        const QString tinyError = checkNormals(tiny);
        QVERIFY2(tinyError.isEmpty(), qPrintable(tinyError));
    }
}

void SurfacePatchesTest::normalsLargeLocalShuffledRenumberedAndDistantSharing()
{
    const Mesh original = localMesh();
    QString error = checkNormals(original);
    QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("local: ") + error));
    Mesh distant = original;
    for (qsizetype triangle = 0; triangle < 300000; ++triangle)
    {
        const qsizetype source = (triangle % 600) * 500 + triangle / 600;
        for (int corner = 0; corner < 3; ++corner)
        {
            distant.triangles[triangle * 3 + corner] = original.triangles[source * 3 + corner];
        }
    }
    error = checkNormals(distant);
    QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("distant shared vertices: ") + error));
    Mesh shuffled = original;
    QRandomGenerator random(0x917abeU);
    for (qsizetype triangle = shuffled.triangles.size() / 3 - 1; triangle > 0; --triangle)
    {
        const qsizetype other = random.bounded(quint32(triangle + 1));
        for (int corner = 0; corner < 3; ++corner)
        {
            std::swap(shuffled.triangles[3 * triangle + corner], shuffled.triangles[3 * other + corner]);
        }
    }
    error = checkNormals(shuffled);
    QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("shuffled triangles: ") + error));
    QVector<int> permutation(original.vertices.size() / 3);
    std::iota(permutation.begin(), permutation.end(), 0);
    for (qsizetype vertex = permutation.size() - 1; vertex > 0; --vertex)
    {
        std::swap(permutation[vertex], permutation[random.bounded(quint32(vertex + 1))]);
    }
    Mesh renumbered = original;
    for (qsizetype vertex = 0; vertex < permutation.size(); ++vertex)
    {
        std::memcpy(renumbered.vertices.data() + 3 * permutation[vertex], original.vertices.constData() + 3 * vertex, 3 * sizeof(float));
    }
    for (int &vertex : renumbered.triangles)
    {
        vertex = permutation[vertex];
    }
    error = checkNormals(renumbered);
    QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("random vertex renumbering: ") + error));
}

void SurfacePatchesTest::patchStartsHandWorked()
{
    struct Case
    {
        qsizetype count;
        QVector<qsizetype> slabs;
        qsizetype maximum;
        QVector<qsizetype> expected;
    };
    const QVector<Case> cases =
    {
        {0, {}, 10, {0}},
        {0, {0, 0, 0, 0}, 1, {0}},
        {23, {}, 10, {0, 10, 20, 23}},
        {3, {}, 1, {0, 1, 2, 3}},
        {10, {0, 0, 3, 3, 7, 10, 10}, 7, {0, 7, 10}},
        {12, {0, 2, 12}, 10, {0, 2, 12}},
        {12, {0, 10, 12}, 10, {0, 10, 12}},
        {19, {0, 3, 7, 9, 14, 19}, 10, {0, 9, 19}},
        {16, {0, 6, 12, 16}, 10, {0, 6, 16}},
        {7, {0, 0, 2, 2, 7, 7}, 20, {0, 7}}
    };
    for (const Case &test : cases)
    {
        const auto actual = SurfacePatches::patchStarts(test.count, test.slabs, test.maximum);
        QCOMPARE(actual, test.expected);
        const QString error = checkStarts(test.count, test.slabs, test.maximum, actual);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }
    // Oversized split sizes are unspecified; only their isolation and coverage are prescribed.
    for (qsizetype size : {qsizetype(11), qsizetype(30), qsizetype(37)})
    {
        const QVector<qsizetype> slabs = {0, 0, 2, 2, 2 + size, 2 + size, 5 + size, 5 + size};
        const auto actual = SurfacePatches::patchStarts(5 + size, slabs, 10);
        const QString error = checkStarts(5 + size, slabs, 10, actual);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(actual.contains(2));
        QVERIFY(actual.contains(2 + size));
    }
}

void SurfacePatchesTest::patchStartsRandomProperties()
{
    QRandomGenerator random(0x5ab1a7U);
    for (int trial = 0; trial < 2000; ++trial)
    {
        const qsizetype maximum = 1 + random.bounded(80U);
        QVector<qsizetype> slabs = {0};
        const int slabCount = int(random.bounded(60U));
        for (int slab = 0; slab < slabCount; ++slab)
        {
            const qsizetype size = random.bounded(4U) == 0 ? 0 : random.bounded(quint32(maximum * 4 + 1));
            slabs.append(slabs.last() + size);
        }
        const qsizetype count = slabs.last();
        for (bool useSlabs : {false, true})
        {
            const QVector<qsizetype> input = useSlabs ? slabs : QVector<qsizetype>();
            const auto starts = SurfacePatches::patchStarts(count, input, maximum);
            const QString error = checkStarts(count, input, maximum, starts);
            QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("seed=0x5ab1a7 trial=%1 slabs=%2: ").arg(trial).arg(useSlabs) + error));
        }
    }
}

void SurfacePatchesTest::makePatchPreservesBitsAndCornerOrder()
{
    Mesh mesh;
    QVector<float> normals;
    payloadMesh(mesh, normals, 101);
    mesh.triangles = {99, 0, 50, 50, 99, 50, 1, 100, 3, 50, 3, 0, 100, 100, 100};
    for (qsizetype first = 0; first <= 5; ++first)
    {
        for (qsizetype end = first; end <= 5; ++end)
        {
            const SurfacePatch patch = SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, first, end);
            const QString error = checkPatch(mesh, normals, first, end, patch);
            QVERIFY2(error.isEmpty(), qPrintable(error));
        }
    }
}

void SurfacePatchesTest::makePatchEmptyRanges()
{
    const SurfacePatch empty = SurfacePatches::makePatch({}, {}, {}, 0, 0);
    QVERIFY(empty.vertices.isEmpty());
    QVERIFY(empty.indices.isEmpty());
    const Mesh mesh = {{1, 2, 3}, {0, 0, 0, 0, 0, 0}};
    const QVector<float> normals = {0, 0, 1};
    for (qsizetype boundary : {qsizetype(0), qsizetype(1), qsizetype(2)})
    {
        const auto patch = SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, boundary, boundary);
        QVERIFY(patch.vertices.isEmpty());
        QVERIFY(patch.indices.isEmpty());
    }
}

void SurfacePatchesTest::makePatchPartitionsCoverWholeMesh()
{
    Mesh mesh;
    QVector<float> normals;
    payloadMesh(mesh, normals, 701);
    QRandomGenerator random(0xc017e2U);
    for (int corner = 0; corner < 3600; ++corner)
    {
        mesh.triangles.append(int(random.bounded(701U)));
    }
    const QVector<qsizetype> slabs = {0, 0, 13, 109, 109, 415, 420, 1200, 1200};
    for (qsizetype maximum : {qsizetype(1), qsizetype(97), qsizetype(500), qsizetype(2000)})
    {
        const auto starts = SurfacePatches::patchStarts(1200, slabs, maximum);
        const QString partitionError = checkStarts(1200, slabs, maximum, starts);
        QVERIFY2(partitionError.isEmpty(), qPrintable(partitionError));
        qsizetype decodedCorners = 0;
        for (qsizetype patchIndex = 0; patchIndex + 1 < starts.size(); ++patchIndex)
        {
            const auto patch = SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, starts[patchIndex], starts[patchIndex + 1]);
            const QString error = checkPatch(mesh, normals, starts[patchIndex], starts[patchIndex + 1], patch);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            decodedCorners += patch.indices.size();
        }
        QCOMPARE(decodedCorners, mesh.triangles.size());
    }
}

void SurfacePatchesTest::makePatchWidelySpreadVerticesAndConcurrentCalls()
{
    Mesh mesh;
    QVector<float> normals;
    payloadMesh(mesh, normals, 1000003);
    mesh.triangles = {1000002, 0, 500001, 17, 999983, 0, 500001, 17, 17, 1, 1000002, 999983};
    const QVector<float> originalVertices = mesh.vertices;
    const QVector<float> originalNormals = normals;
    const QVector<int> originalTriangles = mesh.triangles;
    QThreadPool pool;
    pool.setMaxThreadCount(4);
    QVector<QFuture<SurfacePatch>> futures;
    for (int job = 0; job < 64; ++job)
    {
        futures.append(QtConcurrent::run(&pool, [&, job]()
        {
            return SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, job % 4, 4);
        }));
    }
    // Finish every worker before assertions can return and invalidate captures.
    pool.waitForDone();
    for (int job = 0; job < futures.size(); ++job)
    {
        const auto patch = futures[job].result();
        const QString error = checkPatch(mesh, normals, job % 4, 4, patch);
        QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("concurrent job %1: ").arg(job) + error));
    }
    QVERIFY(sameBits(mesh.vertices, originalVertices));
    QVERIFY(sameBits(normals, originalNormals));
    QCOMPARE(mesh.triangles, originalTriangles);
}

namespace {

/// A patch whose vertices lie between low and high on every axis
SurfacePatch boxPatch(float low, float high)
{
    SurfacePatch patch;
    for (int axis = 0; axis < 3; axis++)
    {
        patch.lowest[axis] = low;
        patch.highest[axis] = high;
    }
    return patch;
}

}

void SurfacePatchesTest::layoutFollowsGroupsAndBounds()
{
    SurfaceLayout layout;
    double limits[6] = {};
    QCOMPARE(layout.slabCount(), qsizetype(0));
    QVERIFY(layout.groupStarts().isEmpty());
    QVERIFY(!layout.bounds(limits));

    layout.setGroups({0, 3, 7});
    QCOMPARE(layout.groupStarts(), QVector<qsizetype>({0, 3, 7}));
    QCOMPARE(layout.slabCount(), qsizetype(7));
    QVERIFY(!layout.bounds(limits)); // groups with no patches have no bounds

    layout.add(0, boxPatch(-1.0f, 2.0f));
    layout.add(1, boxPatch(0.5f, 4.0f));
    QVERIFY(layout.bounds(limits));
    for (int axis = 0; axis < 3; axis++)
    {
        QCOMPARE(limits[axis * 2], -1.0);
        QCOMPARE(limits[axis * 2 + 1], 4.0);
    }

    layout.setGroups({0, 0}); // a surface that does not follow the slabs
    QCOMPARE(layout.slabCount(), qsizetype(0));
    QCOMPARE(layout.groupStarts(), QVector<qsizetype>({0, 0}));
    layout.clear();
    QVERIFY(layout.groupStarts().isEmpty());
}

void SurfacePatchesTest::layoutReplacesAGroupWithSeveral()
{
    SurfaceLayout layout;
    layout.setGroups({0, 4, 9});
    layout.add(0, boxPatch(0.0f, 1.0f));
    layout.add(1, boxPatch(5.0f, 6.0f));

    QVector<SlabGroup> split(2);
    split[0].firstSlab = 0;
    split[0].endSlab = 2;
    split[0].patches = {boxPatch(-3.0f, 0.0f)};
    split[1].firstSlab = 2;
    split[1].endSlab = 4;
    layout.replaceGroup(0, split);
    QCOMPARE(layout.groupStarts(), QVector<qsizetype>({0, 2, 4, 9}));

    double limits[6] = {};
    QVERIFY(layout.bounds(limits));
    QCOMPARE(limits[0], -3.0); // the replaced group's patch is gone, the new one's counts
    QCOMPARE(limits[1], 6.0);
}

QTEST_GUILESS_MAIN(SurfacePatchesTest)
#include "tst_surfacepatches.moc"
