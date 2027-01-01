/**
 * @file
 * Header: The model SPIERSview has open: Project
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

#ifndef PROJECT_H
#define PROJECT_H

#include <QSharedPointer>
#include <QStringList>

/**
 *
 * The information fields of a model (the Info panel), saved in SPV files and
 * read from VAXML files. Classification names and ranks go in pairs.
 *
 **/
struct ProjectInformation
{
    QStringList titles;              /// At most one (the Info panel refuses a second)
    QStringList comments;
    QStringList references;
    QStringList authors;
    QStringList specimens;
    QStringList provenances;
    QStringList classificationNames;
    QStringList classificationRanks;
};

/**
 *
 * Everything about the model SPIERSview has open: the pieces (SPV files) and
 * their objects, the file, and what the SPV file saves with the model. Being
 * filled from the old globals a group at a time (see
 * .claude/rules/spiersview-refactor-plan.md).
 *
 * GUI thread only: SPIERSview's pool work (surfacing, mesh filters) is waited
 * for by the GUI thread and takes its data as parameters, so there are no locks.
 * ProjectManager holds the open project; GUI code takes it once per function
 * with requireProject().
 *
 **/
class Project
{
public:
    Project();
    ~Project();

    Project(const Project &) = delete;
    Project &operator=(const Project &) = delete;

    ProjectInformation &information();
    const ProjectInformation &information() const;

private:
    ProjectInformation m_information;
};

typedef QSharedPointer<Project> ProjectPtr;

#endif // PROJECT_H
