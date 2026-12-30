/**
 * @file
 * Header: Segment, one segment of the project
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

#ifndef SEGMENT_H
#define SEGMENT_H

#include <QString>

class Project;


/**
 * @brief The Segment class — represents a 3D reconstructed anatomical structure
 */
class Segment
{
public:
    Segment(Project &project, QString name);

    int id;                                 /// Run-time identity (Project::newSegmentId()), not saved: the undo history finds the segment by it
    QString name;
    int colour[3];                          /// RGB color
    int linPercent[3];                      /// Linearization percentages (RGB)
    int linGlobal;                          /// Global linearization percentage
    bool linInvert;                         /// Invert linearization
    double neighbourBright;                 /// Neighbor brightness parameter
    int neighbourSparse;                    /// Neighbor sparsity
    bool neighbourSingle;                   /// Single neighbor mode
    double polyRedConsts[10];               /// Polynomial color constants (red)
    double polyGreenConsts[10];             /// Polynomial color constants (green)
    double polyBlueConsts[10];              /// Polynomial color constants (blue)
    double polyKall;                        /// Polynomial overall constant
    int polyOrder;                          /// Polynomial order
    int polySparse;                         /// Polynomial sparsity
    int polyRetries;                        /// Polynomial fit retries
    int polyConverge;                       /// Polynomial convergence threshold
    double polyScale;                       /// Polynomial scale factor
    int polyContrast;                       /// Polynomial contrast
    int rangeBase;                          /// Range base value
    int rangeTop;                           /// Range top value
    double rangeGradient;                   /// Range gradient
    double rangeCenter;                     /// Range center
    int listOrder;                          /// Display list position
    bool dirty;                             /// Changed on current slice
    bool undoDirty;                         /// Changed since last undo save
    bool locked;                            /// Locked from editing
    bool activated;                         /// Active/visible
};

#endif // SEGMENT_H
