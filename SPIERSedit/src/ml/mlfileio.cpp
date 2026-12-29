/**
 * @file
 * Source: Mlfileio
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
#include "ml/mlfileio.h"
#include <opencv2/opencv.hpp>

#include <QDebug>
#include <QFile>
#include <QDataStream>
#include <QRect>
#include <QString>
#include <QIODevice>
#include <QVector>
#include <QtGlobal>
#include "app/failurereport.h"
#include "app/globals.h"
#include "ml/mlroislice.h"
#include "ml/mlprogress.h"
#include "project/projectmanager.h"

MLFileIO::MLFileIO()
{}

static constexpr quint32 kMagic = 0x4D415431; // "MAT1"
static constexpr quint32 kVersion = 1;
static constexpr quint32 kTileMagic = 0x4D544C31; // "MTL1"
static constexpr quint32 kTileVersion = 1;
static constexpr qint64 kTileHeaderSize = 9 * sizeof(quint32);
static constexpr qint64 kTileDirectoryEntrySize =
    2 * sizeof(quint64);

struct MatFileHeader
{
    quint32 magic = kMagic;
    quint32 version = kVersion;
    qint32 rows = 0;
    qint32 cols = 0;
    qint32 type = 0;
    quint64 dataSize = 0;
};

struct MatTileFileHeader
{
    quint32 magic = kTileMagic;
    quint32 version = kTileVersion;
    qint32 rows = 0;
    qint32 cols = 0;
    qint32 type = 0;
    qint32 tileSize = 0;
    qint32 tileColumns = 0;
    qint32 tileRows = 0;
    qint32 tileCount = 0;
};

struct MatTileDirectoryEntry
{
    quint64 dataOffset = 0;
    quint64 dataSize = 0;
};

namespace {

void ConfigureDataStream(QDataStream &stream)
{
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setVersion(QDataStream::Qt_6_0);
}

QRect TileRect(
    int tile,
    int columns,
    int tileSize,
    int width,
    int height)
{
    const int tileX = tile % columns;
    const int tileY = tile / columns;
    const int left = tileX * tileSize;
    const int top = tileY * tileSize;
    return QRect(
               left,
               top,
               qMin(tileSize, width - left),
               qMin(tileSize, height - top));
}

quint64 TileDataSize(const QRect &rect, int type)
{
    return static_cast<quint64>(rect.width())
           * rect.height()
           * CV_ELEM_SIZE(type);
}

bool ReadTileHeader(
    QFile &file,
    MatTileFileHeader &header)
{
    if (!file.seek(0))
        return false;

    QDataStream input(&file);
    ConfigureDataStream(input);
    input >> header.magic
          >> header.version
          >> header.rows
          >> header.cols
          >> header.type
          >> header.tileSize
          >> header.tileColumns
          >> header.tileRows
          >> header.tileCount;
    return input.status() == QDataStream::Ok;
}

bool TileHeaderMatches(
    const MatTileFileHeader &header,
    int width,
    int height,
    int type,
    int tileSize)
{
    if (header.magic != kTileMagic
            || header.version != kTileVersion
            || header.rows != height
            || header.cols != width
            || header.type != type
            || header.tileSize != tileSize
            || header.tileColumns <= 0
            || header.tileRows <= 0)
    {
        return false;
    }

    const int expectedColumns =
        ((width - 1) / tileSize) + 1;
    const int expectedRows =
        ((height - 1) / tileSize) + 1;
    return header.tileColumns == expectedColumns
           && header.tileRows == expectedRows
           && header.tileCount
           == expectedColumns * expectedRows;
}

QVector<MatTileDirectoryEntry> ReadTileDirectory(
    QFile &file,
    const MatTileFileHeader &header)
{
    QVector<MatTileDirectoryEntry> entries(
        header.tileCount);
    if (!file.seek(kTileHeaderSize))
        return {};

    QDataStream input(&file);
    ConfigureDataStream(input);
    for (int tile = 0; tile < header.tileCount; tile++)
    {
        input >> entries[tile].dataOffset
              >> entries[tile].dataSize;
    }
    if (input.status() != QDataStream::Ok)
        return {};

    const quint64 directoryEnd =
        static_cast<quint64>(kTileHeaderSize)
        + static_cast<quint64>(header.tileCount)
        * kTileDirectoryEntrySize;
    const quint64 fileSize =
        static_cast<quint64>(file.size());
    for (int tile = 0; tile < entries.size(); tile++)
    {
        MatTileDirectoryEntry &entry = entries[tile];
        if (entry.dataOffset == 0)
        {
            entry.dataSize = 0;
            continue;
        }

        const QRect rect = TileRect(
                               tile,
                               header.tileColumns,
                               header.tileSize,
                               header.cols,
                               header.rows);
        const quint64 expectedSize =
            TileDataSize(rect, header.type);
        if (entry.dataOffset < directoryEnd
                || entry.dataSize != expectedSize
                || entry.dataOffset > fileSize
                || entry.dataSize > fileSize - entry.dataOffset)
        {
            entry = {};
        }
    }
    return entries;
}

bool CreateTileFile(
    QFile &file,
    const MatTileFileHeader &header)
{
    file.close();
    if (!file.open(
                QIODevice::ReadWrite
                | QIODevice::Truncate))
    {
        return false;
    }

    QDataStream output(&file);
    ConfigureDataStream(output);
    output << header.magic
           << header.version
           << header.rows
           << header.cols
           << header.type
           << header.tileSize
           << header.tileColumns
           << header.tileRows
           << header.tileCount;
    for (int tile = 0; tile < header.tileCount; tile++)
        output << quint64(0) << quint64(0);

    return output.status() == QDataStream::Ok
           && file.flush();
}

}

/**
 *
 * A cache file that could not be written: it is removed (a part-written one
 * would be wrong) and the user told. @p problem says what failed.
 *
 **/
