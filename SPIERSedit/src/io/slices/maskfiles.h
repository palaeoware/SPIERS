/**
 * @file
 * Header: Reading and writing the masks of a slice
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

#ifndef MASKFILES_H
#define MASKFILES_H

#include "io/slices/workingfileread.h"

#include <QByteArray>
#include <QString>

class Project;

/// Loads the masks of working slice @p fnum into the project's mask buffer (mask numbers the project lacks read as 0)
extern void loadMasks(Project &project, int fnum);
/// Queues the project's mask buffer for writing as working slice @p fnum's masks and caches it
extern void saveMasks(Project &project, int fnum);
/// The masks of slice @p fnum of @p project as a separate array, without touching its mask buffer (as readSegmentImage())
extern QByteArray readMasks(Project &project, const QString &workingFolder, int fnum, bool askUser = false);
/// Reads the masks file of source slice @p fnum into @p array, without the cache (expected @p expectedsize bytes uncompressed)
extern WorkingFileRead readMasksFileDirect(Project &project, int fnum, int expectedsize, QByteArray *array);
/// Writes @p array as the masks file of source slice @p fnum at once, without the cache
extern void writeMasksFileDirect(Project &project, int fnum, QByteArray array);

#endif // MASKFILES_H
