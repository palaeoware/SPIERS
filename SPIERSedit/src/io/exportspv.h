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
 * Run() is the optimised single-pass export path. RunLegacy() preserves the
 * original object-per-pass path (accessible via the "Use Old Exporting Code"
 * menu option). MeasureVols() counts voxels without writing output.
 *
 * Optimisations in Run() vs the original ExportSPV_2:
 *  - Per-object pixel processing is parallelised with QtConcurrent::blockingMap
 *    after each slice load (the grey arrays and masks are read-only during that phase).
 *  - Per-object post-processing (resample, pad, grid, compress) is likewise
 *    parallelised across objects.
 *  - The zflag (empty-slice) check is folded into the grid-building loop,
 *    eliminating a redundant full-grid scan.
 *
 * It shows its progress, asks for the file name and learns whether to stop
 * through @p progress (ExportSPVDialog in the GUI).
 */
class ExportSPV
{
public:
    explicit ExportSPV(ExportProgress &progress);

    void Run(Project &project, int flag);        ///< Current optimised export path
    void RunLegacy(Project &project, int flag);  ///< Original export path (kept for comparison)
    void MeasureVols(Project &project);        ///< Count voxels without writing output

private:
    ExportProgress &m_progress; /// Shows progress; asked whether the user wants the export stopped (which then deletes its file)

    // Object-tree helpers
    bool AmIMerged(Project &project, int n);
    void StupidBodgyFunction(Project &project, QList<int> *tt, int parent);
    bool DoIHaveChildren(Project &project, int parent);
    void MakeMergeObject(Project &project, int *fullOutArrayCount, QByteArray *fullOutArray,
                         QVector<double> *trigArray, int *trigCount,
                         int parent, long long int asize, int filesused,
                         int awidth, int aheight, QDataStream *out,
                         QList<double> *stretches);
    void MakeMergeObject_2(Project &project, int parent, OutputObject *target);
    void DoOutputRecursive(Project &project, QList<int> *translationtable, int *nexttransentry,
                           QList<int> *translationtable2, int *nexttransentry2,
                           int parent, long long int asize, int filesused,
                           int awidth, int aheight, QDataStream *out,
                           QList<double> *stretches);
    void GetOutputList(Project &project, QList<OutputObject *> *outlist,
                       QList<int> *translationtable, int *nexttransentry,
                       QList<int> *translationtable2, int *nexttransentry2,
                       int parent);

    // Export helpers
    void WriteSPVData(int count, QByteArray data, QVector<double> *trigArray,
                      int trigCount, QDataStream *out);
    QByteArray ExpandGrid(QByteArray *grid, int awidth, int aheight);
    void ReverseStretches(QList<double> *stretches, int Sstart, int Sstop);

    QString countMessage;
    int count;
};

#endif // EXPORTSPV_H
