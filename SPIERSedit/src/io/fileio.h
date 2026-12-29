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

extern void WriteSettings(Project &project);
/// Called by WriteSettings() before it writes anything: the GUI copies what only it holds (notes, window layout, ML settings) into the project
void setSettingsWriteHandler(const std::function<void()> &handler);
/// Gives WriteSettings() the ML feature list to save (the ML code's current one); without one, the list read from the file is saved again
void setMlFeaturesForSaving(const std::function<QByteArray()> &features);
extern bool CheckSettingsFile(const QString &fullPath);
extern void ReadSettings(Project &project);
extern void DumpSettings(Project &project);
extern void ApplyDefaultSettings(Project &project);

#endif // __FILEIO_H__
