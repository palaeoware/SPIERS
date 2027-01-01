/**
 * @file
 * Source: OutputObject, one output object of the project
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

#include "project/outputobject.h"
#include "project/projectmanager.h"

OutputObject::OutputObject(Project &project, QString name)
{
    id = project.newOutputObjectId();
    this->name = name;
    resample = 100;
    colour[0] = 255;
    colour[1] = 255;
    colour[2] = 255;
    listOrder = project.outputObjects().count();
    isGroup = false;
    parent = -1;
    show = true;
    merge = false;
    key = NO_KEY;
    expanded = false;
    tempSelected = false;
    componentMasks.clear();
    componentSegments.clear();
    curveComponents.clear();
}
