/**
 * @file
 * Header: What the SPIERSview tests do in the viewer, one scenario a process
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

#ifndef VIEWSCENARIOS_H
#define VIEWSCENARIOS_H

#include <QString>
#include <QStringList>

/**
 *
 * A scenario opens one file in a real SPIERSview MainWindow (with a real OpenGL
 * context: the object code draws as it goes), does something through the same
 * slots the menus run, with dialogs answered by ViewDialogResponder, and
 * returns lines of text to compare with a golden file.
 *
 * SPIERSview opens one file a run and keeps it in globals, so every scenario
 * runs in a process of its own (tst_viewcore --scenario ...), started by the
 * tests in tst_viewcore.cpp. Files written go into the work folder.
 *
 **/
struct ScenarioRun
{
    QString name;   /// The scenario
    QString file;   /// The file to open (already copied into the work folder)
    QString second; /// A second file, for the scenarios that import one
    QString work;   /// Work folder: files written go here
};

/// Names of every scenario
QStringList scenarioNames();

/// Runs @p run in this process; false with a reason in @p lines if it could not be run
bool runScenario(const ScenarioRun &run, QStringList *lines);

/// Sets up what SPIERSview's main() sets up before QApplication exists (surface format, attributes)
void prepareViewerEnvironment();

/// Sets up what SPIERSview's main() sets up once QApplication exists (style), and the dialog responder
void prepareViewerApplication();

#endif // VIEWSCENARIOS_H
