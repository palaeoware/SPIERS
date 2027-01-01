/**
 * @file
 * Header: SPIERSview characterisation tests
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

#ifndef TST_VIEWCORE_H
#define TST_VIEWCORE_H

#include <QObject>
#include <QString>
#include <QStringList>

/**
 *
 * Each row runs one scenario (viewscenarios.h) in a fresh SPIERSview process on
 * a copy of a file from tests/data, and compares what it printed with
 * golden/<row>.txt. A row that saves a file then opens what it saved in a
 * second process, and the golden file holds both.
 *
 * Environment: SPIERS_UPDATE_GOLDEN=1 rewrites the golden files (only on
 * known-good code); SPIERS_TEST_KEEP_FILES=1 keeps the work folders.
 *
 **/
class TestViewCore : public QObject
{
    Q_OBJECT

private slots:
    void scenario_data();
    void scenario();

private:
    /// Runs scenario @p name on @p file (and @p second) in a child process; false with the reason in @p lines on failure
    bool runChild(const QString &name, const QString &file, const QString &second, const QString &work, QStringList *lines);
};

#endif // TST_VIEWCORE_H
