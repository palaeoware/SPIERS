/**
 * @file
 * Source: Svobject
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
#include "project/svobject.h"
#include "project/project.h"
#include "project/surfaceuploads.h"
#include "app/globals.h"
#include "project/spv.h"
#include "project/compressedslice.h"
#include "gui/mainwindow/mainwindow.h"
#include "surfacing/marchingcubes.h"

#include <QDebug>
#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QList>
#include <QVector3D>
#include <QMatrix4x4>
#include <QtConcurrent/QtConcurrent>
#include <QtOpenGL/QtOpenGL>
#include <algorithm>
#include <limits>
#include <numeric>

#include "surfacing/surfacepatches.h"
#include "ui_mainwindow.h"

namespace {

const qsizetype PATCHES_PER_BATCH = 32;       /// Patches made at a time, to limit the memory they need
const qsizetype TRIANGLES_PER_PATCH = 100000; /// Most triangles drawn with one pair of buffers

}

/**
 * @brief SVObject::SVObject
 */
SVObject::SVObject(Project &project, int index)
    : id(project.newObjectId()), m_project(project)
{
    Index = index;
    Position = index;
    InGroup = -1;
    IsGroup = false;
    Colour[0] = 0; // groups never get a colour of their own; objects are given theirs when read
    Colour[1] = 0;
    Colour[2] = 0;
    Transparency = 0;
    Visible = true;
    widgetitem = nullptr;
    Expanded = false;
    Dirty = true;
    IslandRemoval = 0;
    Smoothing = 0;
    Triangles = 0;
    ResampleType = 0;
    ResetMatrix();
    gotdefaultmatrix = false;
    polyDataCompressed = false;
    killme = false;
    AllSlicesCompressed = nullptr;
    scale = 1.0;
    Resample = 100;
    Name = "";
    buggedData = false;
    Key = QChar(0);
    object_ktr = 0;
    Shininess = 2;
    donebox = false;
    voxels = 0;
    spv = nullptr;
    isSurfacing = false;
}

/**
 * @brief SVObject::~SVObject
 */
SVObject::~SVObject()
{
    if (SurfaceUploads *uploads = m_project.surfaceUploads()) uploads->forget(id); // its own project: it is in its list
    qDeleteAll(compressedslices.begin(), compressedslices.end());
    qDeleteAll(queuedSlices);
    qDeleteAll(Isosurfaces.begin(), Isosurfaces.end());
    if (AllSlicesCompressed != nullptr)
        free(AllSlicesCompressed);
}

/**
 * @brief SVObject::Parent
 */
int SVObject::Parent()
{
    for (int i = 0; i < m_project.objects().count(); i++)
        if (m_project.objects()[i]->Index == InGroup) return i;
    return -1;
}

/**
 * @brief SVObject::ResetMatrix
 */
void SVObject::ResetMatrix()
{
    matrix[0]  = 1; matrix[1]  = 0; matrix[2]  = 0; matrix[3]  = 0;
    matrix[4]  = 0; matrix[5]  = 1; matrix[6]  = 0; matrix[7]  = 0;
    matrix[8]  = 0; matrix[9]  = 0; matrix[10] = 1; matrix[11] = 0;
    matrix[12] = 0; matrix[13] = 0; matrix[14] = 0; matrix[15] = 1;
}

/**
 * @brief SVObject::DoUpdates
 */
void SVObject::DoUpdates()
{
    if (mainWindow->ui->actionAuto_Resurface->isChecked())
        MakeDlists();
    else
        Dirty = true;
}

/**
 * @brief SVObject::ForceUpdates
 */
void SVObject::ForceUpdates(int thisobj, int totalobj)
{
    if (thisobj >= 0)
    {
        QString status = QString("Reprocessing %1 of %2").arg(thisobj + 1).arg(totalobj);
        mainWindow->ui->OutputLabelOverall->setText(status);
        if (totalobj == 0)
            mainWindow->ui->ProgBarOverall->setValue(100);
        else
            mainWindow->ui->ProgBarOverall->setValue((thisobj * 100) / totalobj);
    }
    MakeDlists();
    CompressPolyData(false);
}

/**
 * @brief SVObject::GetFinalPolyData
 * Makes finalMesh, the surface as shown, for an export. Free it afterwards.
 */
void SVObject::GetFinalPolyData()
{
    finalMesh = makeFinalMesh();
}

/**
 * @brief SVObject::unfilteredMesh
 * @return the surface before filters: the slabs joined into one mesh, or localMesh if there are none
 */
MeshData SVObject::unfilteredMesh() const
{
    if (surfaceSlabs.isEmpty()) return localMesh;
    return SurfacePatches::joinSlabs(surfaceSlabs, 0, surfaceSlabs.size(), vertexPlacer());
}

