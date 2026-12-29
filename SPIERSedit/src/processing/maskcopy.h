/**
 * @file
 * Header: Copying masks between slices, and masks from curves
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

#ifndef MASKCOPY_H
#define MASKCOPY_H

#include <QList>

class Project;
class WorkProgress;

/**
 *
 * Copies the masks @p selectedMasks of slice @p fromfile into every slice in
 * @p selectedSlices (indices into the slice list) other than @p fromfile,
 * leaving pixels of locked masks alone; progress shows for more than one
 * selected slice. The current slice's masks are reloaded afterwards. With no
 * mask selected it says so and returns false (nothing changed).
 *
 **/
bool copyMasksToSlices(Project &project, WorkProgress &progress, int fromfile, const QList<int> &selectedSlices, const QList<int> &selectedMasks);

/**
 *
 * Copies the masks @p selectedMasks of slice @p fromfile into the current
 * slice, leaving pixels of locked masks alone. With no mask selected it says
 * so and returns false (nothing changed).
 *
 **/
bool copyMasksToCurrentSlice(Project &project, int fromfile, const QList<int> &selectedMasks);

/**
 *
 * Adds every pixel inside the curves @p selectedCurves to the selected mask
 * on each slice in @p selectedSlices, leaving pixels of locked masks alone,
 * once the user agrees; progress shows for more than one selected slice.
 * Returns whether it did (no curve selected: it says so).
 *
 **/
bool masksFromCurves(Project &project, WorkProgress &progress, const QList<int> &selectedSlices, const QList<int> &selectedCurves);

#endif // MASKCOPY_H
