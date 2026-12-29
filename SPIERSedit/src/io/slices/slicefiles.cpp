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

void forgetCachedSegmentImages() //use after deleting a segment!
{
    QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
    requireProject()->sliceCache().invalidateGreyData();
}

void clearSliceCache() //use after deleting a segment and similar circs
{
    QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
    requireProject()->sliceCache().clear();
}

int sliceCacheIndex(int fnum)
{
    return requireProject()->sliceCache().indexOf(fnum);
}

int obtainSliceCacheIndex(int fnum)
{
    return requireProject()->sliceCache().obtainIndex(fnum, requireProject()->segmentCount(), cacheMemoryLimit());
}

void loadSliceData(int fnum)
//Load all info for currentfile into arrays
{
    const int segmentCount = requireProject()->segmentCount();
    int n;
    if (fnum < 0)
    {
        fnum += 10000;
        loadSourceImage(fnum);

        for (n = 0; n < segmentCount; n++)
            loadSegmentImage(fnum, n);

        loadMasks(fnum);

        loadLocks(fnum);
        return;
    }

    loadSourceImage(fnum);

    for (n = 0; n < segmentCount; n++) loadSegmentImage(fnum, n);

    loadMasks(fnum);

    loadLocks(fnum);

    return;
}

void saveChangedSliceData(int fnum)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //save all data for this slice
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->Dirty) saveSegmentImage(fnum, i);
        segments[i]->Dirty = false;
    }
    const bool masksWereDirty = requireProject()->masksDirty();
    if (masksWereDirty) saveMasks(fnum);
    if (requireProject()->locksDirty()) saveLocks(fnum);
    requireProject()->setMasksDirty(false);
    requireProject()->setLocksDirty(false);
}
