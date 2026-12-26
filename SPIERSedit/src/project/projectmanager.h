/**
 * @file
 * Header: Project manager singleton class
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

#include <QAtomicPointer>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>

/**
 *
 * ProjectManager is a singleton responsible for managing the lifecycle of the
 * current Project. It creates and closes projects; loading and saving are done
 * by MainWindow and fileio, which fill a fresh project from
 * MainWindow::ReplaceWithFreshProject(). It provides the primary access point
 * for code to get the current project instance.
 *
 * Thread-safe: a QMutex protects the current-project pointer. Signals are
 * never emitted while it is held. Lock order: this manager's lock before the
 * project's own lock, never the other way round.
 *
 * MainWindow constructs and owns the single instance; instance() returns it,
 * or nullptr before it exists or after it is destroyed.
 *
 * Replacing a project closes the old one (projectClosed, with no project
 * current) before installing the new one (projectOpened), so other threads
 * can briefly see no project and must handle a null ProjectPtr. Call newProject()
 * and closeProject() only from the GUI thread; other threads
 * only read the current project.
 *
 **/
class ProjectManager : public QObject
{
    Q_OBJECT

public:
    /// Get the singleton instance (the first manager constructed), or nullptr if none exists
    static ProjectManager *instance();

    /// Convenience static accessor for the current project (null if none, or no manager)
    static ProjectPtr current();


    /// Explicitly set this as parent during construction
    explicit ProjectManager(QObject *parent = nullptr);
    ~ProjectManager();

    // Prevent copying
    ProjectManager(const ProjectManager &) = delete;
    ProjectManager &operator=(const ProjectManager &) = delete;

    // ---- Project Lifecycle ----

    /// Create a new empty project
    bool newProject(const QStringList &imagePaths);

    /// Close current project
    bool closeProject();

    // ---- State Queries ----

    /// Check if a project is currently open
    bool hasOpenProject() const;

    /// Get the current project (null if none). Holding the returned pointer keeps the project alive after it is closed.
    ProjectPtr currentProject() const;

    // ---- Convenience Methods ----

    /// Get current file index (delegates to project, returns -1 if no project)
    int currentFile() const;

    /// Set current file index (delegates to project)
    void setCurrentFile(int index);

    /// Get segment count (delegates to project, returns 0 if no project)
    int segmentCount() const;

signals:
    /// Emitted when a project is successfully opened
    void projectOpened(ProjectPtr project);

    /// Emitted when the current project is closed
    void projectClosed();

    /// Emitted when project data changes
    void projectChanged();

private slots:
    /// Internal slot to handle project changed signals
    void onProjectChanged();

private:
    /// The registered singleton (first manager constructed), or nullptr
    static QAtomicPointer<ProjectManager> s_instance;

    /// Protect m_currentProject from concurrent access
    mutable QMutex m_projectMutex;

    /// The open project (null if none). Created with a deleteLater() deleter, so it is deleted on its own thread.
    ProjectPtr m_currentProject;

    /// Helper: create a project owned by a ProjectPtr with a deleteLater() deleter
    static ProjectPtr createProject();

    /// Helper: close the current project (emit projectClosed), then install @p project if not nullptr (emit projectOpened)
    bool replaceCurrentProject(const ProjectPtr &project);
};

/// Global convenience function (Qt-style accessor)
inline ProjectManager *projectManager()
{
    return ProjectManager::instance();
}

/// Global convenience function for getting current project (null if none)
inline ProjectPtr currentProject()
{
    return ProjectManager::current();
}

/**
 *
 * The current project, for code that runs once MainWindow exists: MainWindow
 * opens a project at startup and keeps one open, so this is never null there.
 * Asserts in debug builds if called with no project.
 *
 **/
inline ProjectPtr requireProject()
{
    ProjectPtr project = ProjectManager::current();
    Q_ASSERT_X(!project.isNull(), "requireProject", "no project is open (is MainWindow constructed?)");
    return project;
}

/**
 *
 * Holds a project's pixel buffers lock (Project::pixelBuffersLock()) until the
 * end of the scope, and keeps the project alive meanwhile. By default, the
 * current project's. Make it the first statement of a function that uses the
 * pixel buffers, before taking any reference to them.
 *
 **/
class PixelBuffersLocker
{
public:
    explicit PixelBuffersLocker(ProjectPtr project = requireProject())
        : m_project(std::move(project))
    {
        m_project->pixelBuffersLock().lock();
    }

    ~PixelBuffersLocker()
    {
        m_project->pixelBuffersLock().unlock();
    }

    PixelBuffersLocker(const PixelBuffersLocker &) = delete;
    PixelBuffersLocker &operator=(const PixelBuffersLocker &) = delete;

private:
    ProjectPtr m_project; /// The project whose lock is held
};

/**
 *
 * Marks the project's editor as busy (Project::beginEditorWork()) until the
 * end of the scope, so background work such as the 3D preview's rebuild
 * waits rather than competing with it.
 *
 **/
class EditorWorkScope
{
public:
    explicit EditorWorkScope(ProjectPtr project = requireProject())
        : m_project(std::move(project))
    {
        m_project->beginEditorWork();
    }

    ~EditorWorkScope()
    {
        m_project->endEditorWork();
    }

    EditorWorkScope(const EditorWorkScope &) = delete;
    EditorWorkScope &operator=(const EditorWorkScope &) = delete;

private:
    ProjectPtr m_project; /// The project marked busy
};

#endif // PROJECTMANAGER_H