static void cacheFileNotWritten(QFile &file, const QString &problem)
{
    const QString name = file.fileName();
    file.close();
    QFile::remove(name);
    reportCacheFailure(name, QStringLiteral("not written (%1)").arg(problem));
}

/**
 *
 * A cache file that could not be read, or is not one this version can use:
 * it is removed (it is written again once the feature has been computed) and
 * the user told. @p problem says what was wrong.
 *
 **/
static void cacheFileNotRead(QFile &file, const QString &problem)
{
    const QString name = file.fileName();
    file.close();
    QFile::remove(name);
    reportCacheFailure(name, problem);
}

/**
 *
 * Whether any slice's source image is unreadable (the user went on without
 * it): what machine learning computes then may come from a black stand-in
 * (3D features reach other slices), so no cache file is written.
 *
 **/
static bool anySourceUnreadable(Project &project)
{
    if (project.unreadableFiles().isEmpty())
    {
        return false;
    }
    const ProjectSlices slices = project.slices();
    for (const QString &file : slices.files)
    {
        if (project.fileUnreadable(file))
        {
            return true;
        }
    }
    return false;
}

void MLFileIO::SaveMatBinary(Project &project, const QString& featurename, const cv::Mat& mat, int fileIndex)
{
    if (anySourceUnreadable(project))
    {
        return;
    }
    MLProgress::setDetailText(
        QString("Writing cache file for feature %1 for slice %2").arg(featurename)
        .arg(fileIndex));

    QString filename = GetFileName(project, featurename, fileIndex);

    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly))
    {
        cacheFileNotWritten(file, QStringLiteral("it could not be opened"));
        return;
    }

    MatFileHeader header;
    header.rows = mat.rows;
    header.cols = mat.cols;
    header.type = mat.type();
    header.dataSize = mat.empty() ? 0 : static_cast<quint64>(mat.total() * mat.elemSize());

    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setVersion(QDataStream::Qt_6_0);

    out << header.magic
        << header.version
        << header.rows
        << header.cols
        << header.type
        << header.dataSize;

    if (out.status() != QDataStream::Ok)
    {
        cacheFileNotWritten(file, QStringLiteral("its header could not be written"));
        return;
    }

    if (mat.empty())
    {
        return;
    }

    if (mat.isContinuous())
    {
        const qint64 written = file.write(
                                   reinterpret_cast<const char *>(mat.data),
                                   static_cast<qint64>(header.dataSize));

        if (written != static_cast<qint64>(header.dataSize))
        {
            cacheFileNotWritten(file, QStringLiteral("its data could not be written"));
            return;
        }
    }
    else
    {
        const qint64 rowSize = static_cast<qint64>(mat.cols) * mat.elemSize();
        for (int r = 0; r < mat.rows; ++r)
        {
            const qint64 written = file.write(
                                       reinterpret_cast<const char *>(mat.ptr(r)),
                                       rowSize);

            if (written != rowSize)
            {
                cacheFileNotWritten(file, QStringLiteral("row %1 could not be written").arg(r));
                return;
            }
        }
    }

}

