/**
 * @file
 * Source: Marching Cubes
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include <cstdio>

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QTextStream>

#include "surfacing/marchingcubes.h"
#include "app/workprogress.h"
#include "project/compressedslice.h"
#include "project/project.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "surfacing/marchingcubestables.h"
#include "surfacing/slicesurfacer.h"
#include "project/spv.h"
#include "project/svobject.h"
#include "ui_mainwindow.h"

// ============================================================================
// Macros
// ============================================================================

/// Array-style indexing into the scalar field: translates (i,j,k) to linear offset
#define OFFSET(I, J, K, IDIM, JDIM) ((I) + ((IDIM) * (J)) + ((IDIM * JDIM) * (K)))

/// Array-style indexing into the layer edge table: translates edge, position to offset
#define EDGE_OFFSET(E, I, J, IDIM) ((E) + (12 * (I)) + ((12 * (IDIM-1)) * (J-1)))

/// Interpolation epsilon tolerance for floating-point edge calculations
#define EPSILON 0.000001

/// Sentinel value marking an edge that has not yet been computed
#define EMPTY_EDGE -1

/**
 *
 * Construct a MarchingCubes algorithm processor for the given SVObject.
 * Initializes grid dimensions from the associated SPV (SPIERS Volume) data.
 *
 * The marching cubes algorithm was first published in the 1987 SIGGRAPH proceedings
 * by Lorensen and Cline. It is an algorithm for extracting a polygonal mesh of an
 * isosurface from a three-dimensional discrete scalar field.
 *
 * @param project The project the object belongs to (its triangle counts)
 * @param object Pointer to the SVObject whose scalar field will be processed
 *
 * @see Lorensen, W. E. and Cline, H. E., "Marching Cubes: A High Resolution 3D
 *      Surface Construction Algorithm," Computer Graphics, vol. 21, no. 3,
 *      pp. 163-169, July 1987.
 * @see Lorensen, W. E., "Marching Through the Visible Man," IEEE Visualization,
 *      Proceedings of the 6th conference on Visualization '95, pp. 368-373, 1994.
 *
 **/
MarchingCubes::MarchingCubes(Project &project, WorkProgress &progress, SVObject *object) : m_project(project), m_progress(progress)
{
    this->object = object;
    iDim = object->spv->iDim;
    jDim = object->spv->jDim;
    kDim = object->spv->kDim;
    pointcount = 0;
}

/**
 *
 * Extract the complete isosurface from the associated SVObject's scalar field.
 * Automatically selects between chunked and non-chunked processing modes based on
 * the volume data format. Updates the SVObject's voxel count upon completion.
 *
 * Non-chunked mode is used when the entire volume fits in memory (fullarray present).
 * Chunked mode is used for large volumes that are stored as compressed slice data.
 *
 **/
void MarchingCubes::surfaceObject()
{
    // Check whether data is in old (full array) or new (chunked) format
    if (object->spv->fullarray)
    {
        // Non-chunked: entire volume is decompressed in memory
        surfaceNonChunked();
    }
    else if (!object->compressedslices.isEmpty())
    {
        // Chunked: volume held as compressed slices
        surfaceChunked();
    }
    else
    {
        // No voxels to surface (a presurfaced object, or an old file's volume already freed): keep the mesh there is
        return;
    }

    // Store the voxel count in the SVObject
    object->voxels = pointcount;
}

/**
 *
 * Process the entire scalar field volume in non-chunked mode when the complete
 * volume is present in memory as a single contiguous fullarray.
 *
 * This method iterates through all layers (k-slices) of the volume, processing each
 * with the marching cubes algorithm. All vertices and triangles are accumulated into
 * a single isosurface object.
 *
 * This mode provides maximum efficiency for small-to-medium volumes that fit completely
 * in available memory. Includes progress updates for UI responsiveness.
 *
 **/
