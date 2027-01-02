/**
 * @file
 * Header: Project Listener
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

#ifndef PROJECTLISTENER_H
#define PROJECTLISTENER_H

/**
 *
 * What the model code (the readers, VAXML) tells the window while it works:
 * MainWindow implements it and gives it to the project
 * (Project::setListener()), as SPIERSedit's MainWindow gives MLInterface its
 * listener. Each does nothing here, so with none set (the unit tests) nothing
 * happens. GUI thread only.
 *
 **/
class ProjectListener
{
public:
    virtual ~ProjectListener() = default;

    /// Work that lets events through has started: commands that remove or export objects must wait
    virtual void workStarted() {}
    /// That work is over: the commands can run again
    virtual void workFinished() {}
    /// Objects were added or changed: the object tree and pieces list show them again
    virtual void objectsChanged() {}
    /// Settings read from a file: the controls show them again
    virtual void settingsChanged() {}
    /// The 3D view draws again
    virtual void redrawNeeded() {}
};

#endif // PROJECTLISTENER_H
