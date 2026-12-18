/**
 * @file
 * Implementation: Project manager singleton class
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

#include "projectmanager.h"
#include "project.h"

#include <QMutexLocker>
#include <QtDebug>

QAtomicPointer<ProjectManager> ProjectManager::s_instance(nullptr);

/**
 *
 * Get the singleton instance: the first ProjectManager constructed (MainWindow
 * creates and owns it). Returns nullptr when none exists. It never creates one
 * itself, so there is only ever one way to make the manager and no race
 * between two threads creating it.
 *
 **/
ProjectManager *ProjectManager::instance()
{
    return s_instance.loadAcquire();
}

/**
 *
 * The recursive lock the legacy editing code takes around slice loads, saves,
 * generation and the 3D preview build (it was the global "mutex").
 *
 * It belongs to the session, not to a Project: New, Open and Import replace the
 * project while holding it, so a per-project lock would change identity in the
 * middle of the critical section, and it also guards process-wide state such as
 * the slice cache. The preview worker locks it, then checks that its project is
 * still current. Take it before any Project lock, never after one.
 *
 **/
QRecursiveMutex &ProjectManager::legacyMutex()
{
    static QRecursiveMutex mutex;
    return mutex;
}

/**
 *
 * Convenience static accessor for current project.
 *
 **/
ProjectPtr ProjectManager::current()
{
    ProjectManager *manager = instance();
    return manager != nullptr ? manager->currentProject() : ProjectPtr();
}

/**
 *
 * Constructor: Initialize manager with no project open. The first manager
 * constructed becomes the singleton; later ones work but are not registered.
 *
 **/
ProjectManager::ProjectManager(QObject *parent)
    : QObject(parent)
{
    if (!s_instance.testAndSetOrdered(nullptr, this))
    {
        qWarning() << "ProjectManager: an instance already exists; this one is not the singleton";
    }
}

/**
 *
 * Destructor: Drop any open project without emitting signals. Receivers such
 * as MainWindow may already be part way through their own destruction.
 *
 **/
ProjectManager::~ProjectManager()
{
    ProjectPtr project;
    {
        QMutexLocker locker(&m_projectMutex);
        project.swap(m_currentProject);
    }
    if (!project.isNull())
    {
        disconnect(project.data(), nullptr, this, nullptr);
    }
    // Dropping our reference deletes the project later, unless a worker still holds one.
    s_instance.testAndSetOrdered(this, nullptr);
}

// ---- Project Lifecycle ----

/**
 *
 * Create a new empty project from a list of image file paths. Replaces any
 * open project: projectClosed is emitted for the old one (with no project
 * current), then projectOpened once for the new one.
 *
 **/
bool ProjectManager::newProject(const QStringList &imagePaths)
{
    ProjectPtr project = createProject();

    project->updateSlices([&imagePaths](ProjectSlices &slices)
    {
        slices.files = imagePaths;
        slices.fullFiles = imagePaths; // TODO: Convert to full paths when wired to fileio
        slices.fileCount = imagePaths.count();
    });
    project->resetFilesDirty();

    replaceCurrentProject(project);
    return true;
}

/**
 *
 * Open an existing project from disk. An invalid path is rejected before
 * anything changes, so the open project is kept.
 *
 **/
bool ProjectManager::openProject(const QString &settingsPath)
{
    // TODO: Load project data from disk using FileIO module
    // For now, just validate the path.
    if (settingsPath.isEmpty())
    {
        return false;
    }

    ProjectPtr project = createProject();
    project->setSettingsFileName(settingsPath);
    project->setFullSettingsFileName(settingsPath);

    replaceCurrentProject(project);
    return true;
}

/**
 *
 * Save current project to disk (uses existing file path).
 *
 **/
bool ProjectManager::saveProject()
{
    QMutexLocker locker(&m_projectMutex);

    if (m_currentProject.isNull())
    {
        return false;
    }

    // TODO: Save project data to disk using FileIO module
    // For now, just return success
    return true;
}

/**
 *
 * Save project to new file path.
 *
 **/
