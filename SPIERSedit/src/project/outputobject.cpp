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

OutputObject::OutputObject(QString name)
{
    Id = requireProject()->newOutputObjectId();
    Name = name;
    Resample = 100;
    Colour[0] = 255;
    Colour[1] = 255;
    Colour[2] = 255;
    ListOrder = requireProject()->outputObjects().count();
    IsGroup = false;
    Parent = -1;
    Show = true;
    Merge = false;
    Key = 0; // no hotkey
    Expanded = false;
    TempSelected = false;
    ComponentMasks.clear();
    ComponentSegments.clear();
    CurveComponents.clear();
    MergeObjects.clear();
}

OutputObject::~OutputObject()
{
    qDeleteAll(CompressedSPVarrays.begin(), CompressedSPVarrays.end());
    qDeleteAll(GridArrays.begin(), GridArrays.end());
}

void OutputObject::SetUpForRender()
{
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    temparray.clear();

    if (CompressedSPVarrays.isEmpty())
    {
        for (int i = 0; i < slices.files.count(); i++)
        {
            CompressedSPVarrays.append(new QByteArray);
            GridArrays.append(new QByteArray);
        }
    }

    UseMasks.clear();
    for (int i = 0; i <= maxUsedMask; i++)
    {
        if (ComponentMasks.indexOf(i) >= 0)
        {
            UseMasks.append(true);
        }
        else
        {
            UseMasks.append(false);
        }
    }

    UseSegs.clear();
    for (int i = 0; i < segmentCount; i++)
    {
        if (ComponentSegments.indexOf(i) >= 0)
        {
            UseSegs.append(true);
        }
        else
        {
            UseSegs.append(false);
        }
    }
}
