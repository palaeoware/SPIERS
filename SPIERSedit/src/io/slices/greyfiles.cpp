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
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QMutexLocker>
#include <QVector>

static std::function<void(const QString &)> s_segmentImageLoadFailedHandler; /// See setSegmentImageLoadFailedHandler()

void setSegmentImageLoadFailedHandler(const std::function<void(const QString &file)> &handler)
{
    s_segmentImageLoadFailedHandler = handler;
}

bool SimpleLoadGreyData(int fnum, int seg, QImage *greydata)
{
    const ProjectSlices slices = requireProject()->slices();
    return SimpleLoadGreyDataForFile(slices.fullFiles.at(fnum), seg, greydata);
}

bool SimpleLoadGreyDataForFile(const QString &fileName, int seg, QImage *greydata)
{
    int lastsep, lastdot;
    QString Fname = fileName;
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp = "/" + requireProject()->settingsFileName() + "/" + "s";
    QString t2 = QString::asprintf("%d_", seg + 1);
    temp.append(t2);
    temp.append(actfn);
    sfname.append(temp);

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
 * is the project's working folder name (requireProject()->settingsFileName()). With @p interactive
 * false (off the GUI thread) a file that will not load gives a blank image
 * instead of a dialog. Call with the project's slice cache mutex held.
 *
 **/
static void loadGreyInto(Project &project, const QString &workingFolder, bool interactive, int fnum, int seg, QImage *&slot)
{
    QList<Cache *> &Caches = project.sliceCache().entries;
    // Read the setting once: the settings dialog can change it at any time.
    const int compression = appSettings().cacheCompressionLevel();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    int i = project.sliceCache().indexOf(fnum);
    // A segment added since this entry was made has no slot yet
    if (i >= 0)
        while (Caches[i]->GreyData.count() <= seg) Caches[i]->GreyData.append(new CacheGreyData);

    if (i >= 0)
    {
        //qDebug()<<"Trying cache copy";
        //Use cache copy
        if (compression > 0)
        {
            //use PNG version
            //qDebug()<<"PNG";
            if (Caches[i]->GreyData[seg]->CompressedData)
            {
                if (slot == nullptr) slot = new QImage;
                slot->loadFromData(*(Caches[i]->GreyData[seg]->CompressedData));
                //qDebug()<<"ret from PNG";
                return;
            }
        }
        else //uncompressed
        {
            //qDebug()<<"uncom";
            if (Caches[i]->GreyData[seg]->Data) //there IS data
            {
                //A shallow copy: the first write to slot detaches it from the cache's image
                if (slot == nullptr) slot = new QImage;
                *slot = *(Caches[i]->GreyData[seg]->Data);
                //qDebug()<<"Got cached copy, returning";
                return;
            }

        }
        //qDebug()<<"Not cached";
        //Error("Cache error");
    }

    //qDebug()<<"Past cache";
    int lastsep, lastdot;
    QString Fname = slices.files.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp = "/" + workingFolder + "/" + "s";
    QString t2 = QString::asprintf("%d_", seg + 1);

    temp.append(t2);
    temp.append(actfn);
    sfname.append(temp);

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

        //qDebug()<<"Loading a file - "<<sfname;
        QFile f(sfname);
        //qDebug()<<"sfname"<<f.exists();
        if ((f.exists()))
        {
            if (slot == nullptr) slot = new QImage;

            bool r = slot->load(sfname);

            if ((!interactive || !s_segmentImageLoadFailedHandler) && (r == false || slot->isNull()))
            {
                //no dialogs off the GUI thread (or no GUI): give a blank image, and cache nothing
                *slot = QImage(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
                slot->fill(0);
                return;
            }
            //qDebug()<<"Loaded "<<sfname<<"- success is "<<r;
            //if it fails - just try again!
            while (r == false || slot->isNull())
            {
                //qDebug()<<"In warning";
                s_segmentImageLoadFailedHandler(sfname);
                r = slot->load(sfname);
                //qDebug()<<"Tried again, now OK. tbuff is "<<tbuff;
            }
        }
        else
        {
            // No file: an empty segment (every pixel 0), as missing masks and locks are
            if (slot == nullptr) slot = new QImage;
            *slot = QImage(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
            //set up the CLUT
            QVector <QRgb> clut(256);

            for (int i = 0; i < 256; i++)
                clut[i] = qRgb(i, i, i);
            slot->setColorTable(clut);
            slot->fill(0);
        }
    }

    //qDebug()<<"GCI2";
    int newcache = project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit()); //gets index (may be new) for this to be cached in
    //add new entries for segments
    while (Caches[newcache]->GreyData.count() <= seg) Caches[newcache]->GreyData.append(new CacheGreyData);

    if (compression == 0)
    {
//                qDebug()<<"Putting into cache... item "<<newcache;
        delete Caches[newcache]->GreyData[seg]->Data;
        Caches[newcache]->GreyData[seg]->Data = new QImage(*slot); //the cache's own (shallow) copy
//                qDebug()<<"Stashed OK";
    }
    else
    {
//                qDebug()<<"Putting into cache (compressed)... item "<<newcache;
        delete Caches[newcache]->GreyData[seg]->CompressedData;
        Caches[newcache]->GreyData[seg]->CompressedData = new QByteArray;
        QBuffer buffer(Caches[newcache]->GreyData[seg]->CompressedData);
        buffer.open(QIODevice::WriteOnly);
        slot->save(&buffer, "PNG"); // writes image into ba in PNG format
    }
    Caches[newcache]->CalcMySize();
}

void LoadGreyData(int fnum, int seg)
//Get info from segment file
{
    PixelBuffersLocker pixelsLocker;
    Project &project = *requireProject();
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QList<QImage *> &greyArrays = project.greyArrays();
    while (greyArrays.count() <= seg) greyArrays.append(static_cast<QImage *>(nullptr)); //put in a blank if we don't have enough!
    loadGreyInto(project, requireProject()->settingsFileName(), true, fnum, seg, greyArrays[seg]);
}

QImage ReadGreyForSlice(Project &project, const QString &workingFolder, int fnum, int seg)
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QImage *slot = nullptr;
    loadGreyInto(project, workingFolder, false, fnum, seg, slot);
    const QImage result = *slot;
    delete slot;
    return result;
}

