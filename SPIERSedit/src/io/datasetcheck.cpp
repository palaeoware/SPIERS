/**
 * @file
 * Source: Checking a project's files once: mask numbers, file sizes, segment and source images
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

#include "app/appsettings.h"
#include "app/failurereport.h"
#include "app/workprogress.h"
#include "io/datasetcheck.h"
#include "io/slices/slicefiles.h"
#include "io/slices/workingfilepaths.h"
#include "project/mask.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QImageReader>
#include <QLocale>
#include <QSaveFile>
#include <QThread>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentMap>

#include <array>
#include <functional>

// zlib, to decompress a file in pieces: a separate zlib if the build found one, else Qt's own (spierseditsources.pri)
#if defined(SPIERS_ZLIB_SYSTEM)
#include <zlib.h>
#define SPIERS_HAVE_ZLIB
#elif defined(SPIERS_ZLIB_QT)
#include <QtZlib/zlib.h>
#define SPIERS_HAVE_ZLIB
#endif

namespace {

/// Bytes decompressed and checked at a time: small enough to stay in the processor's cache
constexpr qsizetype PIECE_BYTES = 256 * 1024;

/// Bytes a second the check reads on a local disk with DATASET_CHECK_THREADS threads, for the estimate (measured 2026-12-31)
#ifdef SPIERS_HAVE_ZLIB
constexpr double CHECK_BYTES_PER_SECOND = 7.0e9;
#else
constexpr double CHECK_BYTES_PER_SECOND = 2.5e9;
#endif

/// Seconds an image header takes to read, for the estimate
constexpr double HEADER_SECONDS = 0.0002;

/**
 *
 * What a masks or locks file holds.
 *
 **/
enum class ByteFileState
{
    Missing,    /// No file, or an empty one: it reads as blank
    Fits,       /// The slice's size
    Unreadable, /// Cannot be opened, or decompressed
    WrongSize   /// Decompresses to another size
};

/**
 *
 * What one masks or locks file holds, and for masks, the numbers at or
 * above the mask count.
 *
 **/
struct ByteFileScan
{
    ByteFileState state = ByteFileState::Missing;
    qint64 bytes = 0;                  /// Bytes it holds once decompressed
    bool anyUnknown = false;           /// It holds a number the project lacks
    std::array<qint64, 256> counts{};  /// Pixels of each number the project lacks
};

/**
 *
 * What one source slice's files hold (the work of one pool task).
 *
 **/
struct SliceScan
{
    ByteFileScan masks;
    ByteFileScan locks;
    QList<DatasetProblem> segmentProblems;
    QList<DatasetProblem> sourceProblems;
};

/**
 *
 * The paths and what they should be, worked out once for every slice.
 *
 **/
struct ScanPlan
{
    DatasetFiles files;
    bool masks = false;     /// Read the masks files
    bool numbers = false;   /// Count the mask numbers
    bool locks = false;     /// Read the locks files
    bool segments = false;  /// Check the segment images' headers
    bool sources = false;   /// Check the source images' headers
};

/// Adds the pixels of @p data (@p size bytes) numbered @p maskCount or above to @p scan
void countUnknownNumbers(const uchar *data, qsizetype size, int maskCount, ByteFileScan &scan)
{
    uchar highest = 0;
    for (qsizetype i = 0; i < size; i++)
    {
        highest = qMax(highest, data[i]); // a plain loop the compiler vectorises: nearly every piece stops here
    }
    if (highest < maskCount)
    {
        return;
    }
    scan.anyUnknown = true;
    for (qsizetype i = 0; i < size; i++)
    {
        if (data[i] >= maskCount)
        {
            scan.counts[data[i]]++;
        }
    }
}

/// Calls @p piece for each piece of @p data
void forEachPiece(const QByteArray &data, const std::function<void(const uchar *, qsizetype)> &piece)
{
    const uchar *bytes = reinterpret_cast<const uchar *>(data.constData());
    for (qsizetype start = 0; start < data.size(); start += PIECE_BYTES)
    {
        piece(bytes + start, qMin(PIECE_BYTES, data.size() - start));
    }
}

/**
 *
 * Decompresses @p stored (qCompress() format: a 4-byte length, then a zlib
 * stream) a piece at a time, calling @p piece for each. Returns false if it
 * is not a whole, valid stream.
 *
 **/
