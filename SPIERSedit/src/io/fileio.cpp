/**
 * @file
 * Source: FileIO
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

#include "project/curve.h"
#include "io/fileio.h"
#include "app/failurereport.h"
#include "app/guistate.h"
#include "app/appsettings.h"
#include "app/globals.h"
#include "project/mask.h"
#include "ml/mlinterface.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "io/sourceimagenormalizer.h"
#include "io/spe/speformat.h"
#include "io/spe/speproject.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include "undo/undo.h"
#include <QImage>
#include <QRgb>
#include <QFile>
#include <QString>
#include <QVector>
#include <QDateTime>
#include <QThread>
#include <QBuffer>

#include <optional>

static std::function<QByteArray()> s_mlFeaturesForSaving;                    /// See setMlFeaturesForSaving()
static std::function<void()> s_settingsWriteHandler;                         /// See setSettingsWriteHandler()
static std::function<void(const QString &)> s_segmentImageLoadFailedHandler; /// See setSegmentImageLoadFailedHandler()

void setSettingsWriteHandler(const std::function<void()> &handler)
{
    s_settingsWriteHandler = handler;
}

void setMlFeaturesForSaving(const std::function<QByteArray()> &features)
{
    s_mlFeaturesForSaving = features;
}

void setSegmentImageLoadFailedHandler(const std::function<void(const QString &file)> &handler)
{
    s_segmentImageLoadFailedHandler = handler;
}


namespace {
QString speBackupDirectoryFor(const QString &fullSettingsFileName, const QString &settingsFileName)
{
    const QFileInfo fileInfo(fullSettingsFileName);
    return fileInfo.absolutePath() + "/" + settingsFileName + "_spe_backups";
}

void retainLatestPerBucket(
    const QList<QFileInfo> &files,
    QSet<QString> &keepPaths,
    QSet<QString> &claimedBuckets,
    const char *formatString,
    int maxCount)
{
    int kept = 0;
    for (const QFileInfo &fi : files)
    {
        const QDateTime ts = fi.lastModified();
        const QString bucket = ts.toString(QString::fromLatin1(formatString));
        if (bucket.isEmpty() || claimedBuckets.contains(bucket))
        {
            continue;
        }
        claimedBuckets.insert(bucket);
        keepPaths.insert(fi.absoluteFilePath());
        kept++;
        if (kept >= maxCount)
        {
            break;
        }
    }
}

void createTieredSpeBackup(const QString &fullSettingsFileName, const QString &settingsFileName)
{
    const QFileInfo sourceInfo(fullSettingsFileName);
    if (!sourceInfo.exists())
    {
        return;
    }

    const QString backupDirectoryPath =
        speBackupDirectoryFor(fullSettingsFileName, settingsFileName);
    QDir backupDir(backupDirectoryPath);
    if (!backupDir.exists() && !QDir().mkpath(backupDirectoryPath))
    {
        Message("Warning - unable to create SPE backup directory " + backupDirectoryPath);
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const QString stamp = now.toString("yyyyMMdd-HHmmss-zzz");
    const QString backupFileName = settingsFileName + "_" + stamp + ".spe";
    const QString backupFilePath = backupDir.filePath(backupFileName);
    if (!QFile::copy(fullSettingsFileName, backupFilePath))
    {
        Message("Warning - unable to create SPE backup file " + backupFilePath);
        return;
    }

    QList<QFileInfo> backups;
    const QFileInfoList entries = backupDir.entryInfoList(
                                      QStringList() << "*.spe",
                                      QDir::Files,
                                      QDir::Time);
    for (const QFileInfo &fi : entries)
    {
        if (fi.fileName().startsWith(settingsFileName + "_"))
        {
            backups.append(fi);
        }
    }

    QSet<QString> keepPaths;
    QSet<QString> claimedBuckets;

    // 1) Keep most recent 20 snapshots
    for (int i = 0; i < backups.count() && i < 20; i++)
    {
        keepPaths.insert(backups.at(i).absoluteFilePath());
    }

    // 2) Keep one snapshot per hour for up to 48 unique hours
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyMMddHH", 48);

    // 3) Keep one snapshot per day for up to 30 unique days
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyMMdd", 30);

    // 4) Keep one snapshot per ISO week for up to 12 unique weeks
    retainLatestPerBucket(backups, keepPaths, claimedBuckets, "yyyyWW", 12);

    for (const QFileInfo &fi : backups)
    {
        const QString filePath = fi.absoluteFilePath();
        if (!keepPaths.contains(filePath))
        {
            QFile::remove(filePath);
        }
    }
}
}

/// The slice cache memory limit from the Cache Memory setting
static qint64 cacheMemoryLimit()
{
    return static_cast<qint64>(appSettings().cacheMemoryMB()) * 1024 * 1024;
}

void InvalidateAllGreyCaches() //use after deleting a segment!
{
    QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
    requireProject()->sliceCache().invalidateGreyData();
}

void ClearCache() //use after deleting a segment and similar circs
{
    QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
    requireProject()->sliceCache().clear();
}

int CacheIndex(int fnum)
{
    return requireProject()->sliceCache().indexOf(fnum);
}

void CacheDebug(int i, QString message)
{
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    const ProjectSlices slices = requireProject()->slices();
    qDebug() << message << " cache#" << i << " fnum" << Caches[i]->Filenum << "=" << slices.files[Caches[i]->Filenum] << "Size" << Caches[i]->Size;
    qDebug() << "  ColCompressed " << Caches[i]->ColDataCompressed << " ColData" << Caches[i]->ColData;
    qDebug() << "  Locks" << Caches[i]->Locks << "  Masks" << Caches[i]->Masks;
    qDebug() << "  ColData" << Caches[i]->ColDataCompressed;
    for (int j = 0; j < Caches[i]->GreyData.count(); j++)
        qDebug() << "    GD " << j << " Comp " << Caches[i]->GreyData[j]->CompressedData << " Norm" << Caches[i]->GreyData[j]->Data;
}

int GetCacheIndex(int fnum)
{
    return requireProject()->sliceCache().obtainIndex(fnum, requireProject()->segmentCount(), cacheMemoryLimit());
}

void LoadAllData(int fnum)
//Load all info for currentfile into arrays
{
    const int segmentCount = requireProject()->segmentCount();
    int n;
    if (fnum < 0)
    {
        fnum += 10000;
        LoadColourData(fnum);

        for (n = 0; n < segmentCount; n++)
            LoadGreyData(fnum, n);

        LoadMasks(fnum);

        LoadLocks(fnum);
        return;
    }


    LoadColourData(fnum);

    for (n = 0; n < segmentCount; n++) LoadGreyData(fnum, n);

    LoadMasks(fnum);

    LoadLocks(fnum);

    return;
}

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
 * After @p path could not be read: whether to try again. The first time
 * the user is asked (reportReadFailure()); their going on without it marks
 * it unreadable in @p project, and later failures go on without asking.
 *
 **/
