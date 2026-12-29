/**
 * @file
 * Source: Globals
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

#include "app/appsettings.h"
#include "app/globals.h"
#include "project/projectmanager.h"

#include <cstdlib>
#include <QSettings>
#include <QMessageBox>

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

void Message(QString message)
{
    QMessageBox::information(nullptr, "Message", message, QMessageBox::Ok);
}

void Error(QString message)
{
    QMessageBox::critical(nullptr, "ERROR", message, QMessageBox::Ok);
    exit(EXIT_FAILURE); // a fatal error must not report success to the caller
}

void ResetFilesDirty(Project &project)
{
    project.resetFilesDirty();
}

bool IsDatasetLoaded(Project &project)
{
    const ProjectSlices slices = project.slices();
    return slices.files.count() > 0;
}

void RecentFile(Project &project, QString fname)
{
    appSettings().addRecentFile(fname, project.fileNotes());
}

// ============================================================================
// QSETTINGS PERSISTENCE (Program-wide settings)
// ============================================================================

void WriteSuperGlobals()
{
    QSettings settings("Palaeoware", "SPIERSedit");
    appSettings().save(settings);
}

void ReadSuperGlobals()
{
    QSettings settings("Palaeoware", "SPIERSedit");
    appSettings().load(settings);
}
