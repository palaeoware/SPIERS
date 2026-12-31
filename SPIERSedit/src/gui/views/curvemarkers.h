/**
 * @file
 * Header: The markers on the nodes of the selected curve in the slice view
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

#ifndef CURVEMARKERS_H
#define CURVEMARKERS_H

class QGraphicsScene;

/**
 *
 * Removes the curve node markers from @p scene and, in curve mode with a curve
 * selected, draws a marker on each node of that curve on the current slice
 * (GuiState::curveMarkers() keeps them).
 *
 **/
void drawCurveMarkers(QGraphicsScene *scene);

#endif // CURVEMARKERS_H
