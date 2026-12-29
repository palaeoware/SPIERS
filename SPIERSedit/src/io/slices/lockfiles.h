/**
 * @file
 * Header: Reading and writing the locks of a slice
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

#ifndef LOCKFILES_H
#define LOCKFILES_H

#include "io/slices/slicefileshared.h"

#include <QByteArray>

class Project;

/// Loads the locks of working slice @p fnum into the project's lock buffer
extern void loadLocks(Project &project, int fnum);
/// Queues the project's lock buffer for writing as working slice @p fnum's locks and caches it
extern void saveLocks(Project &project, int fnum);
/// Reads the locks file of source slice @p fnum into @p array, without the cache (expected @p expectedsize bytes uncompressed)
extern WorkingFileRead readLocksFileDirect(Project &project, int fnum, int expectedsize, QByteArray *array);
/// Writes @p array as the locks file of source slice @p fnum at once, without the cache
extern void writeLocksFileDirect(Project &project, int fnum, QByteArray array);

#endif // LOCKFILES_H