/**
 * @brief SVObject::vertexPlacer
 * @return what places the slabs' vertices in the model
 */
SurfacePatches::VertexPlacer SVObject::vertexPlacer() const
{
    return [this](const int *surfaceVertices, int count, float *meshVertices)
    {
        MakePolyVerts(surfaceVertices, count, meshVertices);
    };
}

/**
 * @brief SVObject::makeFinalMesh
 * @return the surface as shown: islands removed, smoothed and reduced as the object's settings say
 */
MeshData SVObject::makeFinalMesh()
{
    if (IsGroup) return MeshData();

    if (polyDataCompressed) UnCompressPolyData();

    MeshData mesh = unfilteredMesh();

    if (IslandRemoval != 0)
    {
        mesh = MeshFilters::removeIslands(mesh, IslandRemoval);
    }

    if (Smoothing != 0)
    {
        MeshAdjacency adj;
        adj.build(mesh);
        mainWindow->setSpecificLabel("Smoothing");
        mainWindow->setSpecificProgress(0);
        qApp->processEvents();
        mesh = MeshFilters::smooth(mesh, adj, Smoothing,
                                   [](int pass, int total) {
                                       mainWindow->setSpecificProgress((pass * 100) / total);
                                       qApp->processEvents();
                                   });
    }

    if (Resample != 100)
    {
        mainWindow->setSpecificLabel("Simplifying Object");
        mainWindow->setSpecificProgress(0);
        qApp->processEvents();
        int effectiveResampleType = mainWindow->ui->actionQuadric_Fidelity_Reduction->isChecked() ? 1 : ResampleType;
        mesh = MeshFilters::decimate(mesh, Resample, effectiveResampleType,
                                     [](int current, int total) {
                                         mainWindow->setSpecificProgress((current * 100) / total);
                                         qApp->processEvents();
                                     });
    }

    return mesh;
}

/**
 * @brief SVObject::showBounds
 * Makes the bounding box, and stretches the whole model's limits to take the surface in. The box is the one of the first
 * surface the object had, unless donebox is cleared.
 * @param limits lowest and highest x, then y, then z of the surface
 */
void SVObject::showBounds(const double *limits)
{
    if (donebox == false)
    {
        objectxmin = limits[0]; objectxmax = limits[1];
        objectymin = limits[2]; objectymax = limits[3];
        objectzmin = limits[4]; objectzmax = limits[5];
        donebox = true;
    }

    hasSurfaceLimits = limits[0] <= limits[1];
    surfaceLowest = QVector3D(static_cast<float>(limits[0]), static_cast<float>(limits[2]), static_cast<float>(limits[4]));
    surfaceHighest = QVector3D(static_cast<float>(limits[1]), static_cast<float>(limits[3]), static_cast<float>(limits[5]));

    // The bounding box, drawn as 12 lines
    QVector<QVector3D> lineVertices;
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmin));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmin));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmax))
                 << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmax))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmax))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmin));
    lineVertices << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmin));
    lineVertices << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymax), static_cast<float>(objectzmin));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmin))
                 << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmax))
                 << QVector3D(static_cast<float>(objectxmax), static_cast<float>(objectymin), static_cast<float>(objectzmax));
    lineVertices << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymin), static_cast<float>(objectzmax))
                 << QVector3D(static_cast<float>(objectxmin), static_cast<float>(objectymax), static_cast<float>(objectzmax));

    if (SurfaceUploads *uploads = m_project.surfaceUploads()) uploads->setBox(id, lineVertices);

    // Apply matrix to bounding box for global min/max
    QVector3D v1(static_cast<float>(limits[0]), static_cast<float>(limits[2]), static_cast<float>(limits[4]));
    QVector3D v2(static_cast<float>(limits[1]), static_cast<float>(limits[3]), static_cast<float>(limits[5]));
    QMatrix4x4 mat(
        static_cast<float>(matrix[0]),  static_cast<float>(matrix[1]),  static_cast<float>(matrix[2]),  static_cast<float>(matrix[3]),
        static_cast<float>(matrix[4]),  static_cast<float>(matrix[5]),  static_cast<float>(matrix[6]),  static_cast<float>(matrix[7]),
        static_cast<float>(matrix[8]),  static_cast<float>(matrix[9]),  static_cast<float>(matrix[10]), static_cast<float>(matrix[11]),
        static_cast<float>(matrix[12]), static_cast<float>(matrix[13]), static_cast<float>(matrix[14]), static_cast<float>(matrix[15])
        );
    QVector3D v1t = mat.mapVector(v1);
    QVector3D v2t = mat.mapVector(v2);

    if (v1t.x() < m_project.geometry().minX || m_project.geometry().isFirstObject) m_project.geometry().minX = v1t.x();
    if (v2t.x() > m_project.geometry().maxX || m_project.geometry().isFirstObject) m_project.geometry().maxX = v2t.x();
    if (v1t.y() < m_project.geometry().minY || m_project.geometry().isFirstObject) m_project.geometry().minY = v1t.y();
    if (v2t.y() > m_project.geometry().maxY || m_project.geometry().isFirstObject) m_project.geometry().maxY = v2t.y();
    if (v1t.z() < m_project.geometry().minZ || m_project.geometry().isFirstObject) m_project.geometry().minZ = v1t.z();
    if (v2t.z() > m_project.geometry().maxZ || m_project.geometry().isFirstObject) m_project.geometry().maxZ = v2t.z();
}

