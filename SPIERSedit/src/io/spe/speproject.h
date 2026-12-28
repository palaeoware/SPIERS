/**
 * @file
 * Header: SpeData taken from and put into the project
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

#ifndef SPEPROJECT_H
#define SPEPROJECT_H

#include "io/spe/spedata.h"

class Project;
class QString;

/**
 *
 * What @p project would save in its .spe file. The ML feature list is the
 * project's (the one read from the file); WriteSettings() puts the ML code's
 * current list in its place.
 *
 **/
SpeData speDataFromProject(Project &project);

/**
 *
 * Puts @p data, read from the .spe in @p speFolder, into @p project (the
 * open project: new segments, masks and curves take it from
 * requireProject()). The slice files are taken as beside the .spe, so a
 * project can be moved; with z sampling, the working slices are every
 * zsparsity-th source slice.
 *
 **/
void applySpeData(Project &project, const SpeData &data, const QString &speFolder);

#endif // SPEPROJECT_H