bool decompressInPieces(const QByteArray &stored, const std::function<void(const uchar *, qsizetype)> &piece)
{
#ifdef SPIERS_HAVE_ZLIB
    if (stored.size() <= 4)
    {
        return false;
    }
    z_stream stream{};
    if (inflateInit(&stream) != Z_OK)
    {
        return false;
    }
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(stored.constData()) + 4);
    stream.avail_in = static_cast<uInt>(stored.size() - 4);
    QByteArray buffer(PIECE_BYTES, Qt::Uninitialized);
    int status = Z_OK;
    while (status == Z_OK)
    {
        stream.next_out = reinterpret_cast<Bytef *>(buffer.data());
        stream.avail_out = static_cast<uInt>(PIECE_BYTES);
        status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END)
        {
            break;
        }
        const qsizetype produced = PIECE_BYTES - stream.avail_out;
        piece(reinterpret_cast<const uchar *>(buffer.constData()), produced);
        if (status == Z_OK && stream.avail_in == 0 && produced == 0)
        {
            status = Z_DATA_ERROR; // the stream ends early
        }
    }
    inflateEnd(&stream);
    return status == Z_STREAM_END;
#else
    if (stored.size() <= 4)
    {
        return false;
    }
    const QByteArray data = qUncompress(stored);
    if (data.isEmpty())
    {
        return false;
    }
    forEachPiece(data, piece);
    return true;
#endif
}

/**
 *
 * Reads the masks or locks file @p path as the slice loader does: stored as
 * it is if it holds @p expected bytes, decompressed otherwise. With
 * @p maskCount 0 or more, counts the numbers at or above it.
 *
 **/
ByteFileScan scanByteFile(const QString &path, qsizetype expected, int maskCount)
{
    ByteFileScan scan;
    QFile file(path);
    if (!file.exists() || file.size() == 0)
    {
        return scan;
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        scan.state = ByteFileState::Unreadable;
        return scan;
    }
    const QByteArray stored = file.readAll();
    const auto piece = [maskCount, &scan](const uchar *data, qsizetype size)
    {
        scan.bytes += size;
        if (maskCount >= 0)
        {
            countUnknownNumbers(data, size, maskCount, scan);
        }
    };
    if (stored.size() == expected)
    {
        forEachPiece(stored, piece);
        scan.state = ByteFileState::Fits;
        return scan;
    }
    if (!decompressInPieces(stored, piece))
    {
        scan.state = ByteFileState::Unreadable;
    }
    else
    {
        scan.state = scan.bytes == expected ? ByteFileState::Fits : ByteFileState::WrongSize;
    }
    if (scan.state != ByteFileState::Fits)
    {
        scan.anyUnknown = false; // numbers in a file that is not whole are not counted: it is set aside or left
        scan.counts.fill(0);
    }
    return scan;
}

/// What is wrong with the masks or locks file @p scan of @p expected bytes, for people; empty if nothing
QString byteFileProblem(const ByteFileScan &scan, qsizetype expected)
{
    const QLocale locale;
    switch (scan.state)
    {
    case ByteFileState::Missing:
    case ByteFileState::Fits:
        return QString();
    case ByteFileState::Unreadable:
        return QStringLiteral("cannot be read or decompressed");
    case ByteFileState::WrongSize:
        return QStringLiteral("holds %1 bytes; a slice needs %2").arg(locale.toString(scan.bytes), locale.toString(static_cast<qint64>(expected)));
    }
    return QString();
}

/// What is wrong with the segment image @p stem (.bmp, else .png, as the loader picks) of a slice of @p sliceSize; empty if nothing or no file
DatasetProblem segmentImageProblem(const QString &stem, const QSize &sliceSize)
{
    DatasetProblem problem;
    const QString bmp = stem + QStringLiteral(".bmp");
    const QString png = stem + QStringLiteral(".png");
    const QString path = QFile::exists(bmp) ? bmp : (QFile::exists(png) ? png : QString());
    if (path.isEmpty())
    {
        return problem; // no file: an empty segment
    }
    QImageReader reader(path);
    if (!reader.canRead())
    {
        problem.what = QStringLiteral("cannot be read, or is not an image");
    }
    else if (reader.size().isValid() && reader.size() != sliceSize)
    {
        problem.what = QStringLiteral("is %1 x %2 pixels; a slice is %3 x %4")
                       .arg(reader.size().width()).arg(reader.size().height()).arg(sliceSize.width()).arg(sliceSize.height());
    }
    else if (reader.imageFormat() != QImage::Format_Invalid && reader.imageFormat() != QImage::Format_Indexed8
             && reader.imageFormat() != QImage::Format_Grayscale8)
    {
        problem.what = QStringLiteral("is not a greyscale image of one byte a pixel");
    }
    if (!problem.what.isEmpty())
    {
        problem.file = path;
    }
    return problem;
}

