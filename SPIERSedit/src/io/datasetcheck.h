/**
 * @file
 * Header: Checking a project's files once: mask numbers, file sizes, segment and source images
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

#ifndef DATASETCHECK_H
#define DATASETCHECK_H

#include "project/project.h"

#include <QList>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>

class WorkProgress;

/**
 *
 * The dataset check: a one-off look through every file of a project for
 * problems the editor only meets one slice at a time, or not at all:
 *
 * - mask numbers the project lacks in its masks files (masks files copied in
 *   from another project, a .spe put back from an older copy, a crash between
 *   writing a slice and saving the .spe). Reading a slice takes them as
 *   mask 0 (clampMaskNumbers() in maskfiles.cpp);
 * - masks and locks files that are not the slice's size or cannot be
 *   decompressed (copied from a project of another size, damage). The editor
 *   indexes them by the slice's size;
 * - segment images that are not the slice's size or one byte a pixel, or
 *   cannot be read;
 * - source images that are missing, damaged, of another size or format. The
 *   editor asks about each when it meets it (Retry, or a black stand-in);
 *   the check lists them all at once, with no fix.
 *
 * Opening a project asks first if a check is due (dueDatasetChecks()): never
 * run, run in an older version (a newer version looks for more) or left
 * problems. What ran is saved in the .spe (Project::healthChecks()) and shown
 * in the Info panel. File > Check dataset files runs every check on the open
 * project. The work reads files only, no project: opening checks the new
 * project before the one open closes. It runs on up to DATASET_CHECK_THREADS
 * pool threads; the calling (GUI) thread shows progress.
 *
 **/

/// Most threads reading files for the check: more only compete for memory (measured 2026-12-31)
constexpr int DATASET_CHECK_THREADS = 8;

/**
 *
 * One check this build runs: its name (saved in the .spe: never change
 * it), its version (raise it when the check looks for more, so projects
 * checked before are checked again) and its title for people.
 *
 **/
struct DatasetCheckInfo
{
    QString name;
    int version = 0;
    QString title;
};

/// Mask numbers the project lacks in its masks files
#define DATASET_CHECK_MASK_NUMBERS "maskNumbers"
/// Masks and locks files the slice's size and readable
#define DATASET_CHECK_WORKING_FILE_SIZES "workingFileSizes"
/// Segment images the slice's size, one byte a pixel and readable
#define DATASET_CHECK_SEGMENT_IMAGES "segmentImages"
/// Source images present, readable, of the project's size and a usable format
#define DATASET_CHECK_SOURCE_IMAGES "sourceImages"

/// Every check this build runs, in the order they are shown
const QList<DatasetCheckInfo> &datasetChecks();

/// The names of the checks due on a project that has run @p done: never run, run in an older version, or problems left
QStringList dueDatasetChecks(const QList<ProjectHealthCheck> &done);

/// Why each of @p due is due, a line each, for people ("never run", "updated since it ran", "found problems that were left")
QStringList dueDatasetCheckReasons(const QList<ProjectHealthCheck> &done, const QStringList &due);

/// The title of the check @p name (the name itself if this build does not know it)
QString datasetCheckTitle(const QString &name);

/**
 *
 * @p done with each check in @p passed set to its current version, whether
 * it passed and the time now (UTC); other checks are kept as they are.
 *
 **/
QList<ProjectHealthCheck> withChecksRecorded(const QList<ProjectHealthCheck> &done, const QMap<QString, bool> &passed);

/**
 *
 * The files to check and what they should be, without a project.
 *
 **/
struct DatasetFiles
{
    QStringList sourceFiles;  /// Full path of every source slice (the project's fullFiles)
    QString workingFolder;    /// The working folder's name beside them (the project's settings file name)
    int segmentCount = 0;     /// Segments the project has
    int maskCount = 0;        /// Masks the project has (numbers 0 to maskCount - 1)
    QSize sourceSize;         /// Size of a source image (cwidth x cheight)
    QSize sliceSize;          /// Size of a working slice (fwidth x fheight)
};

/// The working folder of @p files (beside the first source image); empty if there are none
QString datasetWorkingFolderPath(const DatasetFiles &files);

