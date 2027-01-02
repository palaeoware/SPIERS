/**
 * @file
 * Source: The model SPIERSview has open: Project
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

#include "project/project.h"
#include "project/projectlistener.h"

Project::Project() = default;

Project::~Project() = default;

ProjectInformation &Project::information()
{
    return m_information;
}

const ProjectInformation &Project::information() const
{
    return m_information;
}

ProjectFileState &Project::fileState()
{
    return m_fileState;
}

const ProjectFileState &Project::fileState() const
{
    return m_fileState;
}

ProjectGeometry &Project::geometry()
{
    return m_geometry;
}

const ProjectGeometry &Project::geometry() const
{
    return m_geometry;
}

ProjectTriangleCounts &Project::triangleCounts()
{
    return m_triangleCounts;
}

const ProjectTriangleCounts &Project::triangleCounts() const
{
    return m_triangleCounts;
}

ProjectViewSettings &Project::viewSettings()
{
    return m_viewSettings;
}

const ProjectViewSettings &Project::viewSettings() const
{
    return m_viewSettings;
}

/**
 *
 * The menu switches for surfacing, memory and export (ProjectOptions).
 *
 **/
ProjectOptions &Project::options()
{
    return m_options;
}

const ProjectOptions &Project::options() const
{
    return m_options;
}

QList<SPV *> &Project::spvs()
{
    return m_spvs;
}

const QList<SPV *> &Project::spvs() const
{
    return m_spvs;
}

QList<SVObject *> &Project::objects()
{
    return m_objects;
}

const QList<SVObject *> &Project::objects() const
{
    return m_objects;
}

/**
 *
 * A new object's run-time id: 1, 2, 3 and so on, never one given before in this project.
 * Not saved; the view keys an object's buffers by it, as list positions change.
 *
 **/
int Project::newObjectId()
{
    return m_nextObjectId++;
}

/**
 *
 * The view the objects send their surfaces and boxes to, or nullptr (nothing is sent). Set by MainWindow.
 *
 **/
SurfaceUploads *Project::surfaceUploads() const
{
    return m_surfaceUploads;
}

void Project::setSurfaceUploads(SurfaceUploads *uploads)
{
    m_surfaceUploads = uploads;
}

/**
 *
 * The window, told about the model code's work; one that does nothing while none is set. Set by MainWindow.
 *
 **/
ProjectListener &Project::listener() const
{
    static ProjectListener nobody;
    return m_listener ? *m_listener : nobody;
}

void Project::setListener(ProjectListener *listener)
{
    m_listener = listener;
}
