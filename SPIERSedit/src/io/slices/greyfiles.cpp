/**
 * @file
 * Source: Reading and writing the segment (grey) images of a slice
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
#include "io/slices/greyfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/slicefileshared.h"
#include "io/slices/workingfilepaths.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QMutexLocker>
#include <QVector>

/// An empty segment image of a slice of @p geometry: every pixel 0, with a grey colour table
static QImage blankSegmentImage(const ProjectGeometry &geometry)
{
    QImage image(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
    QVector<QRgb> clut(256);
    for (int i = 0; i < 256; i++)
    {
        clut[i] = qRgb(i, i, i);
    }
    image.setColorTable(clut);
    image.fill(0);
    return image;
}

/// Whether @p image can be a segment image of a slice of @p geometry: the slice's size, one byte a pixel
static bool segmentImageFits(const QImage &image, const ProjectGeometry &geometry)
{
    return !image.isNull() && image.width() == geometry.fwidth && image.height() == geometry.fheight
           && (image.format() == QImage::Format_Indexed8 || image.format() == QImage::Format_Grayscale8);
}

bool readSegmentFileDirect(Project &project, int fnum, int seg, QImage *greydata)
{
    QString sfname = segmentFileStem(project.slices().fullFiles.at(fnum), project.settingsFileName(), seg);

    if (QFile(sfname + ".bmp").exists()) sfname += ".bmp";
    else if (QFile(sfname + ".png").exists()) sfname += ".png";
    //Load it from disk

    QFile f(sfname);
    if ((f.exists()))
    {
        greydata->load(sfname);
        return true;
    }
    else return false;

}

/**
 *
 * Load segment @p seg of slice @p fnum of @p project, from its slice cache or
 * from disk, into the image @p slot points at (made if @p slot is null). The
 * image belongs to the caller; the cache keeps its own copy. @p workingFolder
 * is the project's working folder name (project.settingsFileName()). With @p interactive
 * false (off the GUI thread) a file that will not load gives a blank image
 * instead of a dialog. Call with the project's slice cache mutex held.
 *
 **/
static void loadGreyInto(Project &project, const QString &workingFolder, bool interactive, int fnum, int seg, QImage *&slot)
{
    QList<Cache *> &caches = project.sliceCache().entries;
    // Read the setting once: the settings dialog can change it at any time.
    const int compression = appSettings().cacheCompressionLevel();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    int i = project.sliceCache().indexOf(fnum);
    // A segment added since this entry was made has no slot yet
    if (i >= 0)
        while (caches[i]->greyData.count() <= seg) caches[i]->greyData.append(new CacheGreyData);

    if (i >= 0)
    {
        //Use cache copy
        if (compression > 0)
        {
            //use PNG version
            if (caches[i]->greyData[seg]->compressedData)
            {
                if (slot == nullptr) slot = new QImage;
                slot->loadFromData(*(caches[i]->greyData[seg]->compressedData));
                return;
            }
        }
        else //uncompressed
        {
            if (caches[i]->greyData[seg]->data) //there IS data
            {
                //A shallow copy: the first write to slot detaches it from the cache's image
                if (slot == nullptr) slot = new QImage;
                *slot = *(caches[i]->greyData[seg]->data);
                return;
            }

        }
    }

    QString fname = slices.files.at(fnum);
    QString sfname = segmentFileStem(fname, workingFolder, seg);

    // Saved to the cache, but its file may still be queued: then the queue has the latest
    QImage pendingImage;
    if (project.sliceWriter().pendingImage(sfname, &pendingImage))
    {
        if (slot == nullptr) slot = new QImage;
        *slot = pendingImage;
    }
    else
    {
        char tbuff[5];
        Q_UNUSED(tbuff);
        if (QFile(sfname + ".bmp").exists())
        {
            sfname += ".bmp";
            tbuff[0] = 'B';
            tbuff[1] = 'M';
            tbuff[2] = 'P';
            tbuff[3] = 0;
        }
        else if (QFile(sfname + ".png").exists())
        {
            sfname += ".png";
            tbuff[0] = 'B';
            tbuff[1] = 'M';
            tbuff[2] = 'P';
            tbuff[3] = 0;
        }
        //Load it from disk

        QFile f(sfname);
        if ((f.exists()))
        {
            if (slot == nullptr) slot = new QImage;

            // Damaged, or not the slice's size or one byte a pixel (the code reads it as such): ask, as for masks and locks
            const QString message = QStringLiteral("Could not read the segment image %1, or it is not a %2 x %3 greyscale image. "
                                                   "Check it is not open in another program. If you continue without it, this slice's "
                                                   "segment shows blank and is not saved until the file can be read again.")
                                    .arg(sfname).arg(geometry.fwidth).arg(geometry.fheight);
            while (!slot->load(sfname) || !segmentImageFits(*slot, geometry))
            {
                // No dialogs off the GUI thread: blank, cached nowhere
                if (!interactive || !retryRead(project, sfname, message))
                {
                    *slot = blankSegmentImage(geometry);
                    return;
                }
            }
            if (interactive)
            {
                project.setFileUnreadable(sfname, false);
            }
        }
        else
        {
            // No file: an empty segment (every pixel 0), as missing masks and locks are
            if (slot == nullptr) slot = new QImage;
            *slot = blankSegmentImage(geometry);
        }
    }

    int newcache = project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit()); //gets index (may be new) for this to be cached in
    //add new entries for segments
    while (caches[newcache]->greyData.count() <= seg) caches[newcache]->greyData.append(new CacheGreyData);

    if (compression == 0)
    {
        delete caches[newcache]->greyData[seg]->data;
        caches[newcache]->greyData[seg]->data = new QImage(*slot); //the cache's own (shallow) copy
    }
    else
    {
        delete caches[newcache]->greyData[seg]->compressedData;
        caches[newcache]->greyData[seg]->compressedData = new QByteArray;
        QBuffer buffer(caches[newcache]->greyData[seg]->compressedData);
        buffer.open(QIODevice::WriteOnly);
        slot->save(&buffer, "PNG"); // writes image into ba in PNG format
    }
    caches[newcache]->CalcMySize();
}

