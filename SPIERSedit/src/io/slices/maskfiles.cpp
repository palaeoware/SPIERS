/**
 * @file
 * Source: Reading and writing the masks of a slice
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

#include "io/slices/maskfiles.h"
#include "io/slices/workingbytefiles.h"
#include "io/slices/workingfilepaths.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"

#include <QMutexLocker>

/**
 *
 * Reads every mask number in @p masks that names no mask of the project
 * (fewer than @p maskCount masks: a damaged file, or masks from another
 * project) as mask 0. The display and the panels index the mask list by
 * these numbers.
 *
 **/
static void clampMaskNumbers(QByteArray &masks, int maskCount)
{
    const uchar *data = reinterpret_cast<const uchar *>(masks.constData());
    const qsizetype size = masks.size();
    for (qsizetype i = 0; i < size; i++)
    {
        if (data[i] >= maskCount)
        {
            uchar *writable = reinterpret_cast<uchar *>(masks.data()); // detaches only when something changes
            for (qsizetype j = i; j < size; j++)
            {
                if (writable[j] >= maskCount)
                {
                    writable[j] = 0;
                }
            }
            return;
        }
    }
}

static const WorkingByteFile MASKS_FILE = {QStringLiteral("masks"), 1, &masksFilePath, &Cache::Masks, true, true}; /// See WorkingByteFile

void LoadMasks(int fnum)
//Load the masks as a byte array
{
    PixelBuffersLocker pixelsLocker;
    Project &project = *requireProject();
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    loadWorkingByteFile(project, MASKS_FILE, project.settingsFileName(), true, fnum, project.masks());
    clampMaskNumbers(project.masks(), project.maskSettings().size());
}

QByteArray ReadMasksForSlice(Project &project, const QString &workingFolder, int fnum)
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QByteArray masks;
    loadWorkingByteFile(project, MASKS_FILE, workingFolder, false, fnum, masks);
    clampMaskNumbers(masks, project.maskSettings().size());
    return masks;
}

void SaveMasks(int fnum)
//Save the masks as a byte array
{
    PixelBuffersLocker pixelsLocker;
    saveWorkingByteFile(*requireProject(), MASKS_FILE, fnum, requireProject()->masks());
}

void SimpleSaveMasks(int fnum, QByteArray array)
{
    writeWorkingByteFileDirect(*requireProject(), MASKS_FILE, requireProject()->slices().fullFiles.at(fnum), array);
}

WorkingFileRead SimpleLoadMasks(int fnum, int expectedsize, QByteArray *array)
{
    const ProjectSlices slices = requireProject()->slices();
    return SimpleLoadMasksForFile(slices.fullFiles.at(fnum), expectedsize, array);
}

WorkingFileRead SimpleLoadMasksForFile(const QString &fileName, int expectedsize, QByteArray *array)
{
    const WorkingFileRead read = readWorkingByteFileDirect(*requireProject(), MASKS_FILE, fileName, expectedsize, array);
    if (read == WorkingFileRead::Read)
    {
        clampMaskNumbers(*array, requireProject()->maskSettings().size());
    }
    return read;
}
