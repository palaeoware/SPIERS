/**
 * @file
 * Header: What shows the machine-learning model to the user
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

#ifndef MLINTERFACELISTENER_H
#define MLINTERFACELISTENER_H

#include <QString>

class MLCachedAccess;

/**
 *
 * What shows the machine-learning model to the user (the GUI's Generation
 * panel): the feature table, the status line and the slice image. MLInterface
 * tells it when each needs redrawing. GUI thread only.
 *
 **/
class MLInterfaceListener
{
public:
    virtual ~MLInterfaceListener() = default;
    /// The feature data was replaced: anything holding the old MLCachedAccess must let it go now
    virtual void featureDataReplaced() = 0;
    /// The feature table for @p data must exist: made and filled if there is none
    virtual void featureTableNeeded(MLCachedAccess *data) = 0;
    /// The features changed: fill the table again
    virtual void featuresChanged() = 0;
    /// The features' importances changed
    virtual void importancesChanged() = 0;
    /// The model's state, as @p status describes it, changed
    virtual void statusChanged(const QString &status) = 0;
    /// The current slice was generated again: redraw it
    virtual void currentSliceGenerated() = 0;
};

#endif // MLINTERFACELISTENER_H
