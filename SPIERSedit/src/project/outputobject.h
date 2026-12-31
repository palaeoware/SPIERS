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

    int id;                                 /// Run-time identity (Project::newOutputObjectId()), not saved: the Output panel finds the object's row by it
    QString name;
    int resample;                           /// Resample percentage
    int colour[3];                          /// RGB color
    QList<int> componentMasks;              /// Included masks
    QList<int> componentSegments;           /// Included segments
    QList<int> curveComponents;             /// Included curves
    int listOrder;                          /// Display list position
    bool isGroup;                           /// Is a group container
    int parent;                             /// Parent object index (-1 = root)
    uchar key;                              /// Hotkey in SPIERSview: a letter or digit, or NO_KEY
    bool show;                              /// Visible in output
    bool merge;                             /// Merge with other objects
    bool expanded;                          /// Tree expanded state
    bool tempSelected;                      /// Temporary selection state

    // Output-only temporary data
    QByteArray temparray;                   /// Temporary work array
    QByteArray outputArray;                 /// Output data array
    QList<QByteArray *> compressedSpvArrays; /// Per-file compressed SPV data
    QList<QByteArray *> gridArrays;        /// Per-file grid arrays
    int bigposfirst;                        /// Output position start
    int bigpos;                             /// Current output position
    int tpos;                               /// Temporary position
    QList<bool> useMasks;                   /// Per-mask usage flag
    QList<bool> useSegs;                    /// Per-segment usage flag
    QList<OutputObject *> mergeObjects;     /// Objects to merge with

    void setUpForRender(Project &project);
};

#endif // OUTPUTOBJECT_H
