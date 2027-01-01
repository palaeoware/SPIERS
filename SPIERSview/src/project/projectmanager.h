/**
 * @file
 * Header: Holds the project SPIERSview has open: ProjectManager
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

#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include "project/project.h"

#include <QObject>

/**
 *
 * Holds the open project. The first manager made is the one current() and
 * requireProject() use; MainWindow makes it, with a fresh project, before
 * anything else. GUI thread only.
 *
 **/
class ProjectManager : public QObject
{
    Q_OBJECT

public:
    explicit ProjectManager(QObject *parent = nullptr);
    ~ProjectManager() override;

    ProjectManager(const ProjectManager &) = delete;
    ProjectManager &operator=(const ProjectManager &) = delete;

    /// The first manager made, or nullptr if there is none
    static ProjectManager *instance();
    /// The open project of instance(), or null
    static ProjectPtr current();

    /// The open project (null if none). Holding the pointer keeps the project alive after it is replaced.
    ProjectPtr currentProject() const;
    /// Replaces the open project with a new, empty one and returns it
    ProjectPtr replaceWithFreshProject();

private:
    static ProjectManager *s_instance;
    ProjectPtr m_currentProject;
};

/**
 *
 * The open project, for GUI code: take it once at the top of a function,
 * const ProjectPtr project = requireProject(); (the pointer keeps it alive
 * while the function runs). Asserts in debug builds if there is none.
 *
 **/
inline ProjectPtr requireProject()
{
    ProjectPtr project = ProjectManager::current();
    Q_ASSERT_X(!project.isNull(), "requireProject", "no project is open (is MainWindow constructed?)");
    return project;
}

#endif // PROJECTMANAGER_H