void loadSegmentImage(Project &project, int fnum, int seg)
//Get info from segment file
{
    PixelBuffersLocker pixelsLocker(project);
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QList<QImage *> &greyArrays = project.greyArrays();
    while (greyArrays.count() <= seg) greyArrays.append(static_cast<QImage *>(nullptr)); //put in a blank if we don't have enough!
    loadGreyInto(project, project.settingsFileName(), true, fnum, seg, greyArrays[seg]);
}

QImage readSegmentImage(Project &project, const QString &workingFolder, int fnum, int seg, bool askUser)
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QImage *slot = nullptr;
    loadGreyInto(project, workingFolder, askUser, fnum, seg, slot);
    const QImage result = *slot;
    delete slot;
    return result;
}

void writeSegmentFileDirect(Project &project, int fnum, int seg, QImage greydata)
{
    const ProjectSlices slices = project.slices();
    QString fname = slices.fullFiles.at(fnum);
    QString sfname = segmentFileStem(fname, project.settingsFileName(), seg);

    QString sfnamebmp = sfname + ".bmp";
    QString sfnamepng = sfname + ".png";

    //now write the data - autoguesses format, so this should do it!
    if (appSettings().fileCompressionLevel() == 0)
    {
        greydata.save(sfnamebmp);
        QFile(sfnamepng).remove();
    }
    else
    {
        greydata.save(sfnamepng);
        QFile(sfnamebmp).remove();
    }
}

void saveSegmentImage(Project &project, int fnum, int seg)
{
    PixelBuffersLocker pixelsLocker(project);
    QList<Cache *> &caches = project.sliceCache().entries;
    QList<QImage *> &greyArrays = project.greyArrays();
    project.setFileDirty(fnum, true);

    QRecursiveMutex &cacheMutex = project.sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = project.slices();
    QString fname = slices.files.at(fnum);
    QString sfname = segmentFileStem(fname, project.settingsFileName(), seg);
    if (project.fileUnreadable(fname) || project.fileUnreadable(sfname + ".bmp") || project.fileUnreadable(sfname + ".png"))
    {
        cacheMutex.unlock();
        return; // generated from the black stand-in for an unreadable source image, or the user went on without this file: never written over it
    }

    //the file is written in the background (.bmp uncompressed, .png compressed)
    project.sliceWriter().writeImage(sfname, *greyArrays[seg], appSettings().fileCompressionLevel());

    //and insert into cache
    int newcache = obtainSliceCacheIndex(project, fnum); //gets index (may be new) for this to be cached in

    //Caching
    if (appSettings().cacheCompressionLevel() == 0)
    {
        //the cache keeps its own (shallow) copy of the project's grey array
        while (caches[newcache]->greyData.count() <= seg) caches[newcache]->greyData.append(new CacheGreyData);
        if (caches[newcache]->greyData[seg]->data == nullptr) caches[newcache]->greyData[seg]->data = new QImage;
        *(caches[newcache]->greyData[seg]->data) = *greyArrays[seg];
    }
    else
    {
        //compressed storage - need to actually compress/store the data
        while (caches[newcache]->greyData.count() <= seg) caches[newcache]->greyData.append(new CacheGreyData);
        if (caches[newcache]->greyData[seg]->compressedData)
            delete caches[newcache]->greyData[seg]->compressedData;

        caches[newcache]->greyData[seg]->compressedData = new QByteArray;
        QBuffer buffer(caches[newcache]->greyData[seg]->compressedData);
        buffer.open(QIODevice::WriteOnly);
        greyArrays[seg]->save(&buffer, "PNG"); // writes image into ba in PNG format
    }
    caches[newcache]->CalcMySize();
    cacheMutex.unlock();
}
