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
    mergeObjects.clear();
}

OutputObject::~OutputObject()
{
    qDeleteAll(compressedSpvArrays.begin(), compressedSpvArrays.end());
    qDeleteAll(gridArrays.begin(), gridArrays.end());
}

void OutputObject::setUpForRender(Project &project)
{
    const int maxUsedMask = project.maxUsedMask();
    const int segmentCount = project.segmentCount();
    const ProjectSlices slices = project.slices();
    temparray.clear();

    if (compressedSpvArrays.isEmpty())
    {
        for (int i = 0; i < slices.files.count(); i++)
        {
            compressedSpvArrays.append(new QByteArray);
            gridArrays.append(new QByteArray);
        }
    }

    useMasks.clear();
    for (int i = 0; i <= maxUsedMask; i++)
    {
        if (componentMasks.indexOf(i) >= 0)
        {
            useMasks.append(true);
        }
        else
        {
            useMasks.append(false);
        }
    }

    useSegs.clear();
    for (int i = 0; i < segmentCount; i++)
    {
        if (componentSegments.indexOf(i) >= 0)
        {
            useSegs.append(true);
        }
        else
        {
            useSegs.append(false);
        }
    }
}
