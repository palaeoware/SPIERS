/**
 * @file
 * Header: Mask, one mask of the project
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

#ifndef MASK_H
#define MASK_H

#include <QString>

class Project;


constexpr int MAX_MASKS = 256; /// Most masks a project can have: a pixel's mask number is one byte

/**
 * @brief The Mask class — overlay mask/layer
 */
class Mask
{
public:
    Mask(Project &project, QString name);

    int id;                                 /// Run-time identity (Project::newMaskId()), not saved: the undo history finds the mask by it
    QString name;
    int foreColour[3];                      /// Foreground RGB color
    int backColour[3];                      /// Background RGB color
    bool show;                              /// Visible
    bool write;                             /// Editable
    int contrast;                           /// Display contrast
    bool lock;                              /// Locked from editing
    int listOrder;                          /// Display list position
};

#endif // MASK_H
