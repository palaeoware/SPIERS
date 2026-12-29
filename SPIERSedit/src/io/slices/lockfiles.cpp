/**
 * @file
 * Source: Reading and writing the locks of a slice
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

#include "io/slices/lockfiles.h"
#include "io/slices/workingbytefiles.h"
#include "io/slices/workingfilepaths.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"

#include <QMutexLocker>

static const WorkingByteFile LOCKS_FILE = {QStringLiteral("locks"), 2, &locksFilePath, &Cache::Locks, false, false}; /// See WorkingByteFile

void writeLocksFileDirect(int fnum, QByteArray array)
{
    writeWorkingByteFileDirect(*requireProject(), LOCKS_FILE, requireProject()->slices().fullFiles.at(fnum), array);
}

WorkingFileRead readLocksFileDirect(int fnum, int expectedsize, QByteArray *array)
{
    return readWorkingByteFileDirect(*requireProject(), LOCKS_FILE, requireProject()->slices().fullFiles.at(fnum), expectedsize, array);
}

void loadLocks(int fnum)
//Load the locks as a byte array
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    Project &project = *requireProject();
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    loadWorkingByteFile(project, LOCKS_FILE, project.settingsFileName(), true, fnum, project.locks());
}

void saveLocks(int fnum)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    saveWorkingByteFile(*requireProject(), LOCKS_FILE, fnum, requireProject()->locks());
}