static bool retryRead(Project &project, const QString &path, const QString &message)
{
    if (project.fileUnreadable(path))
    {
        return false; // the user already chose to go on without it
    }
    switch (reportReadFailure(message))
    {
    case ReadFailureChoice::RetryNow:
        return true;
    case ReadFailureChoice::ContinueWithout:
        project.setFileUnreadable(path, true);
        return false;
    case ReadFailureChoice::NotAsked:
        return false;
    }
    return false;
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

bool SimpleLoadColourData(QString fname)
{
    PixelBuffersLocker pixelsLocker;
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectGeometry geometry = requireProject()->geometry();

    QImage Data;
    const bool read = readSourceImage(*requireProject(), fname, geometry, Data);
    normalizeIndexedSourceImage(Data);
    colourBuffer = Data;
    return read;
}
void LoadColourData(int fnum)
//Get info from colour file
{
    PixelBuffersLocker pixelsLocker;
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QImage &colourBuffer = requireProject()->colourArray();
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //check cache
    int i;
    if (appSettings().renderCache()) goto past;

    i = CacheIndex(fnum);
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

            int newcache = GetCacheIndex(fnum); //gets index (may be new) for this to be cached in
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

/*
void OldLoadGreyData(int fnum, int seg)
//Get info from segment file
{
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    {
        //check cache
        int i=CacheIndex(fnum);

        if (i>=0)
        {
            CacheDebug(i,"Found cache for this file (reload greys)");
            //Use cache copy
            if (Caches[i]->GreyData.count()>seg) //i.e. if there are enough entries - should always be true
                {
                    if (Caches[i]->GreyData[seg]>0) //i.e. if there's an object there - ditto
                    {
                        bool found=false;
                        if (Caches[i]->GreyData[seg]->Compressed==false && Caches[i]->GreyData[seg]->Data)  //not compressed, data exists
                        {
                            qDebug()<<"Loading a cached copy"<<GAdelete[seg]<<greyArrays[seg];
                            if (GAdelete[seg]) if (greyArrays[seg]) delete greyArrays[seg];
                            greyArrays[seg]->load(slices.files[fnum]);
                            greyArrays[seg] = Caches[i]->GreyData[seg]->Data;
                            Caches[i]->GreyData[seg]->Compressed=false;
                            GAdelete[i]=false;
                            found=true;
                            goto past;
                        }
                        else
                        if (Caches[i]->GreyData[seg]->Compressed==true && Caches[i]->GreyData[seg]->CompressedData)//compressed data
                        {
                            if (GAdelete[seg])  if (greyArrays[seg]) delete greyArrays[seg];
                            if (Caches[i]->GreyData[seg]->Data) delete Caches[i]->GreyData[seg]->Data;  //delete any uncomp data
                            greyArrays[seg]=new QImage;
                            greyArrays[seg]->loadFromData(*(Caches[i]->GreyData[seg]->CompressedData));
                            Caches[i]->GreyData[seg]->Compressed=true;
                            GAdelete[i]=true;
                            found=true;
                        }
                        if (found==false) goto past; //bodgy structure or what!
                    }
                     else goto past;
                } //isn't an entry after all
                else goto past;
        }
        else
        {
    past:  //so can get here with a valid cache entry but no grey file
            qDebug()<<"Didn't find cache entry, loading from disk";

            int lastsep, lastdot;
            QString Fname = slices.files.at(fnum);
            lastsep=Fname.lastIndexOf("\\");  //this is last separator in path
            lastdot=Fname.lastIndexOf(".");
            QString sfname=Fname.left(lastsep);
            QString actfn=Fname.mid(lastsep+1, lastdot-lastsep-1);
            QString temp = "/" + requireProject()->settingsFileName() + "/" + "s";
            QString t2 = QString::asprintf("%d_", seg + 1);
            temp.append(t2); temp.append(actfn);
            sfname.append(temp);

            if (QFile(sfname+".bmp").exists()) sfname+=".bmp";
            else if (QFile(sfname+".png").exists()) sfname+=".png";
            //Load it from disk
            QImage *Data;

            QFile f(sfname);
            if ((f.exists()))
            {
                Data = new QImage(sfname);
            }
            else
            {
                Data = new QImage(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
                //set up the CLUT
                QVector <QRgb> clut(256);

                for (int i=0; i<256; i++)
                    clut[i]=qRgb(i,i,i);
                Data->setColorTable(clut);
            }

            if (Data->isNull()) Error("Couldn't load segment image, oh dear!  " + sfname);
            greyArrays[seg] = Data; //assign to seg array

            //Store in cache
            int newcache=GetCacheIndex(fnum); //gets index (may be new) for this to be cached in
            //add new entries for segments

            if (appSettings().cacheCompressionLevel()==0)
            {
                //delete any compressed data
                if ( Caches[newcache]->GreyData[seg]->CompressedData) {qDebug()<<"Deleting some compressed data";delete Caches[newcache]->GreyData[seg]->CompressedData;}
                //shouldn't be any uncomp data at all!
                if (Caches[newcache]->GreyData[seg]->Data) {qDebug ("Found  data in loadgrey - shouldn't be any!"); delete Caches[newcache]->GreyData[seg]->Data;}

                Caches[newcache]->GreyData[seg]->Data= Data; //Store copy of this data
                GAdelete[seg]=false; //there's a cache copy of this, so don't delete it!
                Caches[newcache]->GreyData[seg]->Compressed=false;
            }
            else
            {
                //delete any uncompressed data - unless a grey array also points to it? A sanity check!
                if ( Caches[newcache]->GreyData[seg]->Data)
                {
                    for (int j=0; j<segmentCount; j++) if (greyArrays[j]==Caches[j]->GreyData[seg]->Data) goto past2;
                    delete Caches[newcache]->GreyData[seg]->Data;
                }//shouldn't be any uncomp data at all!
past2:
                if (Caches[newcache]->GreyData[seg]->CompressedData) Error ("Found  data in loadgrey(comp) - shouldn't be any!");

                Caches[newcache]->GreyData[seg]->CompressedData=new QByteArray;
                QBuffer buffer(Caches[newcache]->GreyData[seg]->CompressedData);
                buffer.open(QIODevice::WriteOnly);
                Data->save(&buffer, "PNG"); // writes image into ba in PNG format
                GAdelete[seg]=true; //there's no cache copy of this, so DO delete it when replacing!
                Caches[newcache]->GreyData[seg]->Compressed=true;
            }
            Caches[newcache]->CalcMySize();

        }
    }
    ProjectManager::legacyMutex().unlock();
}
*/
void WriteAllData(int fnum)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //save all data for this slice
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->Dirty) SaveGreyData(fnum, i);
        segments[i]->Dirty = false;
    }
    const bool masksWereDirty = requireProject()->masksDirty();
    if (masksWereDirty) SaveMasks(fnum);
    if (requireProject()->locksDirty()) SaveLocks(fnum);
    requireProject()->setMasksDirty(false);
    requireProject()->setLocksDirty(false);

