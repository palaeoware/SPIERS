/**
 * @file
 * Header: Reading and writing a slice's masks or locks file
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

#ifndef WORKINGBYTEFILES_H
#define WORKINGBYTEFILES_H

#include "io/slices/slicefileshared.h"

#include <QByteArray>
#include <QString>

class Cache;
class Project;

/**
 *
 * The masks and locks files are the same kind of file: the slice's buffer at
 * the working size (one byte a pixel for masks, two for locks), stored as it
 * is or compressed with qCompress() when file compression is on. Each is
 * read and written by the functions below; this says what differs.
 *
 **/
struct WorkingByteFile
{
    QString kind;                     /// "masks" or "locks", for the messages
    int bytesPerPixel;                /// 1 for masks, 2 for locks
    QString (*path)(const QString &sourceFile, const QString &workingFolder); /// masksFilePath() or locksFilePath()
    QByteArray *Cache::*cached;       /// Where a slice cache entry keeps it
    bool cachedWhenTunedForRendering; /// False for locks: with "Tune cache for rendering" they are never cached (rendering does not use them)
    bool savingMarksSliceChanged;     /// True for masks: saving marks the slice changed (setFileDirty())
};

/**
 *
 * Loads the @p file of slice @p fnum of @p project, from its slice cache or
 * from disk (or the slice writer's queue), into @p buffer, and caches what it
 * read. A missing or empty file gives a blank buffer. @p workingFolder is the
 * project's working folder name. With @p interactive false (off the GUI
 * thread) a file that cannot be opened gives a blank buffer, with no
 * question and nothing marked; otherwise the user is asked (retryRead()).
 * Call with the project's slice cache mutex held.
 *
 **/
void loadWorkingByteFile(Project &project, const WorkingByteFile &file, const QString &workingFolder, bool interactive, int fnum, QByteArray &buffer);

/**
 *
 * Queues @p buffer for writing as the @p file of slice @p fnum of @p project
 * (through its slice writer) and caches it; nothing if the user went on
 * without that file (Project::fileUnreadable()). Takes the slice cache mutex.
 *
 **/
void saveWorkingByteFile(Project &project, const WorkingByteFile &file, int fnum, const QByteArray &buffer);

/**
 *
 * Reads the @p file of source image @p sourceFile from disk at once, without
 * the cache or the writer's queue, into @p array (uncompressed when it is
 * not @p expectedSize bytes), asking while it cannot be opened.
 *
 **/
WorkingFileRead readWorkingByteFileDirect(Project &project, const WorkingByteFile &file, const QString &sourceFile, int expectedSize, QByteArray *array);

/**
 *
 * Writes @p array as the @p file of source image @p sourceFile at once
 * (compressed if file compression is on), asking while it fails; a file
 * written whole is no longer marked unreadable.
 *
 **/
void writeWorkingByteFileDirect(Project &project, const WorkingByteFile &file, const QString &sourceFile, const QByteArray &array);

#endif // WORKINGBYTEFILES_H
