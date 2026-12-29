/**
 * @file
 * Header: OutputObject, one output object of the project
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

#ifndef OUTPUTOBJECT_H
#define OUTPUTOBJECT_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

class Project;


/**
 * @brief The OutputObject class — 3D object component for export
 */
class OutputObject
{
public:
    OutputObject(Project &project, QString name);

    static constexpr uchar NO_KEY = 0; /// Key of an object with no hotkey
    ~OutputObject();

    int Id;                                 /// Run-time identity (Project::newOutputObjectId()), not saved: the Output panel finds the object's row by it
    QString Name;
    int Resample;                           /// Resample percentage
    int Colour[3];                          /// RGB color
    QList<int> ComponentMasks;              /// Included masks
    QList<int> ComponentSegments;           /// Included segments
    QList<int> CurveComponents;             /// Included curves
    int ListOrder;                          /// Display list position
    bool IsGroup;                           /// Is a group container
    int Parent;                             /// Parent object index (-1 = root)
    uchar Key;                              /// Hotkey in SPIERSview: a letter or digit, or NO_KEY
    bool Show;                              /// Visible in output
    bool Merge;                             /// Merge with other objects
    bool Expanded;                          /// Tree expanded state
    bool TempSelected;                      /// Temporary selection state

    // Output-only temporary data
    QByteArray temparray;                   /// Temporary work array
    QByteArray Outputarray;                 /// Output data array
    QList<QByteArray *> CompressedSPVarrays; /// Per-file compressed SPV data
    QList<QByteArray *> GridArrays;        /// Per-file grid arrays
    int bigposfirst;                        /// Output position start
    int bigpos;                             /// Current output position
    int tpos;                               /// Temporary position
    QList<bool> UseMasks;                   /// Per-mask usage flag
    QList<bool> UseSegs;                    /// Per-segment usage flag
    QList<OutputObject *> MergeObjects;     /// Objects to merge with

    void SetUpForRender(Project &project);
};

#endif // OUTPUTOBJECT_H