void MarchingCubes::surfaceNonChunked()
{
    //Old version
    ScalarFieldLayer *layer; // scalar field data and edges
    int i, j, k, e;

    unsigned char *dataset = object->spv->fullarray;
    // sprintf(dummy, "Old non-chunking version in MC\n"); DebugPrint(dummy);
    layer = static_cast<ScalarFieldLayer *>(malloc(sizeof(ScalarFieldLayer)));
    if (layer == nullptr)
        QCoreApplication::quit();

    /* initially, botData points to the start of dataset, and */
    /* topData points to the next layer */
    layer->botData = dataset;
    layer->topData = dataset + OFFSET(0, 0, 1, iDim, jDim);

    /* allocate storage to hold the indexing tags for edges in the layer */
    layer->edges = static_cast<int *>(malloc(static_cast<unsigned long long>(iDim - 1) * static_cast<unsigned long long>(jDim - 1) * 12 * sizeof(int)));

    /* initialize the edge table to EMPTY */
    for (i = 0; i < (iDim - 1) * (jDim - 1) * 12; i++)
    {
        *(layer->edges + i) = EMPTY_EDGE;
    }

    /* allocate the storage for the Isosurface and initialize */
    Isosurface *iso = new Isosurface();
    iso->vertices.resize(0);
    iso->triangles.resize(0);
    iso->trianglearraysize = 0;
    iso->vertexarraysize = 0;
    marchNonChunked(dataset, layer, 0, 128, iso);
    /* now do the remaining layers */
    for (k = 1; k < kDim - 1; k++)
    {
        QString text;
        QTextStream s(&text);
        s << "Surfacing: slice " << k << "  - Ktr " << (m_project.triangleCounts().totalTriangles + iso->nTriangles) / 1000;
        m_progress.setStepLabel(text);
        m_progress.setStepPercent(((k + 1) * 100) / kDim);
        if (k % 10 == 0) m_progress.keepResponsive();

        /* update the layer for this iteration */
        layer->botData = layer->topData;
        /* now topData points to next layer of scalar data*/
        layer->topData = dataset + OFFSET(0, 0, k + 1, iDim, jDim);

        /* percolate the last layer's top edges to this layer's bottom edges */
        for (i = 0; i < iDim - 1; i++)
        {
            for (j = 1; j < jDim; j++)
            {
                for (e = 0; e < 4; e++)
                    *(layer->edges + EDGE_OFFSET(e, i, j, iDim)) = *(layer->edges + EDGE_OFFSET(e + 4, i, j, iDim));


                /* reinitialize all of the remaining edges */
                for (e = 4; e < 12; e++)
                {
                    *(layer->edges + EDGE_OFFSET(e, i, j, iDim)) = EMPTY_EDGE;
                }
            }
        }
        marchNonChunked(dataset, layer, k, 128, iso);
    }

    m_project.triangleCounts().totalTriangles += iso->nTriangles;

    /* clean up */
    free(layer->edges);
    free(layer);

    object->Isosurfaces.append(iso); //put the single iso in
}

/**
 *
 * Process a single layer of the volume using the non-chunked marching cubes algorithm.
 * Computes vertex and triangle data for all voxels in this layer and accumulates
 * results into the provided isosurface.
 *
 * Vertex caching is used to avoid redundant interpolation: edge vertices are cached
 * and propagated to adjacent cells within the same layer and to adjacent layers.
 *
 * @param dataset       Pointer to the complete volumetric scalar field data
 * @param layer         Pointer to the current layer's data pointers and edge cache
 * @param k             Layer index (z-coordinate) being processed
 * @param threshold     Isosurface threshold value for level-set extraction
 * @param iso           Output isosurface object to accumulate vertices and triangles
 *
 **/
