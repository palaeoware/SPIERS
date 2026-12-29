/**
 * @file
 * Header: Creating and removing segment working files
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

#ifndef SEGMENTFILES_H
#define SEGMENTFILES_H

#include <QList>

class Project;
class WorkProgress;

/**
 *
 * Writes an empty working file for segment @p snum (its index; the files are
 * numbered from 1) on every slice. Returns true when every file is written.
 * Escape stops it, and a file that cannot be written ends it: the files it
 * wrote are removed again, so the caller adds no segment and leaves nothing.
 *
 **/
bool makeNewSegmentFiles(Project &project, WorkProgress &progress, int snum);

/**
 *
 * Deletes the segments at the indices in @p list: removes their working
 * files on every slice, renames the files of the segments after them to
 * their new numbers, and renumbers the segments, the current segments, the
 * curves' segments and the output objects' segments.
 *
 **/
void deleteSegments(Project &project, WorkProgress &progress, QList<int> list);

#endif // SEGMENTFILES_H