bool MLFileIO::LoadMatTiles(Project &project,
    const QString &featureName,
    int x,
    int y,
    int fileIndex,
    int tileSize,
    cv::Mat &mat,
    QByteArray &validTiles)
{
    const QString filename =
        GetTiledFileName(project, featureName, fileIndex);
    QFile file(filename);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly))
    {
        cacheFileNotRead(file, QStringLiteral("it could not be opened"));
        return false;
    }

    MatTileFileHeader header;
    if (!ReadTileHeader(file, header))
    {
        cacheFileNotRead(file, QStringLiteral("its header could not be read"));
        return false;
    }
    if (header.magic != kTileMagic)
    {
        cacheFileNotRead(file, QStringLiteral("it is not a cache file"));
        return false;
    }
    if (header.version != kTileVersion)
    {
        cacheFileNotRead(file, QStringLiteral("it is from another version of SPIERSedit (cache version %1)").arg(header.version));
        return false;
    }
    if (!TileHeaderMatches(header, x, y, CV_32F, tileSize))
    {
        qDebug() << "Tiled feature cache of another size or tiling - ignoring:" << filename; // as the whole-slice files: rewritten when saved
        return false;
    }

    const QVector<MatTileDirectoryEntry> entries =
        ReadTileDirectory(file, header);
    if (entries.size() != header.tileCount)
    {
        cacheFileNotRead(file, QStringLiteral("its tile directory is damaged"));
        return false;
    }

    mat = cv::Mat::zeros(y, x, header.type);
    validTiles.fill(0, header.tileCount);
    for (int tile = 0; tile < entries.size(); tile++)
    {
        const MatTileDirectoryEntry &entry =
            entries.at(tile);
        if (entry.dataOffset == 0)
            continue;

        const QRect rect = TileRect(
                               tile,
                               header.tileColumns,
                               header.tileSize,
                               header.cols,
                               header.rows);
        if (!file.seek(
                    static_cast<qint64>(entry.dataOffset)))
        {
            continue;
        }

        const qint64 rowSize =
            static_cast<qint64>(rect.width())
            * mat.elemSize();
        bool tileLoaded = true;
        for (int row = rect.top();
                row <= rect.bottom();
                row++)
        {
            char *destination =
                reinterpret_cast<char *>(mat.ptr(row))
                + static_cast<qint64>(rect.left())
                * mat.elemSize();
            if (file.read(destination, rowSize) != rowSize)
            {
                tileLoaded = false;
                break;
            }
        }
        if (tileLoaded)
            validTiles[tile] = 1;
    }

    return true;
}

void MLFileIO::RemoveMatTiles(Project &project,
    const QString &featureName,
    int fileIndex)
{
    if (anySourceUnreadable(project))
    {
        return; // its whole-slice file was not written either (SaveMatBinary(project))
    }
    QFile::remove(
        GetTiledFileName(project, featureName, fileIndex));
}

