/**
 * @file
 * Header: Copying a dataset's files to a new folder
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

#ifndef DATASETCOPY_H
#define DATASETCOPY_H

#include <QDir>

class Project;
class WorkProgress;

/**
 *
 * Copies the files of @p source into @p dest and reads old SPIERS curve
 * files in @p source into the curves (copyDatasetFiles(), then
 * importLegacyCurves(Project &project)). With @p cancellable, Escape stops the copying
 * between files: it then returns false, reads no curves, and the caller
 * removes what it copied.
 *
 **/
bool copyDataset(Project &project, WorkProgress &progress, QDir source, QDir dest, bool cancellable);

/**
 *
 * Copies the files of @p source into @p dest, one at a time, leaving out old
 * SPIERS curve files (named "curves..."; importLegacyCurves() reads them).
 * With @p cancellable, Escape stops it between files. A file that cannot be
 * copied stops it too, with a message naming it. Either way it returns false,
 * and the caller removes what it copied.
 *
 **/
bool copyDatasetFiles(WorkProgress &progress, QDir source, QDir dest, bool cancellable);

#endif // DATASETCOPY_H
