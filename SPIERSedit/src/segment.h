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

class QTreeWidgetItem;

/**
 * @brief The Segment class — represents a 3D reconstructed anatomical structure
 */
class Segment
{
public:
    Segment(QString name);

    int Id;                                 /// Run-time identity (Project::newSegmentId()), not saved: the undo history finds the segment by it
    QString Name;
    int Colour[3];                          /// RGB color
    int LinPercent[3];                      /// Linearization percentages (RGB)
    int LinGlobal;                          /// Global linearization percentage
    bool LinInvert;                         /// Invert linearization
    double NeighbourBright;                 /// Neighbor brightness parameter
    int NeighbourSparse;                    /// Neighbor sparsity
    bool NeighbourSingle;                   /// Single neighbor mode
    double PolyRedConsts[10];               /// Polynomial color constants (red)
    double PolyGreenConsts[10];             /// Polynomial color constants (green)
    double PolyBlueConsts[10];              /// Polynomial color constants (blue)
    double PolyKall;                        /// Polynomial overall constant
    int PolyOrder;                          /// Polynomial order
    int PolySparse;                         /// Polynomial sparsity
    int PolyRetries;                        /// Polynomial fit retries
    int PolyConverge;                       /// Polynomial convergence threshold
    double PolyScale;                       /// Polynomial scale factor
    int PolyContrast;                       /// Polynomial contrast
    int RangeBase;                          /// Range base value
    int RangeTop;                           /// Range top value
    double RangeGradient;                   /// Range gradient
    double RangeCenter;                     /// Range center
    int ListOrder;                          /// Display list position
    bool Dirty;                             /// Changed on current slice
    bool UndoDirty;                         /// Changed since last undo save
    bool Locked;                            /// Locked from editing
    bool Activated;                         /// Active/visible
    QTreeWidgetItem *widgetitem;            /// Tree widget item pointer
};

#endif // SEGMENT_H
