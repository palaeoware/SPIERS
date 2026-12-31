/**
 * @file
 * Header: The icons of the editing modes, Undo and Redo, coloured for the theme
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

#ifndef ACTIONICONS_H
#define ACTIONICONS_H

#include "../../../../SPIERScommon/src/customstyletheme.h"

#include <QIcon>

/**
 *
 * The actions with a picture of their own, shown in the menus and on the toolbar.
 *
 **/
enum class ActionIcon
{
    Brighten, /// Brighten/darken mode (a bulb)
    Segment,  /// Segment mode
    Recalc,   /// Recalc mode
    Curve,    /// Curve mode
    Lock,     /// Lock mode
    Mask,     /// Mask mode
    Undo,     /// Undo
    Redo      /// Redo
};

/**
 *
 * The icon for an action, recoloured for the theme so that every part that meets
 * the background has a contrast of at least 4.5:1 (WCAG AA) with the menu, menu bar,
 * toolbar, hovered button and highlighted item of that theme. The pictures are the
 * program's .bmp files; only their colours change. The dark theme keeps the original
 * light grey; the light theme uses dark grey. The Lock and Mask pictures keep their
 * hues: darker for the light theme, lighter for the dark one.
 *
 **/
QIcon themedActionIcon(ActionIcon icon, ThemeMode mode);

#endif // ACTIONICONS_H