/**
 * @brief SVObject::MakeVBOs
 */
void SVObject::MakeVBOs()
{
    if (isSurfacing || IsGroup) return;
    isSurfacing = true;

    if (SurfaceUploads *uploads = m_project.surfaceUploads()) uploads->clearSurface(id);
    drawnLayout.clear();

    // Without filters the triangles are still in slab order, so the patches can follow the slabs. Settled
    // before the mesh is made: events are processed from then on, and the user may change a filter
    const bool isFiltered = IslandRemoval != 0 || Smoothing != 0 || Resample != 100;
    const bool hasGroups = !isFiltered && !surfaceSlabs.isEmpty();
    const QVector<qsizetype> slabStarts = hasGroups ? SurfacePatches::slabTriangleStarts(surfaceSlabs, 0, surfaceSlabs.size()) : QVector<qsizetype>();
    const QVector<qsizetype> groupStarts = hasGroups ? SurfacePatches::groupStarts(surfaceSlabs, 0, surfaceSlabs.size(), TRIANGLES_PER_PATCH) : QVector<qsizetype>({0, 0});

    const MeshData mesh = makeFinalMesh();

    // Compute bounding box from mesh vertices
    double d[6] = {
        std::numeric_limits<double>::max(), -std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max(), -std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max(), -std::numeric_limits<double>::max()
    };
    int pcount = mesh.vertexCount();
    for (int p = 0; p < pcount; p++)
    {
        double vx = mesh.vertices[p * 3];
        double vy = mesh.vertices[p * 3 + 1];
        double vz = mesh.vertices[p * 3 + 2];
        if (vx < d[0]) d[0] = vx;
        if (vx > d[1]) d[1] = vx;
        if (vy < d[2]) d[2] = vy;
        if (vy > d[3]) d[3] = vy;
        if (vz < d[4]) d[4] = vz;
        if (vz > d[5]) d[5] = vz;
    }

    showBounds(d);

    int tcount = mesh.triangleCount();
    Triangles = tcount;

    mainWindow->setSpecificLabel("Calculating Normals");
    qApp->processEvents();
    const QVector<float> normals = SurfacePatches::vertexNormals(mesh.vertices, mesh.triangles);

    mainWindow->setSpecificLabel("Creating VBO objects");
    qApp->processEvents();

    const QVector<qsizetype> starts = SurfacePatches::patchStarts(tcount, slabStarts, TRIANGLES_PER_PATCH);
    if (SurfaceUploads *uploads = m_project.surfaceUploads()) uploads->setGroups(id, groupStarts);
    drawnLayout.setGroups(groupStarts);
    qsizetype group = 0; // the group of the next patch

    const qsizetype patchCount = starts.size() - 1;
    for (qsizetype first = 0; first < patchCount; first += PATCHES_PER_BATCH)
    {
        QVector<qsizetype> patchNumbers(qMin(PATCHES_PER_BATCH, patchCount - first));
        std::iota(patchNumbers.begin(), patchNumbers.end(), first);
        QVector<SurfacePatch> patches(patchNumbers.size());
        SurfacePatch *batch = patches.data();
        QtConcurrent::blockingMap(patchNumbers, [&mesh, &normals, &starts, batch, first](const qsizetype &patchNumber)
        {
            batch[patchNumber - first] = SurfacePatches::makePatch(mesh.vertices, normals, mesh.triangles, starts.at(patchNumber), starts.at(patchNumber + 1));
        });

        SurfaceUploads *uploads = m_project.surfaceUploads();
        for (qsizetype i = 0; i < patches.size(); i++)
        {
            // Every patch is inside one group: go on to the group its first triangle is in
            while (hasGroups && starts.at(first + i) >= slabStarts.at(groupStarts.at(group + 1))) group++;
            if (uploads) uploads->addPatch(id, group, patches.at(i));
            drawnLayout.add(group, patches.at(i));
        }

        mainWindow->setSpecificProgress(static_cast<int>((first * 100) / patchCount));
        qApp->processEvents();
    }

    mainWindow->setSpecificLabel("Completed");
    mainWindow->setSpecificProgress(100);
    qApp->processEvents();

    Dirty = false;
    m_project.triangleCounts().modelKTr -= object_ktr;
    object_ktr = tcount;
    m_project.triangleCounts().modelKTr += tcount;
    isSurfacing = false;
}


