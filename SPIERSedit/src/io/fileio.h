/**
 * @file
 * Header: File IO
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

#ifndef __FILEIO_H__
#define __FILEIO_H__

#include "project/slicecache.h"

#include <QDateTime>
#include <QList>
#include <QImage>
#include <QByteArray>
#include <QDir>

#include <functional>

class Project;

extern void LoadAllData(int fnum);
extern void LoadColourData(int fnum);
extern void LoadGreyData(int fnum, int seg);
extern void SaveGreyData(int fnum, int seg);
extern void LoadMasks(int fnum);
/// Segment @p seg of slice @p fnum of @p project as a separate image, without touching its grey arrays.
/// For other threads: @p workingFolder is the project's settings file name, read on the GUI thread; no dialogs
extern QImage ReadGreyForSlice(Project &project, const QString &workingFolder, int fnum, int seg);
/// The masks of slice @p fnum of @p project as a separate array, without touching its mask buffer (as ReadGreyForSlice)
extern QByteArray ReadMasksForSlice(Project &project, const QString &workingFolder, int fnum);
extern void SaveMasks(int fnum);
extern void LoadLocks(int fnum);
extern void SaveLocks(int fnum);
extern void WriteSettings();
/// Called by WriteSettings() before it writes anything: the GUI copies what only it holds (notes, window layout, ML settings) into the project
void setSettingsWriteHandler(const std::function<void()> &handler);
/// Gives WriteSettings() the ML feature list to save (the ML code's current one); without one, the list read from the file is saved again
void setMlFeaturesForSaving(const std::function<QByteArray()> &features);
/// Called when a segment image of the shown slice cannot be read, with its file; the loader then reads it again, until it loads. Without one, the segment is blank.
void setSegmentImageLoadFailedHandler(const std::function<void(const QString &file)> &handler);
extern bool CheckSettingsFile(const QString &fullPath);
extern void ReadSettings();
extern void DumpSettings();
extern void ApplyDefaultSettings();
extern void WriteAllData(int fnum);
extern void SaveMasks(int fnum);
extern void InvalidateAllGreyCaches(); //use after segment delete
extern void ClearCache();
extern int CacheIndex(int fnum);
extern int GetCacheIndex(int fnum);
/**
 *
 * What a direct load of a slice's masks or locks file found.
 *
 **/
enum class WorkingFileRead
{
    Read,      /// The file was read into the array
    Missing,   /// There is no file (or it is empty): the slice has none
    Unreadable /// The file could not be read and the user went on without it (reportReadFailure())
};

extern WorkingFileRead SimpleLoadLocks(int fnum, int expectedsize, QByteArray *array);
extern void SimpleSaveLocks(int fnum, QByteArray array);
extern WorkingFileRead SimpleLoadMasks(int fnum, int expectedsize, QByteArray *array);
extern WorkingFileRead SimpleLoadMasksForFile(const QString &fileName, int expectedsize, QByteArray *array);
extern void SimpleSaveMasks(int fnum, QByteArray array);
extern void SimpleSaveGreyData(int fnum, int seg, QImage greydata);
extern bool SimpleLoadGreyData(int fnum, int seg, QImage *greydata);
extern bool SimpleLoadGreyDataForFile(const QString &fileName, int seg, QImage *greydata);
extern bool SimpleLoadColourData(QString fname);


#endif // __FILEIO_H__
