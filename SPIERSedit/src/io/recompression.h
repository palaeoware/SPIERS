/**
 * @file
 * Header: Rewriting every working or source file at another compression level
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

#ifndef RECOMPRESSION_H
#define RECOMPRESSION_H

class Project;
class WorkProgress;

/**
 *
 * Rewrites every slice's working files (segments, masks, locks) at file
 * compression @p level (the Settings dialog's); the compression setting is
 * put back afterwards. Escape stops it between slices: each slice is
 * rewritten whole, and the loader reads either format.
 *
 **/
void recompressWorkingFiles(Project &project, WorkProgress &progress, int level);

/**
 *
 * Converts every source image to @p level's format (0 bmp, 1 png, 2 jpg),
 * offering to make greyscale images of colour files that hold grey. Each
 * image is replaced only once its replacement is written; a file that cannot
 * be converted is left as it was, and the user is told how many. Escape
 * stops it between images.
 *
 **/
void recompressSourceFiles(Project &project, WorkProgress &progress, int level);

#endif // RECOMPRESSION_H