void MLFileIO::SaveMatTiles(Project &project,
    const QString &featureName,
    const cv::Mat &mat,
    int fileIndex,
    const MLROISlice &roi)
{
    Q_ASSERT(roi.isValid());
    Q_ASSERT(mat.rows == roi.height());
    Q_ASSERT(mat.cols == roi.width());
    Q_ASSERT(mat.type() == CV_32F);
    if (anySourceUnreadable(project))
    {
        return;
    }

    const QString filename =
        GetTiledFileName(project, featureName, fileIndex);
    QFile file(filename);
    MatTileFileHeader header;
    header.rows = mat.rows;
    header.cols = mat.cols;
    header.type = mat.type();
    header.tileSize = roi.tileSize();
    header.tileColumns = roi.tileColumns();
    header.tileRows = roi.tileRows();
    header.tileCount = roi.totalTileCount();

    bool recreateFile = !file.exists();
    if (!recreateFile
            && file.open(QIODevice::ReadWrite))
    {
        MatTileFileHeader existingHeader;
        recreateFile =
            !ReadTileHeader(file, existingHeader)
            || !TileHeaderMatches(
                existingHeader,
                mat.cols,
                mat.rows,
                mat.type(),
                roi.tileSize());
    }
    else if (!recreateFile)
    {
        cacheFileNotWritten(file, QStringLiteral("could not open tiled feature cache"));
        return;
    }

    if (recreateFile)
    {
        if (!CreateTileFile(file, header))
        {
            cacheFileNotWritten(file, QStringLiteral("could not create tiled feature cache"));
            return;
        }
    }

    QVector<MatTileDirectoryEntry> entries =
        ReadTileDirectory(file, header);
    if (entries.size() != header.tileCount)
    {
        if (!CreateTileFile(file, header))
        {
            cacheFileNotWritten(file, QStringLiteral("could not recreate tiled feature cache"));
            return;
        }
        entries = ReadTileDirectory(file, header);
    }

    struct PendingTileEntry
    {
        int tile = -1;
        MatTileDirectoryEntry entry;
    };
    QVector<PendingTileEntry> pendingEntries;

    for (int tileY = 0;
            tileY < roi.tileRows();
            tileY++)
    {
        for (int tileX = 0;
                tileX < roi.tileColumns();
                tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const int tile =
                tileY * roi.tileColumns() + tileX;
            if (entries.at(tile).dataOffset != 0)
                continue;

            const QRect rect =
                roi.tileRect(tileX, tileY);
            if (!file.seek(file.size()))
            {
                cacheFileNotWritten(file, QStringLiteral("could not seek tiled feature cache"));
                return;
            }

            PendingTileEntry pending;
            pending.tile = tile;
            pending.entry.dataOffset =
                static_cast<quint64>(file.pos());
            pending.entry.dataSize =
                TileDataSize(rect, mat.type());

            const qint64 rowSize =
                static_cast<qint64>(rect.width())
                * mat.elemSize();
            for (int row = rect.top();
                    row <= rect.bottom();
                    row++)
            {
                const char *source =
                    reinterpret_cast<const char *>(
                        mat.ptr(row))
                    + static_cast<qint64>(rect.left())
                    * mat.elemSize();
                if (file.write(source, rowSize) != rowSize)
                {
                    cacheFileNotWritten(file, QStringLiteral("could not write tiled feature data"));
                    return;
                }
            }
            pendingEntries.append(pending);
        }
    }

    if (!file.flush())
    {
        cacheFileNotWritten(file, QStringLiteral("could not flush tiled feature data"));
        return;
    }

    for (const PendingTileEntry &pending :
            pendingEntries)
    {
        const qint64 directoryPosition =
            kTileHeaderSize
            + static_cast<qint64>(pending.tile)
            * kTileDirectoryEntrySize;
        if (!file.seek(directoryPosition))
        {
            cacheFileNotWritten(file, QStringLiteral("could not seek tiled feature directory"));
            return;
        }

        QDataStream output(&file);
        ConfigureDataStream(output);
        output << pending.entry.dataOffset
               << pending.entry.dataSize;
        if (output.status() != QDataStream::Ok)
        {
            cacheFileNotWritten(file, QStringLiteral("could not update tiled feature directory"));
            return;
        }
    }

    if (!file.flush())
    {
        cacheFileNotWritten(file, QStringLiteral("could not flush tiled feature directory"));
        return;
    }
}