bool ProjectManager::saveProjectAs(const QString &settingsPath)
{
    QMutexLocker locker(&m_projectMutex);

    if (m_currentProject.isNull())
    {
        return false;
    }

    if (settingsPath.isEmpty())
    {
        return false;
    }

    m_currentProject->setSettingsFileName(settingsPath);
    m_currentProject->setFullSettingsFileName(settingsPath);

    // TODO: Save project data to disk using FileIO module
    return true;
}

/**
 *
 * Close current project and clean up resources. projectClosed is emitted
 * after the lock is released, so its receivers may call back into the manager.
 *
 **/
bool ProjectManager::closeProject()
{
    // TODO: Save current state before closing (if auto-save enabled)
    return replaceCurrentProject(ProjectPtr());
}

// ---- State Queries ----

/**
 *
 * Check if a project is currently open.
 *
 **/
bool ProjectManager::hasOpenProject() const
{
    QMutexLocker locker(&m_projectMutex);
    return !m_currentProject.isNull();
}

/**
 *
 * Get the current project (null if no project is open).
 *
 **/
ProjectPtr ProjectManager::currentProject() const
{
    QMutexLocker locker(&m_projectMutex);
    return m_currentProject;
}

// ---- Convenience Methods ----

/**
 *
 * Get current file index (delegates to project). Lock order: manager lock,
 * then the project's own lock.
 *
 **/
int ProjectManager::currentFile() const
{
    QMutexLocker locker(&m_projectMutex);

    if (m_currentProject.isNull())
    {
        return -1;
    }

    return m_currentProject->currentFile();
}

/**
 *
 * Set current file index (delegates to project).
 *
 **/
void ProjectManager::setCurrentFile(int index)
{
    QMutexLocker locker(&m_projectMutex);

    if (!m_currentProject.isNull())
    {
        m_currentProject->setCurrentFile(index);
    }
}

/**
 *
 * Get segment count (delegates to project).
 *
 **/
int ProjectManager::segmentCount() const
{
    QMutexLocker locker(&m_projectMutex);

    if (m_currentProject.isNull())
    {
        return 0;
    }

    return m_currentProject->segmentCount();
}

// ---- Private Helpers ----

/**
 *
 * Create a project owned by a shared pointer whose deleter is deleteLater(),
 * so whichever thread drops the last reference, the project is deleted on the
 * thread it lives on (the GUI thread). It has no QObject parent: the shared
 * pointer alone owns it.
 *
 **/
ProjectPtr ProjectManager::createProject()
{
    return ProjectPtr(new Project(), &QObject::deleteLater);
}

/**
 *
 * Make @p project the current project (null just closes). Callers build and
 * validate the new project first, so a failure never disturbs the open one.
 *
 * Order: the old project is taken out and projectClosed is emitted while no
 * project is current; then the new project is installed and projectOpened is
 * emitted. Receivers of projectClosed therefore see no project, and receivers
 * of projectOpened see only the new one. Between the two steps another thread
 * may briefly see no project, which every caller must handle anyway. No signal
 * is emitted while the lock is held. Returns true if anything changed.
 *
 * The old project is deleted once the last ProjectPtr to it is released, so a
 * worker still using it is safe.
 *
 **/
bool ProjectManager::replaceCurrentProject(const ProjectPtr &project)
{
    ProjectPtr previous;
    {
        QMutexLocker locker(&m_projectMutex);
        previous.swap(m_currentProject);
    }
    const bool closed = !previous.isNull();
    if (closed)
    {
        disconnect(previous.data(), nullptr, this, nullptr);
        previous.reset();
        emit projectClosed();
    }

    if (!project.isNull())
    {
        connect(project.data(), &Project::projectChanged, this, &ProjectManager::onProjectChanged);
        {
            QMutexLocker locker(&m_projectMutex);
            m_currentProject = project;
        }
        emit projectOpened(project);
    }
    return closed || !project.isNull();
}

/**
 *
 * Handle project changed signal from current project.
 *
 **/
void ProjectManager::onProjectChanged()
{
    emit projectChanged();
}
