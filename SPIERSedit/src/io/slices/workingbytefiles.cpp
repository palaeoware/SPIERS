/**
 * @file
 * Source: Reading and writing a slice's masks or locks file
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
#include "io/slices/workingbytefiles.h"
#include "project/project.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QMutexLocker>

namespace
{

/// What the cache keeps of @p buffer at @p cacheLevel: @p stored (@p buffer as written, at file level @p storedLevel) when the levels match
QByteArray *cacheCopy(const QByteArray &buffer, const QByteArray &stored, int storedLevel, int cacheLevel)
{
    if (cacheLevel == 0)
    {
        return new QByteArray(buffer);
    }
    if (storedLevel == cacheLevel)
    {
        return new QByteArray(stored);
    }
    return new QByteArray(qCompress(buffer, cacheLevel));
}

}

void loadWorkingByteFile(Project &project, const WorkingByteFile &file, const QString &workingFolder, bool interactive, int fnum, QByteArray &buffer)
{
    QList<Cache *> &caches = project.sliceCache().entries;
    const ProjectGeometry geometry = project.geometry();
    const int cacheLevel = appSettings().cacheCompressionLevel();
    const bool cached = file.cachedWhenTunedForRendering || !appSettings().renderCache();
    const qsizetype size = static_cast<qsizetype>(geometry.fwidth) * geometry.fheight * file.bytesPerPixel;

    if (cached)
    {
        const int index = project.sliceCache().indexOf(fnum);
        if (index >= 0 && caches[index]->*file.cached != nullptr)
        {
            const QByteArray &copy = *(caches[index]->*file.cached);
            buffer = cacheLevel > 0 ? qUncompress(copy) : copy;
            return;
        }
    }

    const QString path = file.path(project.slices().files.at(fnum), workingFolder);
    QFile onDisk(path);
    QByteArray contents;
    if (project.sliceWriter().pendingBytes(path, &contents))
    {
        // its file is still queued: the queue has the latest
    }
    else if (!onDisk.exists() || onDisk.size() == 0)
    {
        contents = QByteArray(size, 0);
    }
    else
    {
        const QString message = QStringLiteral("Could not read the %1 file %2. Check it is not open in another program. If you continue without it, "
                                               "this slice's %1 show blank and are not saved until the file can be read again.").arg(file.kind, path);
        while (!onDisk.open(QIODevice::ReadOnly))
        {
            // No dialogs off the GUI thread: blank, cached nowhere
            if (!interactive || !retryRead(project, path, message))
            {
                buffer = QByteArray(size, 0);
                return;
            }
        }
        if (interactive)
        {
            project.setFileUnreadable(path, false);
        }
        contents = onDisk.readAll();
    }
    const bool compressed = contents.size() != size;
    buffer = compressed ? qUncompress(contents) : contents;

    if (cached)
    {
        // A compressed file is cached as read, whatever its level; one stored as it is, at the cache's level
        Cache *entry = caches[project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit())];
        delete (entry->*file.cached);
        if (cacheLevel == 0)
        {
            entry->*file.cached = new QByteArray(buffer);
        }
        else
        {
            entry->*file.cached = new QByteArray(compressed ? contents : qCompress(contents, cacheLevel));
        }
        entry->CalcMySize();
    }
}

void saveWorkingByteFile(Project &project, const WorkingByteFile &file, int fnum, const QByteArray &buffer)
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    if (file.savingMarksSliceChanged)
    {
        project.setFileDirty(fnum, true);
    }
    const QString path = file.path(project.slices().files.at(fnum), project.settingsFileName());
    if (project.fileUnreadable(path))
    {
        return; // the user went on without the file: the blank stand-in must never replace it
    }

    // The file is written in the background
    const int fileLevel = appSettings().fileCompressionLevel();
    const QByteArray stored = fileLevel > 0 ? qCompress(buffer, fileLevel) : buffer;
    project.sliceWriter().writeBytes(path, stored);

    if (file.cachedWhenTunedForRendering || !appSettings().renderCache())
    {
        Cache *entry = project.sliceCache().entries[project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit())];
        delete (entry->*file.cached);
        entry->*file.cached = cacheCopy(buffer, stored, fileLevel, appSettings().cacheCompressionLevel());
        entry->CalcMySize();
    }
}

WorkingFileRead readWorkingByteFileDirect(Project &project, const WorkingByteFile &file, const QString &sourceFile, int expectedSize, QByteArray *array)
{
    const QString path = file.path(sourceFile, project.settingsFileName());
    QFile onDisk(path);
    if (!onDisk.exists() || onDisk.size() == 0)
    {
        return WorkingFileRead::Missing;
    }
    const QString message = QStringLiteral("Could not read the %1 file %2. Check it is not open in another program. If you continue without it, "
                                           "this slice's %1 are taken as blank.").arg(file.kind, path);
    while (!onDisk.open(QIODevice::ReadOnly))
    {
        if (!retryRead(project, path, message))
        {
            return WorkingFileRead::Unreadable;
        }
    }
    project.setFileUnreadable(path, false);
    *array = onDisk.readAll();
    if (array->size() != expectedSize)
    {
        *array = qUncompress(*array);
    }
    return WorkingFileRead::Read;
}

void writeWorkingByteFileDirect(Project &project, const WorkingByteFile &file, const QString &sourceFile, const QByteArray &array)
{
    const QString path = file.path(sourceFile, project.settingsFileName());
    const int fileLevel = appSettings().fileCompressionLevel();
    const QByteArray contents = fileLevel > 0 ? qCompress(array, fileLevel) : array;
    if (writeWorkingFileNow(path, contents, file.kind))
    {
        project.setFileUnreadable(path, false); // written whole: it holds what it should now
    }
}
