/**
 * @file
 * Source: What the slice file readers and writers share: the read failure question, the cache size, writing a file at once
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
#include "app/failurereport.h"
#include "io/slices/slicefileshared.h"
#include "project/project.h"

#include <QFile>

/// The slice cache memory limit from the Cache Memory setting
qint64 cacheMemoryLimit()
{
    return static_cast<qint64>(appSettings().cacheMemoryMB()) * 1024 * 1024;
}

/**
 *
 * After @p path could not be read: whether to try again. The first time
 * the user is asked (reportReadFailure()); their going on without it marks
 * it unreadable in @p project, and later failures go on without asking.
 *
 **/
bool retryRead(Project &project, const QString &path, const QString &message)
{
    if (project.fileUnreadable(path))
    {
        return false; // the user already chose to go on without it
    }
    switch (reportReadFailure(message))
    {
    case ReadFailureChoice::RetryNow:
        return true;
    case ReadFailureChoice::ContinueWithout:
        project.setFileUnreadable(path, true);
        return false;
    case ReadFailureChoice::NotAsked:
        return false;
    }
    return false;
}

/**
 *
 * Writes @p contents to the working file @p path at once (not through the
 * background writer), asking the user (reportWriteFailure()) whether to try
 * again while it fails. @p kind names the file in the message ("masks").
 * Returns whether it was written.
 *
 **/
bool writeWorkingFileNow(const QString &path, const QByteArray &contents, const QString &kind)
{
    for (;;)
    {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size())
        {
            return true;
        }
        const QString message = QStringLiteral("Could not write the %1 file %2. Check the disk has space and the file is not read-only. "
                                               "If you stop trying, this slice's %1 file is not updated.").arg(kind, path);
        if (reportWriteFailure(message, false) != WriteFailureChoice::RetryNow)
        {
            return false;
        }
    }
}