//  for (int i=0; i<Caches.count(); i++)
//       CacheDebug(i,"");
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

/**
 *
 * Load the masks of slice @p fnum of @p project, from its slice cache or from
 * disk, into @p maskBuffer. @p workingFolder and @p interactive as for
 * loadGreyInto(). Call with the project's slice cache mutex held.
 *
 **/
/**
 *
 * Reads every mask number in @p masks that names no mask of the project
 * (fewer than @p maskCount masks: a damaged file, or masks from another
 * project) as mask 0. The display and the panels index the mask list by
 * these numbers.
 *
 **/
static void clampMaskNumbers(QByteArray &masks, int maskCount)
{
    const uchar *data = reinterpret_cast<const uchar *>(masks.constData());
    const qsizetype size = masks.size();
    for (qsizetype i = 0; i < size; i++)
    {
        if (data[i] >= maskCount)
        {
            uchar *writable = reinterpret_cast<uchar *>(masks.data()); // detaches only when something changes
            for (qsizetype j = i; j < size; j++)
            {
                if (writable[j] >= maskCount)
                {
                    writable[j] = 0;
                }
            }
            return;
        }
    }
}

static void loadMasksInto(Project &project, const QString &workingFolder, bool interactive, int fnum, QByteArray &maskBuffer)
{
    QList<Cache *> &Caches = project.sliceCache().entries;
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();

    //check cache
    int i = project.sliceCache().indexOf(fnum);
    if (i >= 0)
    {
        //Use cache copy
        if (Caches[i]->Masks != nullptr) //i.e. if there is a cached maskre enough entries
        {

            if (appSettings().cacheCompressionLevel() > 0)
            {
                maskBuffer = qUncompress(*(Caches[i]->Masks));
            }
            else
            {
                maskBuffer = *(Caches[i]->Masks);   //a physical copy
            }


        } //isn't an entry after all
        else goto past;
    }
    else
    {
past:  //so can get here with a valid cache entry but no grey file

        int lastsep, lastdot;

        QString Fname = slices.files.at(fnum);
        lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
        lastdot = Fname.lastIndexOf(".");
        QString sfname = Fname.left(lastsep);
        QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
        QString temp;
        temp.append("/" + workingFolder + "/m_");
        temp.append(actfn);
        temp.append(".bmp");
        sfname.append(temp);

        QFile file(sfname);
        QByteArray *m;
        m = new QByteArray;
        QByteArray pendingContents;
        if (project.sliceWriter().pendingBytes(sfname, &pendingContents))
        {
            *m = pendingContents; // its file is still queued: the queue has the latest
        }
        else if (!(file.exists()) || file.size() == 0)
        {
            m->resize(geometry.fwidth * geometry.fheight);
            for (int i = 0; i < geometry.fwidth * geometry.fheight; i++) (*m)[i] = 0;
        }
        else
        {
            const QString message = QStringLiteral("Could not read the masks file %1. Check it is not open in another program. If you continue without it, "
                                                   "this slice's masks show blank and are not saved until the file can be read again.").arg(sfname);
            while (!file.open(QIODevice::ReadOnly))
            {
                // No dialogs off the GUI thread: empty masks, cached nowhere
                if (!interactive || !retryRead(project, sfname, message))
                {
                    delete m;
                    maskBuffer = QByteArray(geometry.fwidth * geometry.fheight, 0);
                    return;
                }
            }
            if (interactive)
            {
                project.setFileUnreadable(sfname, false);
            }
            //Use read to read directly into the byte array
            *m = file.readAll();
        }
        if (m->size() == geometry.fwidth * geometry.fheight) //no compression
            maskBuffer = *m;
        else
        {
            maskBuffer = qUncompress(*m);
        }

        //Store a copy in cache
        //qDebug()<<"GCI4";
        int newcache = project.sliceCache().obtainIndex(fnum, project.segmentCount(), cacheMemoryLimit()); //gets index (may be new) for this to be cached in
        if (newcache != -1) if (Caches[newcache]->Masks != nullptr) delete  Caches[newcache]->Masks; //delete any old one


        //OK, compression scheme here - if I LOADED a compressed file, store in ram with this level (whatever it is)
        //Otherwise store the uncompressed version
        if (appSettings().cacheCompressionLevel() == 0)
        {
            Caches[newcache]->Masks = new QByteArray(maskBuffer);
            delete m;
        }
        else
        {
            if (m->size() != geometry.fwidth * geometry.fheight) //compressed file - stash it
            {
                Caches[newcache]->Masks = m;
            }
            else
            {
                //use existing compression array
                QByteArray *m2 = new QByteArray;
                *m2 = qCompress(*m, appSettings().cacheCompressionLevel());
                Caches[newcache]->Masks = m2;
                delete m;
            }
        }
        Caches[newcache]->CalcMySize();
    }
    clampMaskNumbers(maskBuffer, project.maskSettings().size());
}

