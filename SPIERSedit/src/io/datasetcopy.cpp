/**
 * @file
 * Source: Copying a dataset's files to a new folder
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

#include "app/globals.h"
#include "app/workprogress.h"
#include "io/datasetcopy.h"
#include "io/spe/legacysettings.h"

#include <QFile>
#include <QStringList>

bool copyDataset(Project &project, WorkProgress &progress, QDir source, QDir dest, bool cancellable)
{
    if (!copyDatasetFiles(progress, source, dest, cancellable)) return false;
    importLegacyCurves(project, progress, source);
    return true;
}

bool copyDatasetFiles(WorkProgress &progress, QDir source, QDir dest, bool cancellable)
{
    const QStringList FilesToCopy = source.entryList(QDir::Files);
    const QString n1 = source.canonicalPath();
    const QString n2 = dest.canonicalPath();

    progress.begin(QStringLiteral("Copying Files..."), cancellable);
    const auto timersPaused = pauseTimersForWork();
    bool stopped = false;
    int n = 0;
    progress.setSteps(FilesToCopy.count());
    for (const QString &str : FilesToCopy)
    {
        if (str.left(6) != "curves" && !QFile::copy(n1 + "/" + str, n2 + "/" + str))
        {
            showMessageBox(QStringLiteral("Could not copy %1 (is it open in another program, or the disk full?). The copy has been stopped and removed.").arg(str));
            stopped = true;
            break;
        }
        progress.setStep(n++);
        if (progress.stopRequested())
        {
            stopped = true;
            break;
        }
    }
    progress.end();
    return !stopped;
}
