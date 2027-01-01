/**
 * @file
 * Header: ViewState, the 3D view's camera counters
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

#ifndef VIEWSTATE_H
#define VIEWSTATE_H

/**
 *
 * How far the view has been turned and moved since the default position, as
 * the status bar shows it, and the width the view shows. Not saved: the objects'
 * matrices hold the real movement. Owned by GlWidget; GUI thread only.
 *
 **/
struct ViewState
{
    float rotationX = 0.0f;  /// Degrees turned about each axis (the first object's turns)
    float rotationY = 0.0f;
    float rotationZ = 0.0f;
    float transformX = 0.0f; /// Distance moved along each axis
    float transformY = 0.0f;
    float transformZ = 0.0f;
    double currentFOV = 0.0; /// Width the view shows, in millimetres
};

#endif // VIEWSTATE_H
