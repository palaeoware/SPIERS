/**
 * @file
 * Header: Output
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

#ifndef __OUTPUT_H__
#define __OUTPUT_H__

#include "project/project.h"

#include <QByteArray>

class ExportProgress;

extern void populateOutputArray(Project &project, int *fullOutArrayCount, QByteArray *fullOutArray, int *count, int firstOutputFile, int lastOutputFile, int object, int awidth, int aheight,
                                ExportProgress *progress);
extern bool freached(int f, int to, int from);
extern uchar resampleForLoRes(int x, int y, QByteArray *a, const ProjectGeometry &geometry, const ProjectOutputSettings &output);

#endif // __OUTPUT_H__
