/**
 * @file
 * Header: ExportSPV
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef EXPORTSPV_H
#define EXPORTSPV_H

#include <QList>
#include <QVector>
#include <QDataStream>

class ExportProgress;
class OutputObject;
class Project;

/**
 * @brief Handles all SPIERSview export operations.
 *
 * run() is the optimised single-pass export path. runLegacy() preserves the
 * original object-per-pass path (accessible via the "Use Old Exporting Code"
 * menu option). measureVols() counts voxels without writing output.
 *
 * run() loads each slice once and works out all objects from it in parallel
 * (SliceComposer); an object's slices are kept, so the next export works out
 * only the slices changed since.
 *
 * It shows its progress, asks for the file name and learns whether to stop
 * through @p progress (ExportSPVDialog in the GUI).
 */
class ExportSPV
{
public:
    explicit ExportSPV(ExportProgress &progress);

    /// Current export path, to a file the user picks; with @p flag 1 SPIERSview then opens it
    void run(Project &project, int flag);
    /// Exports to @p outputfile. False if nothing was written (nothing to export, stopped, or a failure the user was told of).
    bool writeTo(Project &project, const QString &outputfile, bool savesProject);
    void runLegacy(Project &project, int flag);  ///< Original export path (kept for comparison)
    void measureVols(Project &project);        ///< Count voxels without writing output

private:
    ExportProgress &m_progress; /// Shows progress; asked whether the user wants the export stopped (which then deletes its file)

    // Object-tree helpers
    bool amIMerged(Project &project, int n);
    void collectVisibleObjectsInListOrder(Project &project, QList<int> *tt, int parent);
    bool doIHaveChildren(Project &project, int parent);
    void makeMergeObject(Project &project, int *fullOutArrayCount, QByteArray *fullOutArray,
                         QVector<double> *trigArray, int *trigCount,
                         int parent, long long int asize, int filesused,
                         int awidth, int aheight, QDataStream *out,
                         QList<double> *stretches);
    void doOutputRecursive(Project &project, QList<int> *translationtable, int *nexttransentry,
                           QList<int> *translationtable2, int *nexttransentry2,
                           int parent, long long int asize, int filesused,
                           int awidth, int aheight, QDataStream *out,
                           QList<double> *stretches);

    // Export helpers
    void writeSPVData(int count, QByteArray data, QVector<double> *trigArray,
                      int trigCount, QDataStream *out);
    void reverseStretches(QList<double> *stretches, int firstSlice, int lastSlice);

    QString countMessage;
    int count;
};

#endif // EXPORTSPV_H
