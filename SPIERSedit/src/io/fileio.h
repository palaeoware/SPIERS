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

extern void writeProjectFile(Project &project);
/// Called by writeProjectFile() before it writes anything: the GUI copies what only it holds (notes, window layout, ML settings) into the project
void setSettingsWriteHandler(const std::function<void()> &handler);
/// Gives writeProjectFile() the ML feature list to save (the ML code's current one); without one, the list read from the file is saved again
void setMlFeaturesForSaving(const std::function<QByteArray()> &features);
extern bool checkSettingsFile(const QString &fullPath);
extern void readProjectFile(Project &project);
/// Reads the .spe @p fullPath into @p project as readProjectFile() would, quietly: no message, no backup, no GUI state; whether it was read
extern bool readProjectFileQuietly(Project &project, const QString &fullPath);
extern void dumpSettings(Project &project);
extern void applyDefaultSettings(Project &project);
/// The project part of applyDefaultSettings(): a new project's settings, without the run state (cursor, gradient preview, background cache filling)
extern void applyDefaultProjectSettings(Project &project);

#endif // __FILEIO_H__