/**
 *
 * What is wrong with the source image @p path, as the slice loader would
 * find it (sourceimagefiles.cpp), read from its header only: a format is
 * judged only where the header says it. Empty if nothing.
 *
 **/
QString sourceImageProblem(const QString &path, const QSize &sourceSize)
{
    if (!QFile::exists(path))
    {
        return QStringLiteral("is missing");
    }
    QImageReader reader(path);
    if (!reader.canRead())
    {
        return QStringLiteral("cannot be read, or is not an image");
    }
    if (reader.size().isValid() && sourceSize.isValid() && reader.size() != sourceSize)
    {
        return QStringLiteral("is %1 x %2 pixels; the project's are %3 x %4")
               .arg(reader.size().width()).arg(reader.size().height()).arg(sourceSize.width()).arg(sourceSize.height());
    }
    const QImage::Format format = reader.imageFormat();
    if (format != QImage::Format_Invalid && format != QImage::Format_RGB32 && format != QImage::Format_ARGB32
            && format != QImage::Format_Indexed8 && format != QImage::Format_Grayscale8)
    {
        return QStringLiteral("is not in a format SPIERSedit reads (8-bit greyscale or indexed, or 32-bit colour)");
    }
    return QString();
}

/// Checks the files of source slice @p sourceFile as @p plan says; runs on a pool thread
SliceScan scanSlice(const ScanPlan &plan, const QString &sourceFile)
{
    SliceScan scan;
    const qsizetype pixels = static_cast<qsizetype>(plan.files.sliceSize.width()) * plan.files.sliceSize.height();
    if (plan.masks)
    {
        scan.masks = scanByteFile(masksFilePath(sourceFile, plan.files.workingFolder), pixels, plan.numbers ? plan.files.maskCount : -1);
    }
    if (plan.locks)
    {
        scan.locks = scanByteFile(locksFilePath(sourceFile, plan.files.workingFolder), 2 * pixels, -1);
    }
    if (plan.segments)
    {
        for (int segment = 0; segment < plan.files.segmentCount; segment++)
        {
            const DatasetProblem problem = segmentImageProblem(segmentFileStem(sourceFile, plan.files.workingFolder, segment), plan.files.sliceSize);
            if (!problem.file.isEmpty())
            {
                scan.segmentProblems.append(problem);
            }
        }
    }
    if (plan.sources)
    {
        const QString problem = sourceImageProblem(sourceFile, plan.files.sourceSize);
        if (!problem.isEmpty())
        {
            scan.sourceProblems.append({sourceFile, problem});
        }
    }
    return scan;
}

/**
 *
 * A masks file renumbered, ready to write.
 *
 **/
struct RenumberedFile
{
    bool changed = false;  /// It held a number to replace
    bool readable = true;  /// It could be read (and decompressed)
    QByteArray contents;   /// What to write
};

/// Reads @p path, replaces its numbers through @p table and stores the result at @p fileLevel; runs on a pool thread
RenumberedFile renumberFile(const QString &path, qsizetype pixelCount, const std::array<uchar, 256> &table, int fileLevel)
{
    RenumberedFile renumbered;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        renumbered.readable = false;
        return renumbered;
    }
    const QByteArray stored = file.readAll();
    QByteArray data = stored.size() == pixelCount ? stored : qUncompress(stored);
    if (data.size() != pixelCount)
    {
        renumbered.readable = false;
        return renumbered;
    }
    uchar *bytes = reinterpret_cast<uchar *>(data.data());
    for (qsizetype i = 0; i < data.size(); i++)
    {
        const uchar replaced = table[bytes[i]];
        renumbered.changed = renumbered.changed || replaced != bytes[i];
        bytes[i] = replaced;
    }
    renumbered.contents = fileLevel > 0 ? qCompress(data, fileLevel) : data;
    return renumbered;
}

/// Writes @p contents to @p path whole or not at all, asking while it fails; whether it was written
bool writeWholeFile(const QString &path, const QByteArray &contents)
{
    for (;;)
    {
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size() && file.commit())
        {
            return true;
        }
        const QString message = QStringLiteral("Could not write the masks file %1. Check the disk has space and the file is not read-only. "
                                               "If you stop trying, this file keeps its old mask numbers.").arg(path);
        if (reportWriteFailure(message, false) != WriteFailureChoice::RetryNow)
        {
            return false;
        }
    }
}