void SimpleSaveGreyData(int fnum, int seg, QImage greydata)
{
    const ProjectSlices slices = requireProject()->slices();
    int lastsep, lastdot;
    QString Fname = slices.fullFiles.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp = "/" + requireProject()->settingsFileName() + "/" + "s";
    QString t2 = QString::asprintf("%d_", seg + 1);
    temp.append(t2);
    temp.append(actfn);
    sfname.append(temp);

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

void SaveGreyData(int fnum, int seg)
{
    PixelBuffersLocker pixelsLocker;
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    requireProject()->setFileDirty(fnum, true);

    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    int lastsep, lastdot;

    QString Fname = slices.files.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp = "/" + requireProject()->settingsFileName() + "/" + "s";
    QString t2 = QString::asprintf("%d_", seg + 1);
    temp.append(t2);
    temp.append(actfn);
    sfname.append(temp);
    if (requireProject()->fileUnreadable(Fname))
    {
        cacheMutex.unlock();
        return; // generated from the black stand-in for an unreadable source image: never written over the segment
    }

    //the file is written in the background (.bmp uncompressed, .png compressed)
    requireProject()->sliceWriter().writeImage(sfname, *greyArrays[seg], appSettings().fileCompressionLevel());

    //and insert into cache
    //qDebug()<<"GCI3";
    int newcache = GetCacheIndex(fnum); //gets index (may be new) for this to be cached in

    //Caching
    if (appSettings().cacheCompressionLevel() == 0)
    {
        //the cache keeps its own (shallow) copy of the project's grey array
        while (Caches[newcache]->GreyData.count() <= seg) Caches[newcache]->GreyData.append(new CacheGreyData);
        if (Caches[newcache]->GreyData[seg]->Data == nullptr) Caches[newcache]->GreyData[seg]->Data = new QImage;
        *(Caches[newcache]->GreyData[seg]->Data) = *greyArrays[seg];
    }
    else
    {
        //compressed storage - need to actually compress/store the data
        while (Caches[newcache]->GreyData.count() <= seg) Caches[newcache]->GreyData.append(new CacheGreyData);
        if (Caches[newcache]->GreyData[seg]->CompressedData)
            delete Caches[newcache]->GreyData[seg]->CompressedData;

        Caches[newcache]->GreyData[seg]->CompressedData = new QByteArray;
        QBuffer buffer(Caches[newcache]->GreyData[seg]->CompressedData);
        buffer.open(QIODevice::WriteOnly);
        greyArrays[seg]->save(&buffer, "PNG"); // writes image into ba in PNG format
    }
    Caches[newcache]->CalcMySize();
    cacheMutex.unlock();
}
