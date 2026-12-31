/**
 * @file
 * Source: Reading and writing a whole working slice, and the slice cache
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

#include "app/appsettings.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/slicefileshared.h"
#include "io/slices/sourceimagefiles.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicecache.h"

#include <QMutexLocker>

void forgetCachedSegmentImages(Project &project) //use after deleting a segment!
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    project.sliceCache().invalidateGreyData();
}

void clearSliceCache(Project &project) //use after deleting a segment and similar circs
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    project.sliceCache().clear();
}

int sliceCacheIndex(Project &project, int fnum)
{
    return project.sliceCache().indexOf(fnum);
}

int obtainSliceCacheIndex(Project &project, int fnum)
{
    return project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit());
}

void loadSliceData(Project &project, int fnum)
//Load all info for currentfile into arrays
{
    const int segmentCount = project.segmentCount();
    int n;
    if (fnum < 0)
    {
        fnum += 10000;
        loadSourceImage(project, fnum);

        for (n = 0; n < segmentCount; n++)
            loadSegmentImage(project, fnum, n);

        loadMasks(project, fnum);

        loadLocks(project, fnum);
        return;
    }

    loadSourceImage(project, fnum);

    for (n = 0; n < segmentCount; n++) loadSegmentImage(project, fnum, n);

    loadMasks(project, fnum);

    loadLocks(project, fnum);

    return;
}

void saveChangedSliceData(Project &project, int fnum)
{
    const QList<Segment *> segments = project.segments();
    const int segmentCount = project.segmentCount();
    //save all data for this slice
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->dirty) saveSegmentImage(project, fnum, i);
        segments[i]->dirty = false;
    }
    const bool masksWereDirty = project.masksDirty();
    if (masksWereDirty) saveMasks(project, fnum);
    if (project.locksDirty()) saveLocks(project, fnum);
    project.setMasksDirty(false);
    project.setLocksDirty(false);
}