/**
 * @brief SVObject::sliceLoader
 * @return what unpacks a slice for SliceSurfacer. Runs on several threads at once: each slice unpacks only its own data
 */
SliceSurfacer::SliceLoader SVObject::sliceLoader() const
{
    return [this](int slice, unsigned char *pixels)
    {
        if (slice >= compressedslices.count() || compressedslices.at(slice)->empty) return false;
        compressedslices.at(slice)->getFullData(pixels);
        return true;
    };
}

/**
 * @brief SVObject::queueSlice
 * Keeps an edited slice until applyQueuedSlices() puts it in the surface. Slices may come faster than that: a newer version of
 * a slice replaces the one waiting, so there is never more than one of each.
 * @param slice     its number, from 1 to kDim - 2 (the first and last slices are blank borders)
 * @param newSlice  taken over; deleted at once if the object has no such slice
 * @return false if it has no such slice: it is out of range, or the object is not held as slices (an old or imported one)
 */
bool SVObject::queueSlice(int slice, CompressedSlice *newSlice)
{
    if (slice < 1 || slice >= compressedslices.count() - 1)
    {
        delete newSlice;
        return false;
    }
    newSlice->svObject = this;
    delete queuedSlices.value(slice);
    queuedSlices.insert(slice, newSlice);
    return true;
}

/**
 * @brief SVObject::applyQueuedSlices
 * Puts every waiting slice in the object at once and brings the surface up to date: only the parts near those slices if it is
 * shown without filters, otherwise all of it (which processes events). Not to be called while the object is being surfaced,
 * filtered, saved or exported: leave the slices waiting until that is done. Called again while it is at work, it does nothing.
 */
void SVObject::applyQueuedSlices()
{
    if (isSurfacing || isApplyingSlices) return;
    isApplyingSlices = true;
    const auto finished = qScopeGuard([this] { isApplyingSlices = false; });

    QVector<int> changedSlices;
    for (auto queued = queuedSlices.cbegin(); queued != queuedSlices.cend(); ++queued)
    {
        CompressedSlice *&current = compressedslices[queued.key()];
        if (queued.value()->isSameAs(*current))
        {
            delete queued.value();
            continue;
        }
        delete current;
        current = queued.value();
        changedSlices.append(queued.key());
    }
    queuedSlices.clear();
    if (changedSlices.isEmpty()) return;

    m_project.fileState().isFileDirty = true;
    if (isDrawnFromSlabs())
    {
        updateSurface(changedSlices);
        return;
    }

    MarchingCubes surfacer(m_project, this);
    surfacer.surfaceObject();
    MakePolyData();
    donebox = false;
    ForceUpdates(-1, -1);
}

/**
 * @brief SVObject::isDrawnFromSlabs
 * @return true if what is on the graphics card is the slabs as they are now, without filters
 */
bool SVObject::isDrawnFromSlabs() const
{
    const bool isFiltered = IslandRemoval != 0 || Smoothing != 0 || Resample != 100;
    return !Dirty && !isSurfacing && !polyDataCompressed && !isFiltered && !surfaceSlabs.isEmpty() && drawnLayout.slabCount() == surfaceSlabs.size();
}

/**
 * @brief SVObject::updateSurface
 * Makes the slabs that depend on some changed slices again, and the patches drawn from them. No events are processed, so
 * nothing sees the slices, slabs and patches out of step.
 */