void LoadMasks(int fnum)
//Load the masks as a byte array
{
    PixelBuffersLocker pixelsLocker;
    Project &project = *requireProject();
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    loadMasksInto(project, requireProject()->settingsFileName(), true, fnum, project.masks());
}

QByteArray ReadMasksForSlice(Project &project, const QString &workingFolder, int fnum)
{
    QMutexLocker<QRecursiveMutex> locker(&project.sliceCache().mutex());
    QByteArray masks;
    loadMasksInto(project, workingFolder, false, fnum, masks);
    return masks;
}

void SaveMasks(int fnum)
//Save the masks as a byte array
{
    PixelBuffersLocker pixelsLocker;
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QByteArray &maskBuffer = requireProject()->masks();
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setFileDirty(fnum, true);
    int lastsep, lastdot;

    QString Fname = slices.files.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/m_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);
    if (requireProject()->fileUnreadable(sfname))
    {
        cacheMutex.unlock();
        return; // the user went on without the file: the blank stand-in must never replace it
    }

    //the file is written in the background
    QByteArray *OutData;
    OutData = new QByteArray;
    if (appSettings().fileCompressionLevel() > 0)
    {
        *OutData = qCompress(maskBuffer, appSettings().fileCompressionLevel());
        requireProject()->sliceWriter().writeBytes(sfname, *OutData);
    }
    else requireProject()->sliceWriter().writeBytes(sfname, maskBuffer);

    //and insert into cache
    //qDebug()<<"GCI5";
    int newcache = GetCacheIndex(fnum); //gets index (may be new) for this to be cached in
    if (newcache != -1) if (Caches[newcache]->Masks != nullptr) delete  Caches[newcache]->Masks; //delete any old one

    //OK, work out what to do with compression
    if (appSettings().cacheCompressionLevel() == 0)
    {
        Caches[newcache]->Masks = new QByteArray(maskBuffer);
        delete OutData;
    }
    else if (appSettings().cacheCompressionLevel() > 0 && appSettings().cacheCompressionLevel() != appSettings().fileCompressionLevel())
    {
        //have to do my own compression
        Caches[newcache]->Masks = new QByteArray(qCompress(maskBuffer, appSettings().cacheCompressionLevel()));
        delete OutData;
    }
    else
    {
        //use existing compression array
        Caches[newcache]->Masks = OutData; //move pointer, no need to create new object at all
    }
    Caches[newcache]->CalcMySize();
    cacheMutex.unlock();
}

/**
 *
 * Writes @p contents to the working file @p path at once (not through the
 * background writer), asking the user (reportWriteFailure()) whether to try
 * again while it fails. @p kind names the file in the message ("masks").
 * Returns whether it was written.
 *
 **/
static bool writeWorkingFileNow(const QString &path, const QByteArray &contents, const QString &kind)
{
    for (;;)
    {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size())
        {
            return true;
        }
        const QString message = QStringLiteral("Could not write the %1 file %2. Check the disk has space and the file is not read-only. "
                                               "If you stop trying, this slice's %1 file is not updated.").arg(kind, path);
        if (reportWriteFailure(message, false) != WriteFailureChoice::RetryNow)
        {
            return false;
        }
    }
}

void SimpleSaveLocks(int fnum, QByteArray array)
{
    const ProjectSlices slices = requireProject()->slices();
    QString Fname = slices.fullFiles.at(fnum);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    int lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/l_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);

    const QByteArray contents = appSettings().fileCompressionLevel() > 0 ? qCompress(array, appSettings().fileCompressionLevel()) : array;
    if (writeWorkingFileNow(sfname, contents, QStringLiteral("locks")))
    {
        requireProject()->setFileUnreadable(sfname, false); // written whole: it holds what it should now
    }
}