void MarchingCubes::marchNonChunked(unsigned char *dataset, ScalarFieldLayer *layer, int k, float threshold, Isosurface *iso)
{

    Isosurface *layerIso; // portion of Isosurface in layer
    unsigned char cell[8]; // grid values at 8 cell vertices
    int cellVerts[12]; // verts at the 12 edges in a cell
    int i;
    int j;
    int ii;
    int jj;
    int e;
    unsigned char cellIndex; // index for edgeTable lookup

    /* initialize the cellVerts table */
    for (i = 0; i < 12; i++)
    {
        cellVerts[i] = EMPTY_EDGE;
    }

    /* allocate and initialize storage for this layer's portion of Isosurface */
    layerIso = new Isosurface;

    /// Pre-allocate based on layer dimensions to reduce reallocation steps during processing.
    /// A surface covering ~10% of cells is a practical initial estimate; floor at 1000.
    {
        int estimatedCells = qMax(1000, (iDim - 1) * (jDim - 1) / 10);
        layerIso->trianglearraysize = estimatedCells * 2;
        layerIso->vertexarraysize   = estimatedCells * 3;
        layerIso->triangles.resize(layerIso->trianglearraysize * 3);
        layerIso->vertices.resize(layerIso->vertexarraysize * 3);
    }

    //Counting
    for (i = 0; i < iDim; i++)
        for (j = 0; j < jDim; j++)
            if (*(layer->botData +   j   * iDim +   i)) pointcount++;

    /* for each cell in the grid... */
    for (i = 0; i < iDim - 1; i++)
    {
        for (j = 1; j < jDim; j++)
        {

            /* do the marching cubes thing */
            /* fill the cell */
            cell[0] = *(layer->botData +   j   * iDim +   i);
            cell[1] = *(layer->botData +   j   * iDim + i + 1);
            cell[2] = *(layer->botData + (j - 1) * iDim + i + 1);
            cell[3] = *(layer->botData + (j - 1) * iDim +   i);
            cell[4] = *(layer->topData +   j   * iDim +   i);
            cell[5] = *(layer->topData +   j   * iDim + i + 1);
            cell[6] = *(layer->topData + (j - 1) * iDim + i + 1);
            cell[7] = *(layer->topData + (j - 1) * iDim +   i);

            /* compute the index for the edge intersections */
            cellIndex = 0;
            if (cell[0] < threshold) cellIndex |=   1;
            if (cell[1] < threshold) cellIndex |=   2;
            if (cell[2] < threshold) cellIndex |=   4;
            if (cell[3] < threshold) cellIndex |=   8;
            if (cell[4] < threshold) cellIndex |=  16;
            if (cell[5] < threshold) cellIndex |=  32;
            if (cell[6] < threshold) cellIndex |=  64;
            if (cell[7] < threshold) cellIndex |= 128;

            /* get the coordinates for the vertices, compute the triangulation */
            for (int edgeIdx = 0; edgeIdx < 12; edgeIdx++)
            {
                if (MARCHING_CUBES_EDGES[cellIndex] & (1 << edgeIdx))
                {
                    int *edgeSlot = layer->edges + EDGE_OFFSET(edgeIdx, i, j, iDim);
                    if (*edgeSlot == EMPTY_EDGE)
                    {
                        cellVerts[edgeIdx] = iso->nVertices +
                                             makeVertex(edgeIdx, i, j, k, threshold, dataset, layerIso);
                    }
                    else
                    {
                        cellVerts[edgeIdx] = *edgeSlot;
                    }
                }
            }

            /* put the cellVerts tags into this cell's layer->edges table */
            for (e = 0; e < 12; e++)
            {
                if (cellVerts[e] != EMPTY_EDGE)
                {
                    *(layer->edges + EDGE_OFFSET(e, i, j, iDim)) = cellVerts[e];
                }
            }

            /* now propagate the vertex/normal tags to the adjacent cells to */
            /* the right and behind in this layer. */
            if (i < iDim - 2)   /* we should propagate to the right */
            {
                *(layer->edges + EDGE_OFFSET( 3, i + 1, j, iDim)) = cellVerts[1];
                *(layer->edges + EDGE_OFFSET( 7, i + 1, j, iDim)) = cellVerts[5];
                *(layer->edges + EDGE_OFFSET( 8, i + 1, j, iDim)) = cellVerts[9];
                *(layer->edges + EDGE_OFFSET(11, i + 1, j, iDim)) = cellVerts[10];
            }
            if (j < jDim - 1)   /* we should propagate to the rear */
            {
                *(layer->edges + EDGE_OFFSET( 2, i, j + 1, iDim)) = cellVerts[0];
                *(layer->edges + EDGE_OFFSET( 6, i, j + 1, iDim)) = cellVerts[4];
                *(layer->edges + EDGE_OFFSET(11, i, j + 1, iDim)) = cellVerts[8];
                *(layer->edges + EDGE_OFFSET(10, i, j + 1, iDim)) = cellVerts[9];
            }

            /* compute the triangulation */
            ii = 0;
            while (MARCHING_CUBES_TRIANGLES[cellIndex][ii] != -1)
            {
                for (jj = 0; jj < 3; jj++)
                {
                    layerIso->triangles[jj + layerIso->nTriangles * 3] = cellVerts[MARCHING_CUBES_TRIANGLES[cellIndex][ii++]];
                }

                if (++(layerIso->nTriangles) >= layerIso->trianglearraysize)
                {
                    layerIso->trianglearraysize += 1000;
                    layerIso->triangles.resize(layerIso->trianglearraysize * 3);
                }
            }

        }
    }

    /* now that we have the new verts, normals and triangles */
    /* calculated, we need to add them to the master lists   */


    /* if new verts, expand the storage for the master lists */
    if (layerIso->nVertices > 0)
    {
        iso->triangles.append(layerIso->triangles.constData(), layerIso->nTriangles * 3);
        iso->vertices.append(layerIso->vertices.constData(), layerIso->nVertices * 3);
        iso->nTriangles += layerIso->nTriangles;
        iso->nVertices += layerIso->nVertices;
    }

    delete layerIso;
}