/**
 *
 * What to check in @p project: its working slices' files. The sizes come
 * from the project once it has started (start() sets them from the first
 * image), else from the first source image's header, as start() would.
 *
 **/
DatasetFiles datasetFilesOf(const Project &project);

/**
 *
 * Where a mask number the project lacks appears.
 *
 **/
struct UnknownMaskNumber
{
    int slices = 0;     /// Masks files holding it
    qint64 pixels = 0;  /// Pixels holding it, over every file
};

/**
 *
 * A file the check found wrong, and what is wrong with it.
 *
 **/
struct DatasetProblem
{
    QString file;
    QString what;
};

/**
 *
 * What checkDatasetFiles() found.
 *
 **/
struct DatasetCheckResult
{
    QStringList checksRun;                          /// The checks that ran
    int slices = 0;                                 /// Source slices looked at
    QMap<int, UnknownMaskNumber> unknownMaskNumbers; /// Each mask number the project lacks, lowest first
    QStringList filesWithUnknownMasks;              /// The masks files holding any of them
    QList<DatasetProblem> workingFileProblems;      /// Masks and locks files of the wrong size or unreadable
    QList<DatasetProblem> segmentImageProblems;     /// Segment images of the wrong size or format, or unreadable
    QList<DatasetProblem> sourceImageProblems;      /// Source images missing, unreadable, of the wrong size or format

    /// Whether anything was found
    bool anyProblem() const;
};

/**
 *
 * Runs the checks @p checks (names from datasetChecks()) over @p files, on
 * pool threads, showing progress through @p progress (cancellable). Returns
 * false if the user stopped it; @p result is then incomplete. Checking mask
 * numbers also reports masks files it cannot read whole, with the working
 * file problems.
 *
 **/
bool checkDatasetFiles(const DatasetFiles &files, const QStringList &checks, WorkProgress &progress, DatasetCheckResult &result);

/**
 *
 * What the user chose to do about what a check found (DatasetCheckDialog),
 * to apply once the project is open (applyDatasetFix()).
 *
 **/
struct DatasetFix
{
    QMap<QString, bool> passed;   /// Each check that ran, and whether it passes once the fix is applied
    QMap<int, int> mapping;       /// Each unknown mask number and the number it becomes; empty: none renumbered
    QStringList newMaskNames;     /// The masks to add, in number order, from the project's mask count on
    QStringList maskFiles;        /// The masks files to renumber
    qsizetype pixelCount = 0;     /// Pixels of a slice (bytes of an uncompressed masks file)
    QStringList workingFilesAside; /// Masks and locks files to set aside
    QStringList segmentFilesAside; /// Segment images to set aside

    /// Whether anything is to change on disk
    bool changesFiles() const;
};

/**
 *
 * Applies @p fix to @p project: sets files aside (renamed to name.damaged,
 * so they read as blank, and can be looked at later), renumbers the masks
 * files (at the project's file compression), adds the new masks, empties
 * the slice cache and records the checks
 * in the project. A file that cannot be renamed or rewritten is listed in
 * @p failed, and its check is recorded as not passed (it runs again at the
 * next opening).
 *
 **/
void applyDatasetFix(Project &project, const DatasetFix &fix, WorkProgress &progress, QStringList *failed);

/**
 *
 * Rewrites each of @p paths with every mask number that is a key of
 * @p mapping replaced by its value; other numbers stay. Each file is written
 * whole or not at all, compressed at @p fileLevel (0: as it is). Not
 * cancellable: stopping part way would leave some files renumbered and the
 * .spe not. Files that could not be read or written are listed in @p failed.
 *
 **/
void renumberMasksFiles(const QStringList &paths, qsizetype pixelCount, const QMap<int, int> &mapping, int fileLevel, WorkProgress &progress,
                        QStringList *failed);

/// A rough time for @p checks on @p files on a local disk, for people ("about 20 seconds")
QString datasetCheckTimeEstimate(const DatasetFiles &files, const QStringList &checks);

/// How the masks and locks files are decompressed in this build: "zlib (system)", "zlib (Qt)" or "qUncompress"
QString datasetCheckDecompressor();

#endif // DATASETCHECK_H