void SVObject::updateSurface(const QVector<int> &changedSlices)
{
    const SliceSurfacer surfacer(spv->iDim, spv->jDim, static_cast<int>(surfaceSlabs.size()));
    const QVector<int> rebuiltSlabs = surfacer.updateSlabs(surfaceSlabs, changedSlices, sliceLoader());
    compressedPolyData = QByteArray(); // the surface before: a save must not store it

    qint64 triangleCount = 0;
    voxels = 0;
    for (const SurfaceSlab &slab : std::as_const(surfaceSlabs))
    {
        triangleCount += slab.triangleCount();
        voxels += slab.voxelCount;
    }
    Triangles = static_cast<int>(triangleCount);
    m_project.triangleCounts().modelKTr += Triangles - object_ktr;
    object_ktr = Triangles;

    // Split the groups that have grown too large first, so that none is a job of unlimited size: an object that was
    // empty is one group. The new ones have no patches yet
    SurfaceUploads *uploads = m_project.surfaceUploads();
    const QVector<qsizetype> oldStarts = drawnLayout.groupStarts();
    QVector<qsizetype> groups;
    qsizetype addedGroups = 0;
    for (const qsizetype oldGroup : SurfacePatches::groupsToRemake(oldStarts, rebuiltSlabs))
    {
        const QVector<qsizetype> newStarts = SurfacePatches::splitGroup(surfaceSlabs, oldStarts.at(oldGroup), oldStarts.at(oldGroup + 1), TRIANGLES_PER_PATCH);
        QVector<SlabGroup> newGroups(newStarts.size() - 1);
        for (qsizetype i = 0; i < newGroups.size(); i++)
        {
            newGroups[i].firstSlab = newStarts.at(i);
            newGroups[i].endSlab = newStarts.at(i + 1);
            groups.append(oldGroup + addedGroups + i);
        }
        if (newGroups.size() > 1)
        {
            if (uploads) uploads->replaceGroup(id, oldGroup + addedGroups, newGroups);
            drawnLayout.replaceGroup(oldGroup + addedGroups, newGroups);
        }
        addedGroups += newGroups.size() - 1;
    }

    // Remake their patches, some at a time
    const QVector<qsizetype> groupStarts = drawnLayout.groupStarts();
    const SurfacePatches::VertexPlacer placeVertices = vertexPlacer();
    while (!groups.isEmpty())
    {
        QVector<qsizetype> batch;
        qint64 batchTriangles = 0;
        while (!groups.isEmpty() && batchTriangles < PATCHES_PER_BATCH * TRIANGLES_PER_PATCH)
        {
            const qsizetype group = groups.takeLast();
            for (qsizetype slab = groupStarts.at(group); slab < groupStarts.at(group + 1); slab++)
                batchTriangles += surfaceSlabs.at(slab).triangleCount();
            batch.append(group);
        }

        QVector<QVector<SlabGroup>> remade(batch.size());
        QVector<qsizetype> batchNumbers(batch.size());
        std::iota(batchNumbers.begin(), batchNumbers.end(), 0);
        QVector<SlabGroup> *remadeGroups = remade.data();
        QtConcurrent::blockingMap(batchNumbers, [&](const qsizetype &number)
        {
            const qsizetype group = batch.at(number);
            remadeGroups[number] = SurfacePatches::remakeGroup(surfaceSlabs, groupStarts.at(group), groupStarts.at(group + 1), placeVertices, TRIANGLES_PER_PATCH);
        });
        for (qsizetype i = 0; i < batch.size(); i++)
        {
            if (uploads) uploads->replaceGroup(id, batch.at(i), remade.at(i));
            drawnLayout.replaceGroup(batch.at(i), remade.at(i));
        }
    }

    double limits[6] = {};
    if (drawnLayout.bounds(limits))
    {
        donebox = false; // the box follows the edits
        showBounds(limits);
    }
    else if (uploads) uploads->removeBox(id); // nothing left to put a box round
}

/**
 *
 * Forgets the surface as drawn, and frees it and the bounding box on the graphics card.
 *
 **/
void SVObject::clearDrawnSurface()
{
    if (SurfaceUploads *uploads = m_project.surfaceUploads())
    {
        uploads->clearSurface(id);
        uploads->removeBox(id);
    }
    drawnLayout.clear();
}

/**
 * @brief SVObject::setMesh
 * Sets localMesh directly — used by VAXML import to inject STL/PLY geometry
 * without going through the isosurface pipeline. It replaces any surface made from slices.
 * @param mesh  The MeshData to adopt as localMesh.
 */
void SVObject::setMesh(const MeshData &mesh)
{
    localMesh = mesh;
    surfaceSlabs = QVector<SurfaceSlab>();
}

/**
 * @brief SVObject::MakeDlists
 */
void SVObject::MakeDlists()
{
    return MakeVBOs();
}

/**
 * @brief SVObject::CompressPolyData
 */