void SimpleSaveMasks(int fnum, QByteArray array)
{
    const ProjectSlices slices = requireProject()->slices();
    QString Fname = slices.fullFiles.at(fnum);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    int lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/m_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);

    const QByteArray contents = appSettings().fileCompressionLevel() > 0 ? qCompress(array, appSettings().fileCompressionLevel()) : array;
    if (writeWorkingFileNow(sfname, contents, QStringLiteral("masks")))
    {
        requireProject()->setFileUnreadable(sfname, false); // written whole: it holds what it should now
    }
}


WorkingFileRead SimpleLoadLocks(int fnum, int expectedsize, QByteArray *array)
{
    const ProjectSlices slices = requireProject()->slices();
    int lastsep, lastdot;

    QString Fname = slices.fullFiles.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/l_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);

    QFile file(sfname);
    if (!(file.exists()) || file.size() == 0)
    {
        return WorkingFileRead::Missing;
    }
    else
    {
        const QString message = QStringLiteral("Could not read the locks file %1. Check it is not open in another program. If you continue without it, "
                                               "this slice's locks are taken as blank.").arg(sfname);
        while (!file.open(QIODevice::ReadOnly))
        {
            if (!retryRead(*requireProject(), sfname, message))
            {
                return WorkingFileRead::Unreadable;
            }
        }
        requireProject()->setFileUnreadable(sfname, false);
        //Use read to read directly into the byte array

        (*array) = file.readAll();//these are short ints irritatingly
    }
    if (array->size() != expectedsize) *array = qUncompress(*array);

    return WorkingFileRead::Read;
}

WorkingFileRead SimpleLoadMasks(int fnum, int expectedsize, QByteArray *array)
{
    const ProjectSlices slices = requireProject()->slices();
    return SimpleLoadMasksForFile(slices.fullFiles.at(fnum), expectedsize, array);
}

WorkingFileRead SimpleLoadMasksForFile(const QString &fileName, int expectedsize, QByteArray *array)
{
    int lastsep, lastdot;

    QString Fname = fileName;
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/m_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);

    QFile file(sfname);
    if (!(file.exists()) || file.size() == 0)
    {
        return WorkingFileRead::Missing;
    }
    else
    {
        const QString message = QStringLiteral("Could not read the masks file %1. Check it is not open in another program. If you continue without it, "
                                               "this slice's masks are taken as blank.").arg(sfname);
        while (!file.open(QIODevice::ReadOnly))
        {
            if (!retryRead(*requireProject(), sfname, message))
            {
                return WorkingFileRead::Unreadable;
            }
        }
        requireProject()->setFileUnreadable(sfname, false);
        //Use read to read directly into the byte array

        (*array) = file.readAll();//these are short ints irritatingly
    }

    if (array->size() != expectedsize) *array = qUncompress(*array);
    clampMaskNumbers(*array, requireProject()->maskSettings().size());
    return WorkingFileRead::Read;
}

void LoadLocks(int fnum)
//Load the locks as a byte array
{
    PixelBuffersLocker pixelsLocker;
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QByteArray &lockBuffer = requireProject()->locks();
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //qDebug()<<"LL";
    //check cache
    int i;
    if (appSettings().renderCache()) goto past;
    i = CacheIndex(fnum);
    if (i >= 0)
    {
        //Use cache copy
        if (Caches[i]->Locks != nullptr) //i.e. if there is a cached maskre enough entries
        {
            if (appSettings().cacheCompressionLevel() > 0)
            {
                lockBuffer = qUncompress(*(Caches[i]->Locks));
            }
            else
            {
                lockBuffer = *(Caches[i]->Locks);   //a physical copy
            }
        } //isn't an entry after all
        else goto past;
    }
    else
    {
past:  //so can get here with a valid cache entry but no grey file
        //qDebug()<<"Didn't find cache entry, loading from disk";

        int lastsep, lastdot;

        QString Fname = slices.files.at(fnum);
        lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
        lastdot = Fname.lastIndexOf(".");
        QString sfname = Fname.left(lastsep);
        QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
        QString temp;
        temp.append("/" + requireProject()->settingsFileName() + "/l_");
        temp.append(actfn);
        temp.append(".bmp");
        sfname.append(temp);

        QFile file(sfname);
        QByteArray *m;
        m = new QByteArray;
        QByteArray pendingContents;
        if (requireProject()->sliceWriter().pendingBytes(sfname, &pendingContents))
        {
            *m = pendingContents; // its file is still queued: the queue has the latest
        }
        else if (!(file.exists()) || file.size() == 0)
        {
            m->resize(geometry.fwidth * geometry.fheight * 2);
            for (int i = 0; i < (geometry.fwidth * geometry.fheight * 2); i++) (*m)[i] = 0;
            //qDebug()<<"H1";
        }
        else
        {
            const QString message = QStringLiteral("Could not read the locks file %1. Check it is not open in another program. If you continue without it, "
                                                   "this slice's locks show blank and are not saved until the file can be read again.").arg(sfname);
            while (!file.open(QIODevice::ReadOnly))
            {
                if (!retryRead(*requireProject(), sfname, message))
                {
                    delete m;
                    lockBuffer = QByteArray(geometry.fwidth * geometry.fheight * 2, 0); // cached nowhere
                    cacheMutex.unlock();
                    return;
                }
            }
            requireProject()->setFileUnreadable(sfname, false);
            //Use read to read directly into the byte array

            (*m) = file.readAll();//these are short ints irritatingly
            //qDebug()<<"H2";
        }

        //m is now locks data
        if (m->size() == geometry.fwidth * geometry.fheight * 2) //no compression
            lockBuffer = (*m);
        else
        {
            lockBuffer = qUncompress(*m);
        }

        if (!appSettings().renderCache())
        {
            //qDebug()<<"H3-storing";
            //Store a copy in cache
            //qDebug()<<"GCI6";
            int newcache = GetCacheIndex(fnum); //gets index (may be new) for this to be cached in
            if (newcache != -1) if (Caches[newcache]->Locks != nullptr) delete  Caches[newcache]->Locks; //delete any old one

            //OK, compression scheme here - if I LOADED a compressed file, store in ram with this level (whatever it is)
            //Otherwise store the uncompressed version
            if (appSettings().cacheCompressionLevel() == 0)
            {
                //qDebug()<<"H4";
                Caches[newcache]->Locks = new QByteArray(lockBuffer);
                delete m;
            }
            else
            {
                //qDebug()<<"H5";
                if (m->size() != geometry.fwidth * geometry.fheight * 2) //compressed file - stash it
                {
                    Caches[newcache]->Locks = m;
                    //qDebug()<<"H6";
                }
                else
                {
                    //use existing compression array
                    QByteArray *m2 = new QByteArray;
                    *m2 = qCompress(*m, appSettings().cacheCompressionLevel());
                    Caches[newcache]->Locks = m2;
                    delete m;
                    //qDebug()<<"H7";
                }
            }
            Caches[newcache]->CalcMySize();
        }
        else
        {
            //
            //qDebug()<<"H8";

            delete m;
        }
    }
    cacheMutex.unlock();

}