/// Renames @p path to path.damaged (path.damaged2 and so on if that is taken); whether it was renamed
bool setFileAside(const QString &path)
{
    QString aside = path + QStringLiteral(".damaged");
    for (int n = 2; QFile::exists(aside); n++)
    {
        aside = path + QStringLiteral(".damaged") + QString::number(n);
    }
    return QFile::rename(path, aside);
}

/// The threads for the check and the rewrite
int workerThreads()
{
    return qBound(1, QThread::idealThreadCount(), DATASET_CHECK_THREADS);
}

}

const QList<DatasetCheckInfo> &datasetChecks()
{
    static const QList<DatasetCheckInfo> checks =
    {
        {QStringLiteral(DATASET_CHECK_MASK_NUMBERS), 1, QStringLiteral("Mask numbers the project does not have")},
        {QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES), 1, QStringLiteral("Masks and locks files the right size")},
        {QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES), 1, QStringLiteral("Segment images the right size and format")},
        {QStringLiteral(DATASET_CHECK_SOURCE_IMAGES), 1, QStringLiteral("Source images present and readable")},
    };
    return checks;
}

QStringList dueDatasetChecks(const QList<ProjectHealthCheck> &done)
{
    QStringList due;
    for (const DatasetCheckInfo &check : datasetChecks())
    {
        bool passedCurrent = false;
        for (const ProjectHealthCheck &ran : done)
        {
            if (ran.name == check.name)
            {
                passedCurrent = ran.passed && ran.version >= check.version;
            }
        }
        if (!passedCurrent)
        {
            due.append(check.name);
        }
    }
    return due;
}

QStringList dueDatasetCheckReasons(const QList<ProjectHealthCheck> &done, const QStringList &due)
{
    QStringList reasons;
    for (const QString &name : due)
    {
        QString why = QStringLiteral("never run");
        for (const ProjectHealthCheck &ran : done)
        {
            if (ran.name != name)
            {
                continue;
            }
            why = ran.passed ? QStringLiteral("updated since it ran") : QStringLiteral("found problems that were left");
        }
        reasons.append(QStringLiteral("%1 (%2)").arg(datasetCheckTitle(name), why));
    }
    return reasons;
}

QString datasetCheckTitle(const QString &name)
{
    for (const DatasetCheckInfo &check : datasetChecks())
    {
        if (check.name == name)
        {
            return check.title;
        }
    }
    return name;
}

QList<ProjectHealthCheck> withChecksRecorded(const QList<ProjectHealthCheck> &done, const QMap<QString, bool> &passed)
{
    QList<ProjectHealthCheck> recorded = done;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QStringList names; // this build's checks in their order, then any other
    for (const DatasetCheckInfo &info : datasetChecks())
    {
        if (passed.contains(info.name))
        {
            names.append(info.name);
        }
    }
    for (auto it = passed.constBegin(); it != passed.constEnd(); ++it)
    {
        if (!names.contains(it.key()))
        {
            names.append(it.key());
        }
    }
    for (const QString &name : names)
    {
        ProjectHealthCheck check;
        check.name = name;
        check.passed = passed.value(name);
        check.when = now;
        for (const DatasetCheckInfo &info : datasetChecks())
        {
            if (info.name == check.name)
            {
                check.version = info.version;
            }
        }
        bool replaced = false;
        for (ProjectHealthCheck &old : recorded)
        {
            if (old.name == check.name)
            {
                old = check;
                replaced = true;
            }
        }
        if (!replaced)
        {
            recorded.append(check);
        }
    }
    return recorded;
}

QString datasetWorkingFolderPath(const DatasetFiles &files)
{
    if (files.sourceFiles.isEmpty())
    {
        return QString();
    }
    const QString first = files.sourceFiles.first();
    const qsizetype lastSeparator = qMax(first.lastIndexOf(QLatin1Char('\\')), first.lastIndexOf(QLatin1Char('/')));
    return first.left(lastSeparator) + QLatin1Char('/') + files.workingFolder;
}