void MLFileIO::SaveSignedVisualisation(Project &project,
    const QString &featureName,
    const cv::Mat &mat,
    int fileIndex,
    float maximumAbsoluteValue)
{
    Q_ASSERT(mat.type() == CV_32F);

    cv::Mat visualisation;
    if (maximumAbsoluteValue > 0.0f)
    {
        mat.convertTo(
            visualisation,
            CV_8U,
            127.5 / static_cast<double>(maximumAbsoluteValue),
            127.5);
    }
    else
    {
        visualisation = cv::Mat(mat.size(), CV_8U, cv::Scalar(128));
    }

    QString filename = GetFileName(project, featureName, fileIndex);
    filename.chop(4);
    filename.append(QStringLiteral(".png"));
    if (!cv::imwrite(filename.toStdString(), visualisation))
    {
        reportCacheFailure(filename, QStringLiteral("feature picture not written"));
    }
}

QString MLFileIO::GetFileName(Project &project, const QString &fname, int index)
{
    const ProjectSlices slices = project.slices();
    QString Fname = slices.files.at(index);
    int lastsep = lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = Fname.left(lastsep);
    QString temp = "/" + project.settingsFileName() + "/" + QString("ml_%1").arg(index, 6, 10, QChar('0')) + QString("_")
                   + fname + ".bin";
    return sfname + temp;

}

QString MLFileIO::GetTiledFileName(Project &project,
    const QString &featureName,
    int fileIndex)
{
    QString filename =
        GetFileName(project, featureName, fileIndex);
    filename.chop(4);
    filename.append(QStringLiteral(".tiles"));
    return filename;
}

QString MLFileIO::GetWorkingPath(Project &project)
{
    const ProjectSlices slices = project.slices();
    QFileInfo fi(slices.files.at(0));
    return fi.path() + "/" + project.settingsFileName();
}


cv::Mat MLFileIO::LoadMatBinary(Project &project, const QString& featureName, int x, int y, int fileIndex,  bool &ok)
{
    MLProgress::setDetailText(
        QString("Loading cache file for feature %1 for slice %2").arg(featureName)
        .arg(fileIndex));

    QString filename = GetFileName(project, featureName, fileIndex);

    QFile file(filename);
    ok = false;

    if (!file.exists())
    {
        return cv::Mat(0, 0, 0);
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        cacheFileNotRead(file, QStringLiteral("it could not be opened"));
        return cv::Mat(0, 0, 0);
    }

    QDataStream in(&file);
    in.setByteOrder(QDataStream::LittleEndian);
    in.setVersion(QDataStream::Qt_6_0);

    MatFileHeader header;
    in >> header.magic
       >> header.version
       >> header.rows
       >> header.cols
       >> header.type
       >> header.dataSize;

    if (in.status() != QDataStream::Ok)
    {
        cacheFileNotRead(file, QStringLiteral("its header could not be read"));
        return cv::Mat(0, 0, 0);
    }

    if (header.magic != kMagic)
    {
        cacheFileNotRead(file, QStringLiteral("it is not a cache file"));
        return cv::Mat(0, 0, 0);
    }

    if (header.version != kVersion)
    {
        cacheFileNotRead(file, QStringLiteral("it is from another version of SPIERSedit (cache version %1)").arg(header.version));
        return cv::Mat(0, 0, 0);
    }

    if (header.rows < 0 || header.cols < 0)
    {
        cacheFileNotRead(file, QStringLiteral("its dimensions are not valid"));
        return cv::Mat(0, 0, 0);
    }

    if (header.rows != y || header.cols != x)
    {
        qDebug() << "Wrong file size - ignoring";
        return cv::Mat(0, 0, 0);
    }

    cv::Mat mat(header.rows, header.cols, header.type);

    if (mat.empty())
    {
        return mat;
    }

    const quint64 expectedSize =
        static_cast<quint64>(mat.total() * mat.elemSize());

    if (header.dataSize != expectedSize)
    {
        cacheFileNotRead(file, QStringLiteral("its data size does not match its dimensions"));
        return cv::Mat(0, 0, 0);
    }

    const qint64 bytesRead = file.read(
                                 reinterpret_cast<char *>(mat.data),
                                 static_cast<qint64>(header.dataSize));

    if (bytesRead != static_cast<qint64>(header.dataSize))
    {
        cacheFileNotRead(file, QStringLiteral("its data is cut short"));
        return cv::Mat(0, 0, 0);
    }

    ok = true;
    return mat;
}

