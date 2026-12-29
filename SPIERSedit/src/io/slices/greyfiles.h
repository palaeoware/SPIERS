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

extern void LoadGreyData(int fnum, int seg);
extern void SaveGreyData(int fnum, int seg);
/// Segment @p seg of slice @p fnum of @p project as a separate image, without touching its grey arrays.
/// For other threads: @p workingFolder is the project's settings file name, read on the GUI thread; no dialogs
extern QImage ReadGreyForSlice(Project &project, const QString &workingFolder, int fnum, int seg);
/// Called when a segment image of the shown slice cannot be read, with its file; the loader then reads it again, until it loads. Without one, the segment is blank.
void setSegmentImageLoadFailedHandler(const std::function<void(const QString &file)> &handler);
extern void SimpleSaveGreyData(int fnum, int seg, QImage greydata);
extern bool SimpleLoadGreyData(int fnum, int seg, QImage *greydata);
extern bool SimpleLoadGreyDataForFile(const QString &fileName, int seg, QImage *greydata);

#endif // GREYFILES_H