DatasetFiles datasetFilesOf(const Project &project)
{
    DatasetFiles files;
    files.sourceFiles = project.slices().files;
    files.workingFolder = project.settingsFileName();
    files.segmentCount = project.segmentCount();
    files.maskCount = static_cast<int>(project.maskSettings().size());
    const ProjectGeometry geometry = project.geometry();
    QSize sourceSize(geometry.cwidth, geometry.cheight);
    if ((sourceSize.width() <= 0 || sourceSize.height() <= 0) && !files.sourceFiles.isEmpty())
    {
        sourceSize = QImageReader(files.sourceFiles.first()).size();
    }
    files.sourceSize = sourceSize;
    const int scale = qMax(1, geometry.colMonoScale);
    files.sliceSize = sourceSize.isValid() ? QSize(sourceSize.width() / scale, sourceSize.height() / scale) : QSize();
    return files;
}

bool DatasetCheckResult::anyProblem() const
{
    return !unknownMaskNumbers.isEmpty() || !workingFileProblems.isEmpty() || !segmentImageProblems.isEmpty() || !sourceImageProblems.isEmpty();
}

bool checkDatasetFiles(const DatasetFiles &files, const QStringList &checks, WorkProgress &progress, DatasetCheckResult &result)
{
    result = DatasetCheckResult();
    result.checksRun = checks;
    result.slices = static_cast<int>(files.sourceFiles.size());
    ScanPlan plan;
    plan.files = files;
    plan.numbers = checks.contains(QStringLiteral(DATASET_CHECK_MASK_NUMBERS));
    plan.locks = checks.contains(QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES));
    plan.masks = plan.numbers || plan.locks;
    plan.segments = checks.contains(QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES));
    plan.sources = checks.contains(QStringLiteral(DATASET_CHECK_SOURCE_IMAGES));

    progress.begin(QStringLiteral("Checking the dataset files..."), true);
    const auto timersPaused = pauseTimersForWork();
    progress.setSteps(static_cast<int>(files.sourceFiles.size()));
    QThreadPool pool;
    pool.setMaxThreadCount(workerThreads());
    QFuture<SliceScan> future = QtConcurrent::mapped(&pool, files.sourceFiles, [plan](const QString &sourceFile)
    {
        return scanSlice(plan, sourceFile);
    });
    bool stopped = false;
    while (!future.isFinished())
    {
        progress.setStep(future.progressValue());
        if (progress.stopRequested())
        {
            stopped = true;
            future.cancel();
            break;
        }
        QThread::msleep(10);
    }
    future.waitForFinished();
    progress.end();
    if (stopped)
    {
        return false;
    }

    const qsizetype pixels = static_cast<qsizetype>(files.sliceSize.width()) * files.sliceSize.height();
    const QList<SliceScan> scans = future.results();
    for (int i = 0; i < scans.size(); i++)
    {
        const SliceScan &scan = scans.at(i);
        const QString &sourceFile = files.sourceFiles.at(i);
        const QString masksProblem = byteFileProblem(scan.masks, pixels);
        if (!masksProblem.isEmpty())
        {
            result.workingFileProblems.append({masksFilePath(sourceFile, files.workingFolder), masksProblem});
        }
        const QString locksProblem = byteFileProblem(scan.locks, 2 * pixels);
        if (!locksProblem.isEmpty())
        {
            result.workingFileProblems.append({locksFilePath(sourceFile, files.workingFolder), locksProblem});
        }
        result.segmentImageProblems.append(scan.segmentProblems);
        result.sourceImageProblems.append(scan.sourceProblems);
        if (!scan.masks.anyUnknown)
        {
            continue;
        }
        result.filesWithUnknownMasks.append(masksFilePath(sourceFile, files.workingFolder));
        for (int number = qMax(0, files.maskCount); number < 256; number++)
        {
            if (scan.masks.counts[number] == 0)
            {
                continue;
            }
            UnknownMaskNumber &use = result.unknownMaskNumbers[number];
            use.slices++;
            use.pixels += scan.masks.counts[number];
        }
    }
    return true;
}

bool DatasetFix::changesFiles() const
{
    return !mapping.isEmpty() || !workingFilesAside.isEmpty() || !segmentFilesAside.isEmpty();
}