/**
 *
 * Create a vertex on a cube edge where the scalar field crosses the isosurface threshold.
 * Uses linear interpolation between the edge's two endpoint values to determine the
 * exact position of the isosurface crossing.
 *
 * The vertex coordinates are stored at twice the grid resolution (2x scaling) to preserve
 * precision when working with integer coordinates. Results are accumulated in the provided
 * isosurface's vertex array with automatic allocation growth.
 *
 * @param whichEdge     Index of the cube edge (0-11) where vertex lies
 * @param i             Grid position X coordinate
 * @param j             Grid position Y coordinate
 * @param k             Grid position Z coordinate
 * @param threshold     Isosurface threshold value for level-set computation
 * @param dataset       Pointer to complete volumetric scalar field
 * @param layerIso      Output isosurface to accumulate this vertex
 * @return Index of the newly created vertex in the isosurface vertex array
 *
 **/
int MarchingCubes::makeVertex(int whichEdge, int i, int j, int k, float threshold, unsigned char *dataset, Isosurface *layerIso)
{

    int from[3]; // first grid vertex
    int to[3]; // second grid vertex
    float v[3]; // the interpolated vertex
    float d; // relative distance along edge for interpolation
    int ii;

    switch (whichEdge)
    {
    case 0:
        from[0] =  i;
        from[1] =  j;
        from[2] =  k;
        to[0] = i + 1;
        to[1] =  j;
        to[2] =  k;
        break;
    case 1:
        from[0] = i + 1;
        from[1] =  j;
        from[2] =  k;
        to[0] = i + 1;
        to[1] = j - 1;
        to[2] =  k;
        break;
    case 2:
        from[0] = i + 1;
        from[1] = j - 1;
        from[2] =  k;
        to[0] =  i;
        to[1] = j - 1;
        to[2] =  k;
        break;
    case 3:
        from[0] =  i;
        from[1] = j - 1;
        from[2] =  k;
        to[0] =  i;
        to[1] =  j;
        to[2] =  k;
        break;
    case 4:
        from[0] =  i;
        from[1] =  j;
        from[2] = k + 1;
        to[0] = i + 1;
        to[1] =  j;
        to[2] = k + 1;
        break;
    case 5:
        from[0] = i + 1;
        from[1] =  j;
        from[2] = k + 1;
        to[0] = i + 1;
        to[1] = j - 1;
        to[2] = k + 1;
        break;
    case 6:
        from[0] = i + 1;
        from[1] = j - 1;
        from[2] = k + 1;
        to[0] =  i;
        to[1] = j - 1;
        to[2] = k + 1;
        break;
    case 7:
        from[0] =  i;
        from[1] = j - 1;
        from[2] = k + 1;
        to[0] =  i;
        to[1] =  j;
        to[2] = k + 1;
        break;
    case 8:
        from[0] =  i;
        from[1] =  j;
        from[2] =  k;
        to[0] =  i;
        to[1] =  j;
        to[2] = k + 1;
        break;
    case 9:
        from[0] = i + 1;
        from[1] =  j;
        from[2] =  k;
        to[0] = i + 1;
        to[1] =  j;
        to[2] = k + 1;
        break;
    case 10:
        from[0] = i + 1;
        from[1] = j - 1;
        from[2] =  k;
        to[0] = i + 1;
        to[1] = j - 1;
        to[2] = k + 1;
        break;
    case 11:
        from[0] =  i;
        from[1] = j - 1;
        from[2] =  k;
        to[0] =  i;
        to[1] = j - 1;
        to[2] = k + 1;
        break;
    default:
        fprintf(stderr, "MarchingCubes: makeVertex: bad edge index\n");
        QCoreApplication::exit();
    }

    /* determine the relative distance along edge from->to */
    /* that the Isosurface vertex lies */
    d = ( *(dataset + OFFSET(from[0], from[1], from[2], iDim, jDim)) - threshold) /
        ( *(dataset + OFFSET(from[0], from[1], from[2], iDim, jDim)) -
          * (dataset + OFFSET(to[0], to[1], to[2], iDim, jDim)) );
    if (d < static_cast<float>(EPSILON))
    {
        d = 0.0;
    }
    else if (d > static_cast<float>((1 - EPSILON)))
    {
        d = 1.0;
    }

    v[0] = static_cast<int>(2 * (from[0] + d * (to[0] - from[0])));
    v[1] = static_cast<int>(2 * (from[1] + d * (to[1] - from[1])));
    v[2] = static_cast<int>(2 * (from[2] + d * (to[2] - from[2])));

    /* insert the vertex into the Isosurface structure */
    /* compute the tag for this vertex, and return the tag        */

    for (ii = 0; ii < 3; ii++)
    {
        layerIso->vertices[ii + layerIso->nVertices * 3] = static_cast<int>(v[ii]);
    }
    if (++(layerIso->nVertices) >= layerIso->vertexarraysize)
    {
        layerIso->vertexarraysize += 500;
        layerIso->vertices.resize(layerIso->vertexarraysize * 3);
    }
    return layerIso->nVertices - 1;
}

/**
 *
 * Process a volume held as compressed slices, on several threads. The surface goes into the object's
 * surface slabs (see SliceSurfacer), ready for SVObject::MakePolyData().
 *
 **/
void MarchingCubes::surfaceChunked()
{
    SliceSurfacer surfacer(iDim, jDim, kDim);

    const qint64 trianglesBefore = m_project.triangleCounts().totalTriangles;
    auto showProgress = [this, trianglesBefore](int slicesDone, qint64 triangles)
    {
        m_progress.setStepLabel(QString("Surfacing: slice %1  - Ktr %2").arg(slicesDone).arg((trianglesBefore + triangles) / 1000));
        m_progress.setStepPercent(static_cast<int>((static_cast<qint64>(slicesDone) * 100) / kDim));
        m_progress.keepResponsive();
    };

    surfacer.surface(object->sliceLoader(), showProgress);

    m_project.triangleCounts().totalTriangles += surfacer.triangleCount();
    pointcount = surfacer.voxelCount();
    object->surfaceSlabs = surfacer.takeSlabs();
}
