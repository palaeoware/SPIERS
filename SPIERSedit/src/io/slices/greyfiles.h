/**
 * @file
 * Header: Reading and writing the segment (grey) images of a slice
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

#ifndef GREYFILES_H
#define GREYFILES_H

#include <QImage>
#include <QString>

#include <functional>

class Project;

/// Loads segment @p seg of working slice @p fnum into the project's grey arrays, from the cache, the writer's queue or the file
extern void loadSegmentImage(Project &project, int fnum, int seg);
/// Queues segment @p seg of working slice @p fnum for writing and caches it (not for a source image the user went on without)
extern void saveSegmentImage(Project &project, int fnum, int seg);
/// Segment @p seg of slice @p fnum of @p project as a separate image, without touching its grey arrays.
/// For other threads: @p workingFolder is the project's settings file name, read on the GUI thread; no dialogs
/// With @p askUser (GUI thread only) a file that cannot be read is reported and tried again, as in loadSegmentImage(); otherwise it is blank
extern QImage readSegmentImage(Project &project, const QString &workingFolder, int fnum, int seg, bool askUser = false);
/// Called when a segment image of the shown slice cannot be read, with its file; the loader then reads it again, until it loads. Without one, the segment is blank.
void setSegmentImageLoadFailedHandler(const std::function<void(const QString &file)> &handler);
/// Writes @p greydata as segment @p seg of source slice @p fnum at once (.bmp, or .png when compressed), without the cache
extern void writeSegmentFileDirect(Project &project, int fnum, int seg, QImage greydata);
/// Reads segment @p seg of source slice @p fnum from its file into @p greydata; false if it has none
extern bool readSegmentFileDirect(Project &project, int fnum, int seg, QImage *greydata);

#endif // GREYFILES_H