void renumberMasksFiles(const QStringList &paths, qsizetype pixelCount, const QMap<int, int> &mapping, int fileLevel, WorkProgress &progress,
                        QStringList *failed)
{
    std::array<uchar, 256> table{};
    for (int number = 0; number < 256; number++)
    {
        table[number] = static_cast<uchar>(mapping.value(number, number));
    }
    progress.begin(QStringLiteral("Renumbering masks..."), false);
    const auto timersPaused = pauseTimersForWork();
    progress.setSteps(static_cast<int>(paths.size()));

    // A batch at a time on the pool, written here: whole files wait in memory only for one batch
    QThreadPool pool;
    pool.setMaxThreadCount(workerThreads());
    const qsizetype batchSize = 2 * workerThreads();
    int done = 0;
    for (qsizetype start = 0; start < paths.size(); start += batchSize)
    {
        const QStringList batch = paths.mid(start, batchSize);
        QFuture<RenumberedFile> future = QtConcurrent::mapped(&pool, batch, [pixelCount, &table, fileLevel](const QString &path)
        {
            return renumberFile(path, pixelCount, table, fileLevel);
        });
        while (!future.isFinished())
        {
            progress.keepPainted();
            QThread::msleep(10);
        }
        const QList<RenumberedFile> files = future.results();
        for (int i = 0; i < files.size(); i++)
        {
            const RenumberedFile &file = files.at(i);
            const bool written = file.readable && (!file.changed || writeWholeFile(batch.at(i), file.contents));
            if (!written && failed != nullptr)
            {
                failed->append(batch.at(i));
            }
            progress.setStep(++done);
            progress.keepPainted();
        }
    }
    progress.end();
}

void applyDatasetFix(Project &project, const DatasetFix &fix, WorkProgress &progress, QStringList *failed)
{
    QMap<QString, bool> passed = fix.passed;
    QStringList notDone;
    if (fix.changesFiles())
    {
        project.sliceWriter().flush(); // nothing queued may land on a file being renamed or rewritten
    }
    for (const QString &path : fix.workingFilesAside)
    {
        if (!setFileAside(path))
        {
            notDone.append(path);
            passed[QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES)] = false;
        }
    }
    for (const QString &path : fix.segmentFilesAside)
    {
        if (!setFileAside(path))
        {
            notDone.append(path);
            passed[QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES)] = false;
        }
    }
    if (!fix.mapping.isEmpty())
    {
        QStringList notRenumbered;
        renumberMasksFiles(fix.maskFiles, fix.pixelCount, fix.mapping, appSettings().fileCompressionLevel(), progress, &notRenumbered);
        if (!notRenumbered.isEmpty())
        {
            notDone.append(notRenumbered);
            passed[QStringLiteral(DATASET_CHECK_MASK_NUMBERS)] = false;
        }
        for (const QString &name : fix.newMaskNames)
        {
            project.addMaskSetting(new Mask(project, name));
            project.adjustMaxUsedMask(1);
        }
        // Output objects need nothing: they come from the .spe with the masks, so they never name an unknown number
    }
    if (fix.changesFiles())
    {
        clearSliceCache(project); // it holds the files as they were
    }
    project.setHealthChecks(withChecksRecorded(project.healthChecks(), passed));
    if (failed != nullptr)
    {
        failed->append(notDone);
    }
}

QString datasetCheckTimeEstimate(const DatasetFiles &files, const QStringList &checks)
{
    const double slices = static_cast<double>(files.sourceFiles.size());
    const double pixels = static_cast<double>(files.sliceSize.width()) * files.sliceSize.height();
    double bytes = 0.0;
    if (checks.contains(QStringLiteral(DATASET_CHECK_MASK_NUMBERS)) || checks.contains(QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES)))
    {
        bytes += pixels;
    }
    if (checks.contains(QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES)))
    {
        bytes += 2.0 * pixels;
    }
    double headers = 0.0;
    if (checks.contains(QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES)))
    {
        headers += files.segmentCount;
    }
    if (checks.contains(QStringLiteral(DATASET_CHECK_SOURCE_IMAGES)))
    {
        headers += 1.0;
    }
    const double seconds = slices * (bytes / CHECK_BYTES_PER_SECOND + headers * HEADER_SECONDS / workerThreads());
    if (seconds < 2.0)
    {
        return QStringLiteral("a second or two");
    }
    if (seconds < 90.0)
    {
        return QStringLiteral("about %1 seconds").arg(qRound(seconds));
    }
    return QStringLiteral("about %1 minutes").arg(qRound(seconds / 60.0));
}

QString datasetCheckDecompressor()
{
#if defined(SPIERS_ZLIB_SYSTEM)
    return QStringLiteral("zlib (system)");
#elif defined(SPIERS_ZLIB_QT)
    return QStringLiteral("zlib (Qt)");
#else
    return QStringLiteral("qUncompress");
#endif
}
