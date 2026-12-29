/**
 * @file
 * Header: Reading and writing the masks of a slice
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

#ifndef MASKFILES_H
#define MASKFILES_H

#include "io/slices/slicefileshared.h"

#include <QByteArray>
#include <QString>

class Project;

extern void LoadMasks(int fnum);
extern void SaveMasks(int fnum);
/// The masks of slice @p fnum of @p project as a separate array, without touching its mask buffer (as ReadGreyForSlice)
extern QByteArray ReadMasksForSlice(Project &project, const QString &workingFolder, int fnum);
extern WorkingFileRead SimpleLoadMasks(int fnum, int expectedsize, QByteArray *array);
extern WorkingFileRead SimpleLoadMasksForFile(const QString &fileName, int expectedsize, QByteArray *array);
extern void SimpleSaveMasks(int fnum, QByteArray array);

#endif // MASKFILES_H
