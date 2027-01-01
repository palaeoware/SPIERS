/**
 * @file
 * Source: Holds the project SPIERSview has open: ProjectManager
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

#include "project/projectmanager.h"

ProjectManager *ProjectManager::s_instance = nullptr;

ProjectManager::ProjectManager(QObject *parent)
    : QObject(parent)
{
    if (s_instance == nullptr)
    {
        s_instance = this;
    }
}

ProjectManager::~ProjectManager()
{
    if (s_instance == this)
    {
        s_instance = nullptr;
    }
}

ProjectManager *ProjectManager::instance()
{
    return s_instance;
}

ProjectPtr ProjectManager::current()
{
    return s_instance != nullptr ? s_instance->currentProject() : ProjectPtr();
}

ProjectPtr ProjectManager::currentProject() const
{
    return m_currentProject;
}

ProjectPtr ProjectManager::replaceWithFreshProject()
{
    m_currentProject = ProjectPtr::create();
    return m_currentProject;
}
