/**
 * @file
 * Header: Reading and writing a whole working slice, and the slice cache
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

#ifndef SLICEFILES_H
#define SLICEFILES_H

class Project;

/**
 *
 * A working slice is its source image plus, at the working size, a grey image
 * a segment (greyfiles), its masks (maskfiles) and its locks (lockfiles),
 * each in a file of the working folder (workingfilepaths). The editor holds
 * the current slice's in the project's buffers; the slice cache keeps copies
 * of recently used slices; the slice writer writes files in the background.
 * "fnum" is a working slice (an index into ProjectSlices::files); the direct
 * reads and writes ("...Direct") take a source slice (into fullFiles).
 *
 **/

/// Loads every buffer of working slice @p fnum into the project's buffers
extern void loadSliceData(Project &project, int fnum);
/// Saves the buffers of working slice @p fnum that changed (segments marked Dirty, masks, locks)
extern void saveChangedSliceData(Project &project, int fnum);
/// Drops the cached segment images of every slice (after a segment is deleted)
extern void forgetCachedSegmentImages(Project &project);
/// Drops every slice cache entry
extern void clearSliceCache(Project &project);

#endif // SLICEFILES_H