void SVObject::CompressPolyData(bool flag)
{
    if (IsGroup) return;
    if (m_project.fileState().isVaxmlMode) return;
    if (polyDataCompressed == true) return;
    if (flag == false && !(mainWindow->ui->actionSave_Memory->isChecked()))
        return;

    if (compressedPolyData.size() > 0)
    {
        if (mainWindow->ui->actionSave_Memory->isChecked()) keepOnlyCompressed();
        return;
    }

    // Take the surface before processing events: another save started meanwhile may leave it only compressed
    const MeshData mesh = unfilteredMesh();

    mainWindow->setSpecificLabel("Compressing...");
    mainWindow->setSpecificProgress(0);
    qApp->processEvents();

    QByteArray outdata;
    QDataStream out(&outdata, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    int pcount = mesh.vertexCount();
    int tcount = mesh.triangleCount();
    out << pcount << tcount;

    for (int i = 0; i < pcount; i++)
    {
        double x = static_cast<double>(mesh.vertices[i * 3]);
        double y = static_cast<double>(mesh.vertices[i * 3 + 1]);
        double z = static_cast<double>(mesh.vertices[i * 3 + 2]);
        out << x << y << z;
    }

    for (int i = 0; i < tcount; i++)
    {
        int t0 = mesh.triangles[i * 3];
        int t1 = mesh.triangles[i * 3 + 1];
        int t2 = mesh.triangles[i * 3 + 2];
        out << t0 << t1 << t2;
    }

    compressedPolyData = qCompress(outdata, 1);

    compressedPolyData.squeeze();
    if (mainWindow->ui->actionSave_Memory->isChecked()) keepOnlyCompressed();

    mainWindow->setSpecificLabel("Completed");
    mainWindow->setSpecificProgress(100);
    qApp->processEvents();
}

/**
 * @brief SVObject::keepOnlyCompressed
 * Frees the surface, which is then only held compressed
 */
void SVObject::keepOnlyCompressed()
{
    localMesh = MeshData();
    surfaceSlabs = QVector<SurfaceSlab>();
    polyDataCompressed = true;
}

/**
 * @brief SVObject::UnCompressPolyData
 */
void SVObject::UnCompressPolyData()
{
    if (polyDataCompressed == false) return;
    if (m_project.fileState().isVaxmlMode) return;

    mainWindow->setSpecificLabel("Decompressing...");
    mainWindow->setSpecificProgress(0);
    qApp->processEvents();

    localMesh.clear();
    surfaceSlabs = QVector<SurfaceSlab>();

    QByteArray data = qUncompress(compressedPolyData);
    QDataStream in(&data, QIODevice::ReadOnly);
    in.setByteOrder(QDataStream::LittleEndian);

    int pcount, tcount;
    in >> pcount >> tcount;

    localMesh.vertices.resize(pcount * 3);
    for (int i = 0; i < pcount; i++)
    {
        double x, y, z;
        in >> x >> y >> z;
        localMesh.vertices[i * 3]     = static_cast<float>(x);
        localMesh.vertices[i * 3 + 1] = static_cast<float>(y);
        localMesh.vertices[i * 3 + 2] = static_cast<float>(z);
    }

    localMesh.triangles.resize(tcount * 3);
    for (int i = 0; i < tcount; i++)
    {
        int t0, t1, t2;
        in >> t0 >> t1 >> t2;
        localMesh.triangles[i * 3]     = t0;
        localMesh.triangles[i * 3 + 1] = t1;
        localMesh.triangles[i * 3 + 2] = t2;
    }

    polyDataCompressed = false;
    compressedPolyData.squeeze();

    mainWindow->setSpecificProgress(100);
    qApp->processEvents();
}

/**
 * @brief SVObject::WritePD
 */
void SVObject::WritePD(QFile *outfile)
{
    if (polyDataCompressed == false) CompressPolyData(true);

    QDataStream out(outfile);
    out.setByteOrder(QDataStream::LittleEndian);
    out << (int)compressedPolyData.size();
    outfile->write(compressedPolyData);
}

/**
 * @brief SVObject::ReadPD
 * @return false if the stored surface is not all there
 */
bool SVObject::ReadPD(QFile *infile)
{
    QDataStream in(infile);
    in.setByteOrder(QDataStream::LittleEndian);
    if (spv->FileVersion == 6)
    {
        QMessageBox::critical(mainWindow, "Error", "Can't read V6 presurfaced files, sorry");
        QCoreApplication::quit();
    }
    else
    {
        int size = 0;
        in >> size;
        compressedPolyData = infile->read(size);
        if (size < 1 || compressedPolyData.size() != size)
        {
            compressedPolyData.clear();
            return false;
        }
        polyDataCompressed = true;
    }
    return true;
}

/**
 * @brief SVObject::DoMatrixDXFoutput
 */
QString SVObject::DoMatrixDXFoutput(int v, float x, float y, float z)
{
    float *M = matrix;
    float x1 = x * M[0] + y * M[4] + z * M[8]  + M[12];
    float y1 = x * M[1] + y * M[5] + z * M[9]  + M[13];
    float z1 = x * M[2] + y * M[6] + z * M[10] + M[14];

    QString string = QString("1%1\n%2\n2%3\n%4\n3%5\n%6\n")
                         .arg(v).arg(static_cast<double>(x1))
                         .arg(v).arg(static_cast<double>(y1))
                         .arg(v).arg(static_cast<double>(z1));

    if (v < 2) return string;

    QString string2 = QString("1%1\n%2\n2%3\n%4\n3%5\n%6\n")
                          .arg(v + 1).arg(static_cast<double>(x1))
                          .arg(v + 1).arg(static_cast<double>(y1))
                          .arg(v + 1).arg(static_cast<double>(z1));

    string.append(string2);
    return string;
}

/**
 * @brief SVObject::WriteDXFfaces
 */
int SVObject::WriteDXFfaces(QFile *outfile)
{
    QTextStream dxf(outfile);
    QString header, name;

    int ocount = 1;
    for (int i = 0; i < m_project.objects().count(); i++)
        if (!(m_project.objects()[i]->IsGroup) && i < Index) ocount++;

    QTextStream ts(&header);
    name = Name.isEmpty() ? QString("%1").arg(ocount) : Name;
    ts << "0\n3DFACE\n8\n" << name.toLatin1() << "\n62\n" << ocount << "\n";

    const MeshData mesh = makeFinalMesh();

    int tcount = mesh.triangleCount();
    Triangles = tcount;

    mainWindow->setSpecificLabel("Creating DXF object");
    qApp->processEvents();

    int count = 0;
    for (int i = 0; i < tcount; i++)
    {
        dxf << header.toLatin1();
        int tri[3] = {
            mesh.triangles[i * 3],
            mesh.triangles[i * 3 + 1],
            mesh.triangles[i * 3 + 2]
        };
        for (int j = 0; j < 3; j++)
        {
            int v = tri[j];
            dxf << DoMatrixDXFoutput(j,
                                     mesh.vertices[v * 3],
                                     mesh.vertices[v * 3 + 1],
                                     mesh.vertices[v * 3 + 2]).toLatin1();
        }
        if (++count > 1000)
        {
            mainWindow->setSpecificProgress((i * 100) / tcount);
            qApp->processEvents();
            count = 0;
        }
    }

    mainWindow->setSpecificLabel("Completed");
    mainWindow->setSpecificProgress(100);
    qApp->processEvents();
    return tcount;
}

/**
 * @brief SVObject::AppendCompressedFaces
 */
int SVObject::AppendCompressedFaces(QString mainfile, QString internalfile, QDataStream *main)
{
    Q_UNUSED(mainfile)
    Q_UNUSED(internalfile)

    QByteArray b;
    QDataStream stl(&b, QIODevice::WriteOnly);

    const MeshData mesh = makeFinalMesh();

    float *M = matrix;
    int tcount = mesh.triangleCount();
    int vcount = mesh.vertexCount();
    Triangles = tcount;

    mainWindow->setSpecificLabel("Creating object");
    qApp->processEvents();

    stl << vcount;
    for (int i = 0; i < vcount; i++)
    {
        double px = mesh.vertices[i * 3];
        double py = mesh.vertices[i * 3 + 1];
        double pz = mesh.vertices[i * 3 + 2];
        double x1 = static_cast<double>(static_cast<float>(px * M[0] + py * M[4] + pz * M[8]  + M[12]));
        double y1 = static_cast<double>(static_cast<float>(px * M[1] + py * M[5] + pz * M[9]  + M[13]));
        double z1 = static_cast<double>(static_cast<float>(px * M[2] + py * M[6] + pz * M[10] + M[14]));
        stl << x1 << y1 << z1;
    }

    stl << tcount;
    for (int i = 0; i < tcount; i++)
    {
        stl << mesh.triangles[i * 3];
        stl << mesh.triangles[i * 3 + 1];
        stl << mesh.triangles[i * 3 + 2];
    }

    QByteArray b2 = qCompress(b);
    (*main) << b2;
    return tcount;
}

/**
 * @brief SVObject::WriteSTLfaces
 */
int SVObject::WriteSTLfaces(QDir stldir, QString fname)
{
    Q_UNUSED(stldir)

    QFile stlfile(fname);
    if (!stlfile.open(QIODevice::WriteOnly)) return -1;
    QDataStream stl(&stlfile);
    stl.setByteOrder(QDataStream::LittleEndian);
    stl.setVersion(QDataStream::Qt_4_5);

    for (int i = 0; i < 80; i++) stl << static_cast<unsigned char>(0);

    const MeshData mesh = makeFinalMesh();

    QMatrix4x4 thematrix(matrix);
    float *M = thematrix.data();

    int tcount = mesh.triangleCount();
    Triangles = tcount;

    mainWindow->setSpecificLabel("Creating STL object");
    qApp->processEvents();

    stl << tcount;
    float szero = 0;
    int count = 0;

    for (int i = 0; i < tcount; i++)
    {
        stl << szero << szero << szero; // fake normal

        int tri[3] = {
            mesh.triangles[i * 3],
            mesh.triangles[i * 3 + 1],
            mesh.triangles[i * 3 + 2]
        };
        for (int j = 0; j < 3; j++)
        {
            int v = tri[j];
            double px = mesh.vertices[v * 3];
            double py = mesh.vertices[v * 3 + 1];
            double pz = mesh.vertices[v * 3 + 2];
            float x1 = static_cast<float>(px * M[0] + py * M[4] + pz * M[8]  + M[12]);
            float y1 = static_cast<float>(px * M[1] + py * M[5] + pz * M[9]  + M[13]);
            float z1 = static_cast<float>(px * M[2] + py * M[6] + pz * M[10] + M[14]);
            stl << x1 << y1 << z1;
        }
        if (++count > 1000)
        {
            mainWindow->setSpecificProgress((i * 100) / tcount);
            qApp->processEvents();
            count = 0;
        }
        stl << static_cast<unsigned char>(0) << static_cast<unsigned char>(0);
    }

    mainWindow->setSpecificLabel("Complete");
    mainWindow->setSpecificProgress(100);
    qApp->processEvents();
    return tcount;
}

/**
 * @brief SVObject::MakePolyData
 * Call after surfacing with MarchingCubes: the new surface replaces any other the object holds. It stays in
 * surfaceSlabs, or goes into localMesh if it is an old file's, made as a single piece.
 */
void SVObject::MakePolyData()
{
    if (Isosurfaces.isEmpty() && surfaceSlabs.isEmpty()) return;

    compressedPolyData = QByteArray();
    polyDataCompressed = false;
    localMesh = MeshData();
    if (Isosurfaces.isEmpty()) return;

    surfaceSlabs = QVector<SurfaceSlab>();
    const Isosurface *isosurface = Isosurfaces.constFirst();
    localMesh.vertices.resize(static_cast<qsizetype>(isosurface->nVertices) * 3);
    localMesh.triangles.resize(static_cast<qsizetype>(isosurface->nTriangles) * 3);
    MakePolyVerts(isosurface->vertices.constData(), isosurface->nVertices, localMesh.vertices.data());
    std::copy_n(isosurface->triangles.constData(), localMesh.triangles.size(), localMesh.triangles.data());
    qDeleteAll(Isosurfaces);
    Isosurfaces.clear();
}

/**
 * @brief SVObject::MakePolyVerts
 * Scales, stretches, skews and mirrors surface vertices (in half pixels and half slices) into mesh vertices.
 * Called on several threads at once.
 */
void SVObject::MakePolyVerts(const int *surfaceVertices, int count, float *meshVertices) const
{
    int z1;
    float x, y, z, scale;
    float xpos, ypos, zpos;
    float k;
    int zadd;
    int vertex;

    zadd = 1;
    if (buggedData) zadd = 0;
    scale = static_cast<float>(spv->iDim) / static_cast<float>(SCALE);
    xpos  = static_cast<float>(spv->iDim) / (static_cast<float>(2 * scale));
    ypos  = static_cast<float>(spv->jDim) / (2 * scale);
    zpos  = static_cast<float>(spv->kDim) / (2 * scale);
    k     = static_cast<float>(spv->PixPerMM) / static_cast<float>(spv->SlicePerMM);

    float SkewLeft    = static_cast<float>(spv->SkewLeft);
    float SkewDown    = static_cast<float>(spv->SkewDown);
    double *stretches = spv->stretches;
    bool MirrorFlag   = spv->MirrorFlag;

    for (vertex = 0; vertex < count; vertex++)
    {
        x  = static_cast<float>(surfaceVertices[vertex * 3])     / 2;
        y  = static_cast<float>(surfaceVertices[vertex * 3 + 1]) / 2;
        z1 = surfaceVertices[vertex * 3 + 2];

        if (z1 % 2 == 0)
            z = static_cast<float>(stretches[(z1 / 2) + zadd]);
        else
            z = (static_cast<float>(stretches[(z1 / 2) + zadd]) + static_cast<float>(stretches[(z1 / 2) + 1 + zadd])) / 2.0f;

        z *= k;
        x += (z * SkewLeft);
        x /= scale;
        x -= xpos;
        y += (z * SkewDown);
        y /= scale;
        if (buggedData)
            z -= ypos;
        else
            y -= ypos;
        z /= scale;
        z -= zpos;

        const int idx = vertex * 3;
        if (MirrorFlag)
        {
            meshVertices[idx]     = x;
            meshVertices[idx + 1] = -y;
            meshVertices[idx + 2] = z;
        }
        else
        {
            meshVertices[idx]     = x;
            meshVertices[idx + 1] = y;
            meshVertices[idx + 2] = z;
        }
    }
}
