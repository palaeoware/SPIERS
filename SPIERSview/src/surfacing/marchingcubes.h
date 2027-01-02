/**
 * @file
 * Header: Marching Cubes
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

#ifndef MARCHINGCUBES_H
#define MARCHINGCUBES_H

#include <QVarLengthArray>

#include "surfacing/isosurface.h"
#include "surfacing/scalarfieldlayer.h"
#include "project/svobject.h"

class Project;
class WorkProgress;

/**
 *
 * Implements the Marching Cubes algorithm for extracting polygonal isosurfaces
 * from volumetric scalar field data. Supports both chunked (memory-limited) and
 * non-chunked (full-volume) processing modes.
 *
 **/
class MarchingCubes
{
public:
    /**
     *
     * Construct a MarchingCubes processor for the given SVObject.
     *
     * @param project The project the object belongs to (its triangle counts)
     * @param object Pointer to the SVObject whose scalar field will be processed
     *
     **/
    MarchingCubes(Project &project, WorkProgress &progress, SVObject *object);

    /**
     *
     * Extract the complete isosurface from the associated SVObject's scalar field.
     * Automatically selects chunked or non-chunked processing based on memory constraints.
     *
     **/
    void surfaceObject();

private:
    /// Grid dimension along i axis (X direction)
    int iDim;

    /// Grid dimension along j axis (Y direction)
    int jDim;

    /// Grid dimension along k axis (Z direction)
    int kDim;

    /// Total number of scalar field points
    qint64 pointcount;

    /// Pointer to the SVObject being processed
    Project &m_project;
    WorkProgress &m_progress; /// Where the surfacing shows its progress
    SVObject *object;

    // --- Private helper methods ---

    /**
     *
     * Process a single layer using the non-chunked algorithm with direct dataset access.
     * Used when the entire volume fits in memory for maximum efficiency.
     *
     * @param dataset       Pointer to the complete scalar field volume
     * @param layer         Pointer to the current scalar field layer
     * @param k             Layer index (z-coordinate)
     * @param threshold     Isosurface value threshold
     * @param iso           Pointer to output isosurface object
     *
     **/
    void marchNonChunked(
        unsigned char *dataset,
        ScalarFieldLayer *layer,
        int k,
        float threshold,
        Isosurface *iso);

    /**
     *
     * Create a vertex on a cube edge where the scalar field crosses the isosurface threshold.
     * Used in non-chunked mode where full dataset is available for interpolation.
     *
     * @param whichEdge     Index of the cube edge (0-11)
     * @param i             Grid position (x coordinate)
     * @param j             Grid position (y coordinate)
     * @param k             Grid position (z coordinate)
     * @param threshold     Isosurface value threshold
     * @param dataset       Pointer to complete scalar field data
     * @param layerIso      Pointer to output isosurface
     * @return Index of the newly created vertex in the isosurface vertex array
     *
     **/
    int makeVertex(
        int whichEdge,
        int i,
        int j,
        int k,
        float threshold,
        unsigned char *dataset,
        Isosurface *layerIso);

    /**
     *
     * Process the complete scalar field volume in non-chunked mode.
     * Iterates through all voxels and applies the marching cubes algorithm.
     *
     **/
    void surfaceNonChunked();

    /**
     *
     * Process a volume held as compressed slices, on several threads (see SliceSurfacer).
     *
     **/
    void surfaceChunked();
};

#endif // MARCHINGCUBES_H
