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

#include <QList>
#include <QMatrix4x4>
#include <QSharedPointer>
#include <QString>
#include <QStringList>

#include <QColor>

class SPV;
class SVObject;
class ProjectListener;
class SurfaceUploads;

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
 * What kind of files the model was opened from.
 *
 **/
struct ProjectFileState
{
    bool isSP2 = false;                  /// Opened from an .sp2 file (a list of SPV files): Save Changes is off
    bool sp2Lock = false;                /// While an .sp2 file's pieces are read: the mouse does not move objects
    bool containsPresurfaced = false;    /// A piece holds surfaces stored in the file
    bool containsNonPresurfaced = false; /// A piece holds slices to surface
    bool isVaxmlMode = false;            /// Opened from a VAXML file or a finalised SPVF: the surfaces are all there is
    QString stlHash;                     /// What the VAXML reader worked out over the STL files it read
    QString fileName;                    /// The file open (while saving a finalised file, briefly the file written)
    QString currentFile;                 /// The SPV file being processed at the moment (never set today)
    bool isFileDirty = false;            /// Changed since opened or saved: closing asks about saving
    bool isFileLoaded = false;           /// An object has been drawn
};

/**
 *
 * The model's size and where it sits: the scale between scene units, model
 * units and millimetres, and the box around every object.
 *
 **/
struct ProjectGeometry
{
    float globalRescale = 0.0f; /// Scene units per model unit (VAXML fits the model to the view)
    float mmPerUnit = 0.0f;     /// Millimetres per model unit
    float minX = 0.0f;          /// The box around the objects, as the VAXML reader works it out
    float maxX = 0.0f;
    float minY = 0.0f;
    float maxY = 0.0f;
    float minZ = 0.0f;
    float maxZ = 0.0f;
    bool isFirstObject = false; /// While the box is worked out: the object is the first, so it starts the box
    QMatrix4x4 globalMatrix;    /// Fits the model to the view (the VAXML reader centres it and scales it by globalRescale); identity otherwise
};

/**
 *
 * How many triangles the surfaces hold, for the status bar.
 *
 **/
struct ProjectTriangleCounts
{
    qint64 totalTriangles = 0; /// Added by the marching cubes each time an object is surfaced (never taken off)
    int modelKTr = 0;          /// In every object's current surface (in triangles, despite the name)
};

/**
 *
 * How a light casts shadows. Saved in SPV files as an int.
 *
 **/
enum ShadowMode { None = 0, Hard = 1, Soft = 2};

/**
 *
 * How the model is shown, as the SPV file saves it with the model: the
 * background and scale grid colours, the grid switches, the scale ball and
 * the lighting.
 * MainWindow's constructor sets the colours and the ball's matrix; opening a
 * file that holds them sets them again.
 *
 **/
struct ProjectViewSettings
{
    bool showScaleGrid = false;       /// The scale grid is drawn
    bool showMinorGridValues = false; /// The minor grid lines are labelled
    bool showMinorGridLines = true;   /// The minor grid lines are drawn
    int colorBackgroundRed = 0;       /// Background colour
    int colorBackgroundGreen = 0;
    int colorBackgroundBlue = 0;
    int colorGridRed = 0;             /// Major grid line colour
    int colorGridGreen = 0;
    int colorGridBlue = 0;
    int colorGridMinorRed = 0;        /// Minor grid line colour
    int colorGridMinorGreen = 0;
    int colorGridMinorBlue = 0;
    bool showScaleBall = false;       /// The scale ball is shown (View menu)
    float scaleBallScale = 0.0f;      /// Size of the scale ball
    float scaleMatrix[16] = {};       /// Where the scale ball sits
    int scaleBallColour[3] = {};      /// Colour of the scale ball

    int mainLightXYAngle = 120;                          /// Main light: angle around the view, height, power, colour, shadows
    int mainLightZPos = -20;
    int mainLightPower = 5;
    QColor mainLightColour = Qt::white;
    ShadowMode mainLightShadows = ShadowMode::Soft;
    bool secondaryLightActive = true;                    /// Secondary light: on, angle, height, power, colour, shadows
    int secondaryLightXYAngle = 260;
    int secondaryLightZPos = -10;
    int secondaryLightPower = 4;
    QColor secondaryLightColour = Qt::white;
    ShadowMode secondaryLightShadows = ShadowMode::None;
    bool headlightActive = false;                        /// Headlight: on, power, colour; it casts no shadows
    int headlightPower = 3;
    QColor headlightColour = Qt::white;
    ShadowMode headlightShadows = ShadowMode::None;
};

/**
 *
 * Switches from the menus that change how the model is surfaced, kept in
 * memory and exported. Save Memory and Quadric Fidelity Reduction are saved in
 * the SPV file; Auto Resurface and Export Hidden Objects are not (yet). The
 * menus show these values: MainWindow writes them when a tick changes and sets
 * the ticks after a file is read (MainWindow::showProjectSwitchesInMenus()).
 *
 **/
struct ProjectOptions
{
    bool autoResurface = false;            /// A change to an object's settings resurfaces it at once
    bool saveMemory = false;               /// Objects keep only their compressed surfaces
    bool quadricFidelityReduction = false; /// Fidelity reduction uses quadric decimation
    bool exportHiddenObjects = true;       /// Exports and finalised files include hidden objects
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
    ProjectFileState &fileState();
    const ProjectFileState &fileState() const;
    ProjectGeometry &geometry();
    const ProjectGeometry &geometry() const;
    ProjectTriangleCounts &triangleCounts();
    const ProjectTriangleCounts &triangleCounts() const;
    ProjectViewSettings &viewSettings();
    const ProjectViewSettings &viewSettings() const;
    ProjectOptions &options();
    const ProjectOptions &options() const;

    /// The pieces of the model: one SPV for each file it was made from (a placeholder for VAXML and SPVF).
    /// Not owned: MainWindow::KillSPV() deletes a piece it removes, and the project deletes none (see the plan, stage 4)
    QList<SPV *> &spvs();
    const QList<SPV *> &spvs() const;

    /// Every object and group of every piece, in the order the object tree shows them.
    /// Not owned, as spvs(): KillSPV() and the commands that remove objects delete them
    QList<SVObject *> &objects();
    const QList<SVObject *> &objects() const;
    int newObjectId();
    SurfaceUploads *surfaceUploads() const;
    ProjectListener &listener() const;
    void setListener(ProjectListener *listener);
    void setSurfaceUploads(SurfaceUploads *uploads);

private:
    ProjectInformation m_information;
    ProjectFileState m_fileState;
    ProjectGeometry m_geometry;
    ProjectTriangleCounts m_triangleCounts;
    ProjectViewSettings m_viewSettings;
    ProjectOptions m_options;
    QList<SPV *> m_spvs;
    QList<SVObject *> m_objects;
    int m_nextObjectId = 1; /// Object ids are never reused in a project
    ProjectListener *m_listener = nullptr; /// The window, told about the model code's work (not owned); none in the unit tests
    SurfaceUploads *m_surfaceUploads = nullptr; /// The view objects send their surfaces to (not owned); none in the unit tests
};

typedef QSharedPointer<Project> ProjectPtr;

#endif // PROJECT_H
