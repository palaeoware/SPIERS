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

// The slice files moved to io/slices/; included here until their callers include them
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/sourceimagefiles.h"

extern void WriteSettings();
/// Called by WriteSettings() before it writes anything: the GUI copies what only it holds (notes, window layout, ML settings) into the project
void setSettingsWriteHandler(const std::function<void()> &handler);
/// Gives WriteSettings() the ML feature list to save (the ML code's current one); without one, the list read from the file is saved again
void setMlFeaturesForSaving(const std::function<QByteArray()> &features);
extern bool CheckSettingsFile(const QString &fullPath);
extern void ReadSettings();
extern void DumpSettings();
extern void ApplyDefaultSettings();

#endif // __FILEIO_H__