void SaveLocks(int fnum)
{
    PixelBuffersLocker pixelsLocker;
    QList<Cache *> &Caches = requireProject()->sliceCache().entries;
    QByteArray &lockBuffer = requireProject()->locks();
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    const ProjectSlices slices = requireProject()->slices();
    int lastsep, lastdot;

    QString Fname = slices.files.at(fnum);
    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    lastdot = Fname.lastIndexOf(".");
    QString sfname = Fname.left(lastsep);
    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
    QString temp;
    temp.append("/" + requireProject()->settingsFileName() + "/l_");
    temp.append(actfn);
    temp.append(".bmp");
    sfname.append(temp);
    if (requireProject()->fileUnreadable(sfname))
    {
        cacheMutex.unlock();
        return; // the user went on without the file: the blank stand-in must never replace it
    }

    //the file is written in the background
    QByteArray *OutData;
    OutData = new QByteArray;
    if (appSettings().fileCompressionLevel() > 0)
    {
        *OutData = qCompress(lockBuffer, appSettings().fileCompressionLevel());
        requireProject()->sliceWriter().writeBytes(sfname, *OutData);
    }
    else
        requireProject()->sliceWriter().writeBytes(sfname, lockBuffer);

    if (!appSettings().renderCache())
    {
        //Store a copy in cache
        //qDebug()<<"GCI7";
        int newcache = GetCacheIndex(fnum); //gets index (may be new) for this to be cached in
        if (newcache != -1) if (Caches[newcache]->Locks != nullptr) delete  Caches[newcache]->Locks; //delete any old one
        //OK, work out what to do with compression
        if (appSettings().cacheCompressionLevel() == 0)
        {
            Caches[newcache]->Locks = new QByteArray(lockBuffer);
            delete OutData;
        }
        else if (appSettings().cacheCompressionLevel() > 0 && appSettings().cacheCompressionLevel() != appSettings().fileCompressionLevel())
        {
            //have to do my own compression
            Caches[newcache]->Locks = new QByteArray(qCompress(lockBuffer, appSettings().cacheCompressionLevel()));
            delete OutData;
        }
        else
        {
            //use existing compression array
            Caches[newcache]->Locks = OutData; //move pointer, no need to create new object at all
        }
        Caches[newcache]->CalcMySize();
    }
    cacheMutex.unlock();
}


