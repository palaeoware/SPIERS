/**
 * @file
 * Header: The slice image in the main view: making its scene, showing the current slice and saving it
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

#ifndef SLICEIMAGE_H
#define SLICEIMAGE_H

#include <QString>

class QGraphicsView;

/// Saves the slice image as shown in the main view to @p fname
void SaveMainImage(QString fname);
/// Deletes the slice image and the main view's scene (before another project's are made)
void ClearImages();
/// Makes the main view's scene and slice image for a newly opened project, and empties its grey arrays
void InitImage(QGraphicsView *gv);
/// Draws the current slice in @p gv (with the masks, segments and curve markers) at the project's zoom
void ShowImage(QGraphicsView *gv);

#endif // SLICEIMAGE_H