cv::Mat MLFileIO::LoadMatFromImageFile(Project &project, int sliceIndex, bool expectColour)
{
    const ProjectSlices slices = project.slices();
    MLProgress::setDetailText(
        QString("Converting source file for slice %1").arg(sliceIndex)
    );
    QString filename = slices.files[sliceIndex];
    cv::Mat img = cv::imread(filename.toStdString(), cv::IMREAD_UNCHANGED);
    // What the conversions below take: 8-bit colour, or 8-bit grey for a grey project
    const auto convertible = [expectColour](const cv::Mat &image)
    {
        return !image.empty() && (image.type() == CV_8UC3 || (image.type() == CV_8UC1 && !expectColour));
    };
    while (!convertible(img))
    {
        const ProjectGeometry geometry = project.geometry();
        const cv::Mat black = cv::Mat::zeros(geometry.cheight, geometry.cwidth, expectColour ? CV_32FC3 : CV_32F);
        if (project.fileUnreadable(filename))
        {
            return black; // the user already chose to go on without it
        }
        const QString message = QStringLiteral("Could not read the source image %1 for machine learning: it is missing, damaged, or not an 8-bit "
                                               "%2 image. If you continue without it, machine learning sees this slice as black.")
                                .arg(filename, expectColour ? QStringLiteral("colour") : QStringLiteral("grey or colour"));
        switch (reportReadFailure(message))
        {
        case ReadFailureChoice::RetryNow:
            img = cv::imread(filename.toStdString(), cv::IMREAD_UNCHANGED);
            continue;
        case ReadFailureChoice::ContinueWithout:
            project.setFileUnreadable(filename, true); // nothing is cached meanwhile (anySourceUnreadable(project))
            return black;
        case ReadFailureChoice::NotAsked:
            return black;
        }
    }
    project.setFileUnreadable(filename, false);

    if (img.type() == CV_8UC1 && !expectColour)
    {
        cv::Mat mat32;
        mat32.create(img.size(), CV_32F);
        img.convertTo(mat32, CV_32F, 1.0 / 255.0);
        return mat32;
    }

    //Next one can happen if it's a grayscale image accidentally saved as colour
    if (img.type() == CV_8UC3 && !expectColour)
    {
        //qDebug()<<"Images are saved in colour mode but really grayscale";
        cv::Mat mat32;

        cv::cvtColor(img, mat32, cv::COLOR_BGR2GRAY);
        mat32.convertTo(mat32, CV_32F, 1.0 / 255.0);
        return mat32;
    }

    if (img.type() == CV_8UC3 && expectColour)
    {
        cv::Mat mat32;
        mat32.create(img.size(), CV_32FC3);
        img.convertTo(mat32, CV_32FC3, 1.0 / 255.0);
        return mat32;
    }

    reportProgramError(QStringLiteral("Machine learning: a source image of a type it checked for was not converted. The slice is seen as black."));
    const ProjectGeometry geometry = project.geometry();
    return cv::Mat::zeros(geometry.cheight, geometry.cwidth, expectColour ? CV_32FC3 : CV_32F);
}