void ApplyDefaultSettings()
{
    requireProject()->setNotes(QString());
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.yaw = 0;
        display.pitch = 0;
        display.roll = 0;
    });
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.zsparsity = 1;
    });
    requireProject()->updateGeometry([](ProjectGeometry &geometry)
    {
        geometry.greyImage = false;
    });
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.stretches.clear();
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.showSlicePosition = false;
    });
    requireProject()->undoHistory().setStoringSuppressed(false);
    qDeleteAll(requireProject()->takeSegments());
    qDeleteAll(requireProject()->takeMaskSettings());
    qDeleteAll(requireProject()->takeCurves());
    qDeleteAll(requireProject()->takeOutputObjects());
    requireProject()->undoHistory().clear();
    requireProject()->setOutputObjectsCount(0);
    guiState().setLastMouseX(-1); //no cursor yet
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = true;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = 3;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = 100;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = 10;
    });
    //qDebug()<<"Done defaults";
    guiState().setGradientPreview(false);
    requireProject()->setCurrentFile(0);
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.zoom = 1;
        display.contrastMax = 255;
        display.contrastMin = 0;
        display.transparency = 0;
    });
    appSettings().setBackgroundCacheFilling(QThread::idealThreadCount() > 1);
    requireProject()->setSegmentCount(1);
    requireProject()->addSegment(new Segment("Default"));
    requireProject()->segments()[0]->Colour[0] = 255;
    requireProject()->segments()[0]->Colour[1] = 255;
    requireProject()->segments()[0]->Colour[2] = 255;


    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    requireProject()->setCurrentRightSegment(-2);
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 5;
        brushSettings.sizeY = brushSettings.size;
        brushSettings.sizeZ = brushSettings.size;
        brushSettings.brightenUp = 10;
        brushSettings.brightenDown = 10;
        brushSettings.brightenSoft = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = 10;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = 0;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = 5;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.lastTransparency = 0;
        display.showThreshold = true;
        display.showMasks = false;
        display.showSegments = false;
    });
    requireProject()->setSampleArraySize(0);
    requireProject()->setMaxUsedMask(0);
    requireProject()->addMaskSetting(new Mask("Background"));
    requireProject()->maskSettings()[0]->ForeColour[0] = 255;
    requireProject()->maskSettings()[0]->ForeColour[1] = 255;
    requireProject()->maskSettings()[0]->ForeColour[2] = 255;
    requireProject()->maskSettings()[0]->BackColour[0] = 0;
    requireProject()->maskSettings()[0]->BackColour[1] = 0;
    requireProject()->maskSettings()[0]->BackColour[2] = 0;
    requireProject()->maskSettings()[0]->Contrast = 4;

    requireProject()->setSelectedMask(0);
    requireProject()->setSelectedRightMask(0);
    requireProject()->setSelectedCurve(-1);
    requireProject()->setCurveCount(0);

    requireProject()->setPixPerMM(1);
    requireProject()->setSlicePerMM(1);
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.skewDown = 0;
        display.skewLeft = 0;
    });
    const int lastOutputFile = requireProject()->slices().fileCount - 1;
    requireProject()->updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
    {
        output.firstOutputFile = 0;
        output.lastOutputFile = lastOutputFile;
        output.maxTriangles = 4000;
        output.mirroring = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = false;
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = false;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = false;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesLocks = false;
    });

    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = false;
        options.segmentsLocked = false;
        options.curveMarkersAsCrosses = false;
    });
    requireProject()->updateOutputSettings([](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = 1;
        output.xyDownsample = 1;
        output.zDownsample = 1;
    });

    requireProject()->setMasksDirty(false);
    requireProject()->setLocksDirty(false);
    requireProject()->setCurvesDirty(false);
    requireProject()->setMasksUndoDirty(false);
    requireProject()->setLocksUndoDirty(false);
    requireProject()->setCurvesUndoDirty(false);


    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        panels.showGeneration = true;
        panels.showMasks = true;
        panels.showSegments = false;
        panels.showCurves = false;
        panels.showOutput = true;
        panels.showToolbox = true;
        panels.showSliceSelector = true;
        panels.histogramSelectedOnly = false;
        panels.showHistogram = false;
        panels.show3DPreview = true;
    });

    requireProject()->setMlFeatureList(QByteArray());
}


void DumpSettings()
//debugging version of write settings
{
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    const ProjectEditingOptions options = requireProject()->editingOptions();
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //Message("HERE");
    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    qDebug() << QString("SPIERSedit settings file");
    qDebug() << static_cast<int>(SPEFILEVERSION);
    qDebug() << requireProject()->settingsFileName();

    //Do all the simple stuff first
    qDebug() << requireProject()->fileNotes();
    qDebug() << slices.fileCount << requireProject()->currentFile() << geometry.cwidth << geometry.cheight;
    qDebug() << geometry.fwidth << geometry.fheight;
    qDebug() << static_cast<int>(display.zoom) << geometry.colMonoScale << display.transparency;
    qDebug() << display.contrastMin << display.contrastMax;
    qDebug() << generation.hiddenMasksLocked;
    qDebug() << brushSettings.segmentAppliesMasks;
    qDebug() << options.segmentsLocked;
    qDebug() << options.curveMarkersAsCrosses << options.curveShapeLocked;
    qDebug() << static_cast<int>(requireProject()->currentMode()) << requireProject()->currentSegment() << requireProject()->currentRightSegment();
    qDebug() << brushSettings.size << brushSettings.brightenUp << brushSettings.brightenDown;
    qDebug() << brushSettings.brightenSoft << display.lastTransparency << display.showThreshold << display.showMasks;
    qDebug() << display.showSegments << requireProject()->sampleArraySize() << maxUsedMask << requireProject()->selectedMask();
    qDebug() << requireProject()->selectedRightMask() << requireProject()->selectedCurve() << curveCount << outputObjectsCount;
    qDebug() << requireProject()->pixPerMM() << requireProject()->slicePerMM() << display.skewDown << display.skewLeft;
    const ProjectOutputSettings output = requireProject()->outputSettings();
    qDebug() << output.firstOutputFile << output.lastOutputFile << output.maxTriangles;
    qDebug() << generation.rangeHardFill << generation.rangeSelectedOnly << output.mirroring;
    qDebug() << output.pixelSensitivity << output.xyDownsample << output.zDownsample << brushSettings.square;

    //qDebug().writeRawData(SampleArray.data(),SampleArraySize*4);
    foreach (QString str, slices.files) qDebug() << str;

    //It seems there ARE no segments - just reading masks -
    foreach (class Segment *seg, segments)
    {
        qDebug() << seg->Name;
        //qDebug()<<"HERE";
        qDebug() << seg->Colour[0] << seg->Colour[1] << seg->Colour[2]; //r,g,b
        qDebug() << seg->LinPercent[0] << seg->LinPercent[1] << seg->LinPercent[2]; //r,g,b
        qDebug() << seg->LinGlobal << seg->LinInvert << seg->NeighbourBright << seg->NeighbourSparse;
        qDebug() << seg->NeighbourSingle << seg->PolyKall << seg->PolyOrder << seg->PolySparse;
        qDebug() << seg->PolyRetries << seg->PolyConverge << seg->PolyScale << seg->PolyContrast;
        qDebug() << seg->RangeBase << seg->RangeTop << seg->RangeGradient << seg->RangeCenter;
        //qDebug()<<"HERE";
        //for(n=0; n<10; n++) qDebug()<<seg->PolyRedConsts[n];
        //for(n=0; n<10; n++) qDebug()<<seg->PolyGreenConsts[n];
        //for(n=0; n<10; n++) qDebug()<<seg->PolyBlueConsts[n];
    }

    foreach (class Mask *m, maskSettings)
    {
        qDebug() << m->Name;
        qDebug() << m->ForeColour[0] << m->ForeColour[1] << m->ForeColour[2]; //r,g,b
        qDebug() << m->BackColour[0] << m->BackColour[1] << m->BackColour[2]; //r,g,b
        qDebug() << m->Show << m->Write << m->Contrast << m->Lock;
    }

    foreach (class Curve *c, curves)
    {
        qDebug() << c->Name;
        qDebug() << c->Colour[0] << c->Colour[1] << c->Colour[2]; //r,g,b
        qDebug() << c->Closed << c->Filled << c->Segment;
        //for (n=0; n<c->SplineCount; n++) qDebug()<<c->SplineX[n];
        //for (n=0; n<c->SplineCount; n++) qDebug()<<c->SplineY[n];
    }

    foreach (class OutputObject *o, outputObjects)
    {
        qDebug() << o->Name;
        qDebug() << o->Resample;
        qDebug() << o->Colour[0] << o->Colour[1] << o->Colour[2]; //r,g,b
        //for (n=0; n<o->ComponentCount; n++) qDebug()<<o->ComponentMasks[n];
        //for (n=0; n<o->ComponentCount; n++) qDebug()<<o->ComponentSegments[n];
        //qDebug() << o->ComponentCount;
        //for (n=0; n<o->CurveComponentCount; n++) qDebug()<<o->CurveComponents[n];
        //qDebug() << o->CurveComponentCount;
    }
}

