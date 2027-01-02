/**
 * @file
 * Header: SPV Reader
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

#ifndef SPVREADER_H
#define SPVREADER_H

#include <QString>

#include <functional>
#include <QProgressBar>
#include <QLabel>

class CompressedSlice;
class Project;
class WorkProgress;
class QDataStream;
class SPV;
class SVObject;

/**
 * @brief The SPVReader class
 */
class SPVReader
{
public:
    SPVReader(Project &project, WorkProgress &progress);
    bool processFile(QString filename);
    int processFileReplacement(QString filename, int spvIndex);

    /// Called with the piece being read from an export of SPIERSedit, once its objects are there and before they are surfaced
    std::function<void(SPV *)> objectsMade;

private:
    Project &m_project;
    WorkProgress &m_progress; /// Where the work shows its progress
    bool m_isOpeningPart; /// The file is cut short and the user chose to open what is there
    int replaceIndex;
    QString currentFilename;

    void fixKeyCodeData();
    bool internalProcessFile(QString filename);
    bool isOpeningPartAccepted(const QString &filename, const QString &problem, bool canOpenPart);
    CompressedSlice *readSlice(QDataStream &in, SVObject *object);
    void fileReadFailed(QString filename, bool write, int n);
    void sp2IsEmpty(const QString &filename);
    bool processSPV(QString filename, float *passedMatrix);
    void version5Below(QString filename, float *passedMatrix);
    void version6Plus(QString filename);
};

#endif // SPVREADER_H
