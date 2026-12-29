/**
 * @file
 * Header: What the slice file readers and writers share: the read failure question, the cache size, writing a file at once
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

#ifndef SLICEFILESHARED_H
#define SLICEFILESHARED_H

#include <QString>
#include <QtGlobal>

class Project;
class QByteArray;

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

/// The slice cache memory limit from the Cache Memory setting
qint64 cacheMemoryLimit();
/// Index of the open project's slice cache entry for slice @p fnum, or -1
int sliceCacheIndex(Project &project, int fnum);
/// Index of the open project's slice cache entry for slice @p fnum, made if there is none
int obtainSliceCacheIndex(Project &project, int fnum);
/// After @p path could not be read: whether to try again (asks the user the first time; see the definition)
bool retryRead(Project &project, const QString &path, const QString &message);
/// Writes @p contents to the working file @p path at once, asking while it fails; whether it was written
bool writeWorkingFileNow(const QString &path, const QByteArray &contents, const QString &kind);

#endif // SLICEFILESHARED_H
