/**
 * @file
 * Source: Reading the source (colour) image of a slice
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
#include "io/slices/slicefiles.h"
#include "io/slices/slicefileshared.h"
#include "io/slices/sourceimagefiles.h"
#include "io/sourceimagenormalizer.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"

#include <QBuffer>
#include <QImage>

/**
 *
 * What is wrong with @p image as a source image of a project of
 * @p geometry (null: it could not be read); empty if nothing.
 *
 **/
static QString sourceImageProblem(const QImage &image, const ProjectGeometry &geometry)
{
    if (image.isNull())
    {
        return QStringLiteral("it is missing, damaged or not an image");
    }
    if (image.width() != geometry.cwidth || image.height() != geometry.cheight)
    {
        return QStringLiteral("it has the wrong dimensions - all source images dimensions need to be the same");
    }
    const QImage::Format format = image.format();
    if (format != QImage::Format_RGB32 && format != QImage::Format_ARGB32 && format != QImage::Format_Indexed8 && format != QImage::Format_Grayscale8)
    {
        return QStringLiteral("it is not in a valid format");
    }
    return QString();
}

/**
 *
 * Reads the source image @p path of a project of @p geometry into
 * @p image, asking while it fails (retryRead()). False if the user went on
 * without it: @p image is then a black image of the right size.
 *
 **/
static bool readSourceImage(Project &project, const QString &path, const ProjectGeometry &geometry, QImage &image)
{
    for (;;)
    {
        image = QImage(path);
        const QString problem = sourceImageProblem(image, geometry);
        if (problem.isEmpty())
        {
            project.setFileUnreadable(path, false);
            return true;
        }
        const QString message = QStringLiteral("Could not read the source image %1: %2. If you continue without it, this slice shows black.").arg(path, problem);
        if (!retryRead(project, path, message))
        {
            image = QImage(geometry.cwidth, geometry.cheight, geometry.greyImage ? QImage::Format_Grayscale8 : QImage::Format_RGB32);
            image.fill(Qt::black);
            return false;
        }
    }
}

bool loadSourceImageFile(QString fname)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectGeometry geometry = requireProject()->geometry();

    QImage Data;
    const bool read = readSourceImage(*requireProject(), fname, geometry, Data);
    normalizeIndexedSourceImage(Data);
    colourBuffer = Data;
    return read;
}

void loadSourceImage(int fnum)
//Get info from colour file
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QImage &colourBuffer = requireProject()->colourArray();
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //check cache
    int i;
    if (appSettings().renderCache()) goto past;

    i = sliceCacheIndex(fnum);
    if (i >= 0)
    {
        //Use cache copy
        if (appSettings().cacheCompressionLevel() > 0)
        {
            if (Caches[i]->ColDataCompressed != nullptr)
            {
                colourBuffer.loadFromData(*(Caches[i]->ColDataCompressed));
            }
            else goto past;
        }
        else
        {
            if (Caches[i]->ColData != nullptr)
            {
                colourBuffer = *(Caches[i]->ColData);
            }
            else goto past;
        }
    }
    else
    {
past:  //so can get here with a valid cache entry but no colour file
//      qDebug()<<"Didn't find cache entry, loading from disk";

        QImage Data;
        const bool read = readSourceImage(*requireProject(), slices.files.at(fnum), geometry, Data);
        normalizeIndexedSourceImage(Data);
        colourBuffer = Data;

        if (read && !appSettings().renderCache()) // a black stand-in is not cached: the next visit reads the file again
        {
            //Store a copy in cache

            int newcache = obtainSliceCacheIndex(fnum); //gets index (may be new) for this to be cached in
            //store data
            if (appSettings().cacheCompressionLevel() == 0) //no compression -stash data
            {
                if (Caches[newcache]->ColData == nullptr) Caches[newcache]->ColData = new QImage(Data); //if existing will be correct!
                if (Caches[newcache]->ColDataCompressed) delete Caches[newcache]->ColDataCompressed;
            }
            else
            {
                if (Caches[newcache]->ColData) delete Caches[newcache]->ColData; //delete any full sized version
                if (Caches[newcache]->ColDataCompressed == nullptr)
                {
                    Caches[newcache]->ColDataCompressed = new QByteArray;
                    QBuffer buffer(Caches[newcache]->ColDataCompressed);
                    buffer.open(QIODevice::WriteOnly);
                    if (appSettings().cacheCompressionLevel() == 1)
                        colourBuffer.save(&buffer, "PNG", 99); // writes image into ba in PNG format
                    else
                        colourBuffer.save(&buffer, "JPG", 100); //store as jpeg if on high compression!
                }
            }
            Caches[newcache]->CalcMySize();
        }
    }

    // Cached data created by older code may still contain palette indices.
    normalizeIndexedSourceImage(colourBuffer);
    const bool greyImage = colourBuffer.format() == QImage::Format_Indexed8 || colourBuffer.format() == QImage::Format_Grayscale8;
    requireProject()->updateGeometry([greyImage](ProjectGeometry &geometry)
    {
        geometry.greyImage = greyImage;
        geometry.cwidth4 = greyImage ? ProjectGeometry::paddedWidth(geometry.cwidth) : geometry.cwidth;
    });

    cacheMutex.unlock();
}