void WriteSettings()
//Write Settings File
{
    if (s_settingsWriteHandler)
    {
        s_settingsWriteHandler(); // the notes, window layout and ML settings the window holds, into the project
    }
    // A saved project has its slices on disk too
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();

    QString Fname = slices.files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = Fname.left(lastsep);
    sfname.append("/" + requireProject()->settingsFileName() + ".spe");

    if (QFile::exists(sfname))
    {
        createTieredSpeBackup(sfname, requireProject()->settingsFileName());
    }

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly))
    {
        Message("Warning - can't open settings file " + requireProject()->settingsFileName() + " to write to");
        return;
    }
    QDataStream out(&file);
    setUpSpeStream(out);
    SpeData data = speDataFromProject(*requireProject());
    if (s_mlFeaturesForSaving)
    {
        data.mlFeatureList = s_mlFeaturesForSaving(); // the ML code's current features
    }
    writeSpe(out, data);
    file.close();
}

/**
 * @brief ReadSettings Read Settings File - QT version (i.e. the spe file)
 */
/**
 *
 * Reads the start of a settings file from @p in and checks it: the identifying
 * text, then a version this build can read. Shows a warning and returns false if
 * either is wrong. @p settingsName is the file name without folder or extension,
 * for the warning; @p version receives the version read.
 *
 **/
static bool ReadSettingsHeader(QDataStream &in, const QString &settingsName, int &version)
{
    if (!readSpeHeader(in, version))
    {
        Message("Warning - settings file " + settingsName + ".spe is not a valid SPIERSedit file");
        return false;
    }

    if (version > SPEFILEVERSION)
    {
        Message(
            "Error - settings file "
            + settingsName
            + ".spe was created by a newer SPIERSedit version ("
            + QString::number(version)
            + ") than this build supports ("
            + QString::number(static_cast<int>(SPEFILEVERSION))
            + "). Refusing to open this file.");
        return false;
    }
    return true;
}

/**
 *
 * Checks, before anything is changed, that @p fullPath is a settings file this
 * build can open: ReadSettings would refuse it part way through, after the open
 * project had been replaced. Shows the same warnings as ReadSettings.
 *
 **/
bool CheckSettingsFile(const QString &fullPath)
{
    const QString settingsName = QFileInfo(fullPath).completeBaseName();
    QFile file(fullPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open settings file " + settingsName + ".spe to read from");
        return false;
    }
    QDataStream in(&file);
    setUpSpeStream(in);
    int version = 0;
    return ReadSettingsHeader(in, settingsName, version);
}

void ReadSettings()
{
    guiState().setActive(false);

    // Initially SettingsFileName has full name and path
    const QString fullSettingsFileName = requireProject()->fullSettingsFileName();
    const int lastsep = qMax(fullSettingsFileName.lastIndexOf("\\"), fullSettingsFileName.lastIndexOf("/")); //this is last separator in path
    const QString speFolder = fullSettingsFileName.left(lastsep);
    const QString sfname = fullSettingsFileName.mid(lastsep + 1);
    requireProject()->setSettingsFileName(sfname.left(sfname.lastIndexOf(".")));
    QFile file(fullSettingsFileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open settings file " + requireProject()->settingsFileName() + ".spe to read from");
        return;
    }
    QDataStream in(&file);
    setUpSpeStream(in);

    //First header - check it has standard text, appropriate v number, then SettingsFileName=myname
    int version = 0;
    if (!ReadSettingsHeader(in, requireProject()->settingsFileName(), version)) return;

    // Read over the project as it is: what an older file does not reach keeps its value
    SpeData data = speDataFromProject(*requireProject());
    data.version = version;
    readSpe(in, data);
    file.close();
    if (data.settingsFileName != requireProject()->settingsFileName()) Message("Warning - settings file name has been changed (from " + data.settingsFileName + ") - it will be reset to " + requireProject()->settingsFileName() + ".spe when next saved");

    // At this point we assume the file is valid, so create a timestamped backup.
    createTieredSpeBackup(fullSettingsFileName, requireProject()->settingsFileName());

    applySpeData(*requireProject(), data, speFolder);
    guiState().setActive(true);
}
