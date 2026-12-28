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

static constexpr quint32 kCurveAutomationMagic =
    0x43415554; // "CAUT"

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

bool SimpleLoadColourData(QString fname)
{
    PixelBuffersLocker pixelsLocker;
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectGeometry geometry = requireProject()->geometry();

    QImage Data(fname); //load
    if (Data.isNull()) Error("Couldn't load source data file in SimpleLoadColourData " + fname);
    if (Data.width() != geometry.cwidth || Data.height() != geometry.cheight)
    {
        Error ("Source file has wrong dimensions - all source images dimensions need to be the same ");
    }

    int d = Data.format();
    if (d != QImage::Format_RGB32 && d != QImage::Format_ARGB32 && d != QImage::Format_Indexed8 && d != QImage::Format_Grayscale8)
        Error("File is not in a valid format");
    else
    {
        normalizeIndexedSourceImage(Data);
        colourBuffer = Data;
    }
    return true;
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

        QImage Data(slices.files.at(fnum)); //load
        if (Data.isNull())
            Error("Couldn't load source data file in LoadColourData: " + slices.files.at(fnum));
        if (Data.width() != geometry.cwidth || Data.height() != geometry.cheight)
        {
            Error ("Source file has wrong dimensions - all source images dimensions need to be the same ");
        }



        int d = Data.format();
        if (d != QImage::Format_RGB32 && d != QImage::Format_ARGB32 && d != QImage::Format_Indexed8 && d != QImage::Format_Grayscale8)
        {
            Error("File is not in a valid format");
        }
        else
        {
            normalizeIndexedSourceImage(Data);
            colourBuffer = Data;
        }

        if (!appSettings().renderCache())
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
            if (!file.open(QIODevice::ReadOnly))
            {
                if (!interactive)
                {
                    //no dialogs off the GUI thread: give empty masks, and cache nothing
                    delete m;
                    maskBuffer = QByteArray(geometry.fwidth * geometry.fheight, 0);
                    return;
                }
                Error("Can't open masks file");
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

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly)) Error("Can't open locks file for writing");

    QByteArray *OutData;
    OutData = new QByteArray;
    if (appSettings().fileCompressionLevel() > 0)
    {
        *OutData = qCompress(array, appSettings().fileCompressionLevel());
        file.write(OutData->data(), static_cast<qint64>(OutData->size()));
    }
    else file.write(array.data(), static_cast<qint64>(array.size()));
    delete OutData;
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

    QFile file(sfname);
    if (!file.open(QIODevice::WriteOnly)) Error("Can't open masks file for writing");

    QByteArray *OutData;
    OutData = new QByteArray;
    if (appSettings().fileCompressionLevel() > 0)
    {

        *OutData = qCompress(array, appSettings().fileCompressionLevel());

        file.write(OutData->data(), static_cast<qint64>(OutData->size()));
    }
    else
    {
        file.write(array.data(), static_cast<qint64>(array.size()));
    }
    delete OutData;
}


bool SimpleLoadLocks(int fnum, int expectedsize, QByteArray *array)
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
        return false;
    }
    else
    {
        if (!file.open(QIODevice::ReadOnly)) Error("Can't open locks file");
        //Use read to read directly into the byte array

        (*array) = file.readAll();//these are short ints irritatingly
    }
    if (array->size() != expectedsize) *array = qUncompress(*array);

    return true;
}

bool SimpleLoadMasks(int fnum, int expectedsize, QByteArray *array)
{
    const ProjectSlices slices = requireProject()->slices();
    return SimpleLoadMasksForFile(slices.fullFiles.at(fnum), expectedsize, array);
}

bool SimpleLoadMasksForFile(const QString &fileName, int expectedsize, QByteArray *array)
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
        return false;
    }
    else
    {
        if (!file.open(QIODevice::ReadOnly)) Error("Can't open masks file");
        //Use read to read directly into the byte array

        (*array) = file.readAll();//these are short ints irritatingly
    }

    if (array->size() != expectedsize) *array = qUncompress(*array);
    return true;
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
            if (!file.open(QIODevice::ReadOnly)) Error("Can't open locks file");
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


int GetShort(QDataStream *in, int &readErrors)
{
    qint16 val;
    * in >> val;
    if (in->status())
    {
        //qDebug() << "getshort" << in->status();
        readErrors++;
    }
    return static_cast<int>(val);
}

int GetInt(QDataStream *in, int &readErrors)
{
    qint32 val;
    *in >> val;           // extract int - hope endianness is correct!
    if (in->status())
    {
        //qDebug() << "getint" << in->status();
        readErrors++;
    }
    return val;
}

int GetBool(QDataStream *in, int &readErrors)
{
    qint16 val;
    *in >> val;           // extract int - hope endianness is correct!
    if (in->status())
    {
        //qDebug() << "getbool" << in->status();
        readErrors++;
    }
    if (val < 0) return true;
    else return false;
}

int GetVariantInt(QDataStream *in, int &readErrors)
{
    int test;
    test = GetShort(in, readErrors);
    if (test == 0)
    {
        if (in->status()) readErrors++;
        return 0;
    }
    else
    {
        test = GetShort(in, readErrors);
        if (in->status())
        {
            //qDebug() << "getvariantint" << in->status();
            readErrors++;
        };
        return test;
    }
}

double GetDouble(QDataStream *in, int &readErrors)
{
    double test;
    *in >> test;
    if (in->status())
    {
        //qDebug() << "getdouble" << in->status();
        readErrors++;
    };
    return test;
}

void GetBytes(QDataStream *in, char *ptr, int bytes, int &readErrors)
{
    in->readRawData(ptr, bytes);
    if (in->status())
    {
        //qDebug() << "getbytes" << in->status();
        readErrors++;
    };
    return;
}

QString GetString(QDataStream *in, int &readErrors)
//All strings have a double terminator - it's something <32 followed by 0.
//Nope, have found a case where it's a legitimate character followed by a 0!

{
    qint8 a;
    QString text = "";
    do
    {
        *in >> a;
        text.append(QChar::fromLatin1(char(a)));
    }
    while (a != 0);
    *in >> a;
    if (a == 0) //2nd 0 - lose first as well
    {
        text = text.left(text.size() - 1);
    }
    else
        //oops, we've read into next string
    {
        qint64 pos = in->device()->pos();
        in->device()->seek(pos - 1);
        text = text.left(text.size() - 2);
    }

    if (in->status())
    {
        //qDebug() << "getstring" << in->status();
        readErrors++;
    };
    return text;
}


void OldGetSettings(QDataStream *in, int tempint)
{
    Q_UNUSED(in);
    Q_UNUSED(tempint);
    Error("Import from this version of SPIERS not implemented - convert to most recent VB version, then try again");   //pass initial value
}
void GetSettingsMinus1(QDataStream *in)
{
    Q_UNUSED(in);
    Error("Import from this version of SPIERS (file version 1) not implemented - convert to most recent VB version, then try again");
}
void GetSettingsMinus2(QDataStream *in)
{
    Q_UNUSED(in);
    Error("Import from this version of SPIERS (file version 2) not implemented - convert to most recent VB version, then try again");
}
void GetSettingsMinus3(QDataStream *in)
{
    Q_UNUSED(in);
    Error("Import from this version of SPIERS (file version 3) not implemented at all, anywhere, sorry! I hope you never see this message...");
}
void GetSettingsMinus4(QDataStream *in)
{
    Q_UNUSED(in);
    Error("Import from this version of SPIERS (file version 4) not implemented - convert to most recent VB version, then try again");
}
void GetSettingsMinus5(QDataStream *in)
{
    Q_UNUSED(in);
    Error("Import from this version of SPIERS (file version 5) not implemented - convert to most recent VB version, then try again");
}

void GetSettingsMinus6(QDataStream *in)
{

    //Import from last VB version of SPIERS. This is a painful series of bodges, but if it works it works!
    int n, m, o;
    bool temp;
    QString stemp;
    int itemp;
    double dtemp;

    int readErrors = 0; /// Reads that went past the end of the file
    // A file that ends early (the user chose to import it anyway): a setting it does not
    // reach keeps its default, rather than the 0 the stream gives past the end
    auto reached = [in]()
    {
        return in->status() == QDataStream::Ok;
    };
    auto shortOr = [in, &readErrors](int fallback)
    {
        const int value = GetShort(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto intOr = [in, &readErrors](int fallback)
    {
        const int value = GetInt(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto boolOr = [in, &readErrors](bool fallback)
    {
        const bool value = GetBool(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto doubleOr = [in, &readErrors](double fallback)
    {
        const double value = GetDouble(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = shortOr(brushSettings.brightenUp);
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = shortOr(brushSettings.brightenDown);
    });
    requireProject()->setSegmentCount(shortOr(requireProject()->segmentCount()));

    //set up segment structures - clear any existing
    qDeleteAll(requireProject()->takeSegments());
    for (n = 0; n < requireProject()->segmentCount(); n++)
    {
        requireProject()->addSegment(new Segment(QString::asprintf("Segment %d", n + 1)));
    }


    //two dummys
    stemp = GetString(in, readErrors);
    stemp = GetString(in, readErrors);

    //get segment names
    for (n = 0; n < 8; n++)
    {
        stemp = GetString(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->Name = stemp;
    }

    //now seg colours - a 2D variant array - yuck! This seems to work...

    for (n = 0; n < 8; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->Colour[0] = itemp;
    }

    itemp = GetVariantInt(in, readErrors); //dummy - should be 0
    for (n = 0; n < 8; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->Colour[1] = itemp;
    }

    itemp = GetVariantInt(in, readErrors); //dummy - should be 0
    for (n = 0; n < 8; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->Colour[2] = itemp;
    }

    //now LinPercents
    for (n = 0; n < 8; n++)
        for (m = 0; m < 3; m++)
        {
            itemp = GetShort(in, readErrors);
            if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->LinPercent[m] = itemp;
        }


    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->LinGlobal = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        temp = GetBool(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->LinInvert = temp;
    }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->NeighbourBright = dtemp;
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetInt(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->NeighbourSparse = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        temp = GetBool(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->NeighbourSingle = temp;
    }


    const int sampleArraySize = GetInt(in, readErrors);
    QByteArray sampleArray(qMax(0, sampleArraySize) * 4, 0);
    GetBytes(in, sampleArray.data(), static_cast<int>(sampleArray.size()), readErrors); // past the end: none, one read error as before
    if (reached())
    {
        requireProject()->setSampleArraySize(sampleArraySize);
        requireProject()->setSampleArray(sampleArray);
    }

    //a dummy
    stemp = GetString(in, readErrors);

    //Now Masks!
    //First problem - MaxUsedMask (MasksCount) is NOT the first item, so
    //read all into local fixed size arrays - then do the object creation and copying
    //note that the 255 limit will have to stay - Masks array is bytes - so could actually create static arrays here! Will be simpler!
    //No, stick to dynamic.


    // Each value read from the file; where the file ends early, empty: the new mask's own
    std::optional<QString> MaskNames[256];
    std::optional<int> MaskForeColours[256][3];
    std::optional<int> MaskBackColours[256][3];
    std::optional<bool> MaskShow[256];
    std::optional<bool> MaskWrite[256];
    std::optional<int> MaskContrasts[256];
    std::optional<bool> MaskLock[256];

    for (n = 0; n < 255; n++) //Does only seem to want 255 - no idea why, but it works
    {
        stemp = GetString(in, readErrors);
        if (reached()) MaskNames[n] = stemp;
    }

    for (m = 0; m < 3; m++) for (n = 0; n < 256; n++)
        {
            itemp = GetInt(in, readErrors);
            if (reached()) MaskForeColours[n][m] = itemp;
        }
    for (m = 0; m < 3; m++) for (n = 0; n < 256; n++)
        {
            itemp = GetInt(in, readErrors);
            if (reached()) MaskBackColours[n][m] = itemp;
        }
    for (n = 0; n < 256; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskShow[n] = temp;
    }
    for (n = 0; n < 256; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskWrite[n] = temp;
    }
    for (n = 0; n < 256; n++)
    {
        itemp = GetShort(in, readErrors);
        if (reached()) MaskContrasts[n] = itemp;
    }
    for (n = 0; n < 256; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskLock[n] = temp;
    }

    requireProject()->setMaxUsedMask(shortOr(requireProject()->maxUsedMask()));
    requireProject()->setSelectedMask(shortOr(requireProject()->selectedMask()));
    requireProject()->setSelectedRightMask(shortOr(requireProject()->selectedRightMask()));

    //NOW we can put them into mask settings structure
    qDeleteAll(requireProject()->takeMaskSettings());
    for (n = 0; n <= requireProject()->maxUsedMask(); n++)
    {
        requireProject()->addMaskSetting(new Mask(QString::asprintf("Mask %d", n + 1)));
        Mask *mask = requireProject()->maskSettings()[n];
        if (MaskNames[n]) mask->Name = *MaskNames[n];
        for (m = 0; m < 3; m++) if (MaskForeColours[n][m]) mask->ForeColour[m] = *MaskForeColours[n][m]; //r,g,b
        for (m = 0; m < 3; m++) if (MaskBackColours[n][m]) mask->BackColour[m] = *MaskBackColours[n][m]; //r,g,b
        if (MaskShow[n]) mask->Show = *MaskShow[n];
        if (MaskWrite[n]) mask->Write = *MaskWrite[n];
        if (MaskContrasts[n]) mask->Contrast = *MaskContrasts[n];
        if (MaskLock[n]) mask->Lock = *MaskLock[n];
        //MasksSettings[n]->ListOrder=n;
    }

    //Next up is polynomial generation settings for segments.
    for (m = 0; m < 10; m++) for (n = 0; n < 8; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyRedConsts[m] = dtemp;
        }
    for (m = 0; m < 10; m++) for (n = 0; n < 8; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyGreenConsts[m] = dtemp;
        }
    for (m = 0; m < 10; m++) for (n = 0; n < 8; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyBlueConsts[m] = dtemp;
        }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyKall = dtemp;
    }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyOrder = static_cast<int>(dtemp);
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolySparse = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyRetries = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyConverge = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyScale = dtemp;
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->PolyContrast = itemp;
    }
    //all seems to work fine here... as if I care!

    //Curves. All easy I hope.
    requireProject()->setCurveCount(shortOr(requireProject()->curveCount()));
    //qDeleteAll(Curves.begin(), Curves.end());
    //Curves.clear();

    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files;
    }); //need this for appending a curve.... might do some harm later, so will clear it
    for (n = 0; n < requireProject()->curveCount(); n++)
    {
        requireProject()->addCurve(new Curve(QString::asprintf("Curve %d", n + 1)));
    }

    //a dummy - don't ask why
    stemp = GetString(in, readErrors);
    for (n = 0; n < 254; n++) //Does only seem to want 255 - no idea why, but it works
    {
        stemp = GetString(in, readErrors);
        if (n < requireProject()->curveCount() && reached()) requireProject()->curves()[n]->Name = stemp;
    }


    for (m = 0; m < 3; m++) for (n = 0; n < 255; n++) //There are 255 not 256 curves
        {
            itemp = GetInt(in, readErrors);
            if (n < requireProject()->curveCount() && reached()) requireProject()->curves()[n]->Colour[m] = itemp;
        }
    for (n = 0; n < 255; n++) //There are 255 not 256 curves
    {
        temp = GetBool(in, readErrors);
        if (n < requireProject()->curveCount() && reached()) requireProject()->curves()[n]->Closed = temp;
    }
    for (n = 0; n < 255; n++) //There are 255 not 256 curves
    {
        temp = GetBool(in, readErrors);
        if (n < requireProject()->curveCount() && reached()) requireProject()->curves()[n]->Filled = temp;
    }
    for (n = 0; n < 255; n++) //There are 255 not 256 curves
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->curveCount() && reached()) requireProject()->curves()[n]->Segment = itemp;
    }
    requireProject()->setSelectedCurve(shortOr(requireProject()->selectedCurve()));

    for (n = 0; n < requireProject()->curveCount(); n++) requireProject()->curves()[n]->ListOrder = n;

    //Now Output Objects. Again, need to buffer to local arrays.
    //Currently DON'T store any of these - not importing output objects
    int OutKeys[201];
    int OutResamples[201];
    Q_UNUSED(OutKeys);
    Q_UNUSED(OutResamples);


    for (n = 0; n < 201; n++)
        OutKeys[n] = GetShort(in, readErrors);
    for (n = 0; n < 201; n++)
        OutResamples[n] = GetShort(in, readErrors);


    itemp = GetShort(in, readErrors);

    qDeleteAll(requireProject()->takeOutputObjects());
    requireProject()->setOutputObjectsCount(0);

    //  for (n=0; n<OutputObjectsCount; n++)
//      {sstring.sprintf("Output Object %d",n+1); OutputObjects.append(new OutputObject(sstring));}

    //stash keys and resamples
    /*  for (n=0; n<requireProject()->outputObjectsCount(); n++)
        {
            requireProject()->outputObjects()[n]->Key=(uchar) OutKeys[n];
            requireProject()->outputObjects()[n]->Resample=(int) OutResamples[n];
        }
    */
    for (o = 0; o < 256; o++) for (m = 0; m < 8; m++) for (n = 0; n < 201; n++)
            {
                temp = GetBool(in, readErrors);
                /*      if (n<requireProject()->outputObjectsCount())
                        {
                            if (temp) //mask o and seg m are a pair for object n
                            {
                                requireProject()->outputObjects()[n]->ComponentMasks.append(o);
                                requireProject()->outputObjects()[n]->ComponentSegments.append(m);
                                requireProject()->outputObjects()[n]->ComponentCount++;
                            }
                            //OutputObjects[n]->ListOrder=n;

                        }
                */
            }

    requireProject()->setPixPerMM(doubleOr(requireProject()->pixPerMM()));
    requireProject()->setSlicePerMM(doubleOr(requireProject()->slicePerMM()));
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.skewDown = doubleOr(display.skewDown);
        display.skewLeft = doubleOr(display.skewLeft);
    });

    requireProject()->updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.lastOutputFile = shortOr(output.lastOutputFile);
        output.firstOutputFile = shortOr(output.firstOutputFile);
    });

    for (m = 0; m < 3; m++) for (n = 0; n < 201; n++)
        {
            itemp = GetShort(in, readErrors);
            if (n < requireProject()->outputObjectsCount()) requireProject()->outputObjects()[n]->Colour[m] = itemp;
        }

    temp = GetBool(in, readErrors); // show toolbox setting - don't keep
    temp = GetBool(in, readErrors); // show gen toolbox setting - don't keep
    //now some Zoom Mode stuff - ignore
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);

    //now some GUI settings - again ignore
    itemp = GetShort(in, readErrors); //Brush Mode
    itemp = GetShort(in, readErrors); //Mode
    itemp = GetShort(in, readErrors); //Square/round

    itemp = GetShort(in, readErrors); //Various menu checks
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors); //trans setting
    itemp = GetShort(in, readErrors); //position in dataset


    requireProject()->updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.maxTriangles = intOr(output.maxTriangles);
        if (output.maxTriangles < 5) output.maxTriangles = 2000;
    });


    //5 more booleans for menu state
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);

    //v4 now
    const int colMonoScale = shortOr(1); // not reached: no binning (a new project's 0 would divide by zero)
    requireProject()->updateGeometry([colMonoScale](ProjectGeometry &geometry)
    {
        geometry.colMonoScale = colMonoScale;
    });

    itemp = GetShort(in, readErrors); //allows for 0 base of RangeBases array - which appears to be an error
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->RangeBase = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->RangeTop = itemp;
    }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->RangeCenter = dtemp;
    }
    for (n = 0; n < 8; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < requireProject()->segmentCount() && reached()) requireProject()->segments()[n]->RangeGradient = dtemp;
    }

    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = boolOr(generation.rangeHardFill);
    });
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = boolOr(generation.rangeSelectedOnly);
    });


    //v5 now
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.contrastMin = shortOr(display.contrastMin);
        display.contrastMax = shortOr(display.contrastMax);
    });
    requireProject()->updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.zDownsample = shortOr(output.zDownsample);
        output.xyDownsample = shortOr(output.xyDownsample);
        output.pixelSensitivity = shortOr(output.pixelSensitivity);

        output.mirroring = boolOr(output.mirroring);
    });


    for (m = 0; m < 255; m++) for (n = 0; n < 201; n++) //out curves
        {
            temp = GetBool(in, readErrors);
            /*      if (temp) //curve m is in object n
                    {
                        requireProject()->outputObjects()[n]->CurveComponents.append(m);
                        requireProject()->outputObjects()[n]->CurveComponentCount++;
                    }
            */
        }

    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.stretches.clear();
        for (int i = 0; i <= slices.files.count(); i++) slices.stretches.append(i);

        slices.fullStretches = slices.stretches;
    });

    if (readErrors > 0)
    {
        QString Mess = QString::asprintf("Warning - %d read errors encountered in settings file", readErrors);
        Message(Mess);
        DumpSettings();
    }

//  qDebug()<<"Finished Import";
    return;
}

bool GetSettings(QDir srcdir)
//This is old Vb import one
{
    //returns false if it can't find a settings file
    int tempint;

    ApplyDefaultSettings(); //will be overridden by anything we can read in

    QString Fname = srcdir.canonicalPath() + "/" +  "settings.dat";

    //Files.at(CurrentFile);
    //int lastsep=Fname.lastIndexOf("\\");  //this is last separator in path
    //QString sfname=Fname.left(lastsep);
    //sfname.append("/"+SettingsFileName+"/settings.dat");

    QFile file(Fname);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("No settings file - using defaults");
        return false;
    }

    QDataStream in(&file);    // Set up the datastream object
    in.setByteOrder(QDataStream::LittleEndian);  //Windows is LE, so will keep ALL our datafiles LE
    int readErrors = 0; // the version field only: GetSettingsMinus6() counts its own
    tempint = GetShort(&in, readErrors);

    if (tempint >= 0) // '-1 or lower for future versions - this catches files predating file versioning system
    {
        OldGetSettings(&in, tempint); //pass initial value
        return true;
    }

    switch (tempint)
    {
    case -1:
        GetSettingsMinus1(&in);
        break;
    case -2:
        GetSettingsMinus2(&in);
        break;
    case -3:
        Error("ERROR - file version 3 not supported");
        break;
    case -4:
        GetSettingsMinus4(&in);
        break;
    case -5:
        GetSettingsMinus5(&in);
        break;
    case -6:
        GetSettingsMinus6(&in);
        break;
    default:
        QString temp = QString::asprintf("Settings file is version %d - too recent for this version of SPIERSedit, sorry!", tempint);
        Error(temp);
    }
    file.close();
    return true;
}

/**
 *
 * Whether the SPIERS 1.1 settings file @p fileName (version -6) ends before
 * everything GetSettingsMinus6() reads: it reads the file the same way, with
 * the same helpers in the same order, and keeps nothing. Import asks before
 * it changes anything (GetSettingsMinus6() would report read errors). False
 * for a file it cannot open or of another version: those have their own
 * messages.
 *
 **/
bool LegacySettingsEndEarly(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    QDataStream *in = &stream;
    int readErrors = 0;
    if (GetShort(in, readErrors) != -6) return false;

    auto shorts = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetShort(in, readErrors);
    };
    auto ints = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetInt(in, readErrors);
    };
    auto doubles = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetDouble(in, readErrors);
    };
    auto strings = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetString(in, readErrors);
    };
    auto variants = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetVariantInt(in, readErrors);
    };
    auto bools = shorts; // GetBool() reads a short

    shorts(3);                 // brighten up, down, segment count
    strings(2 + 8);            // two dummies, segment names
    variants(8 + 1 + 8 + 1 + 8); // segment colours
    shorts(8 * 3 + 8);         // linear percentages, global
    bools(8);                  // linear invert
    doubles(8);                // neighbour brightness
    ints(8);                   // neighbour sparseness
    bools(8);                  // neighbour single
    const int sampleArraySize = GetInt(in, readErrors);
    if (sampleArraySize > 0 && in->status() == QDataStream::Ok
            && in->skipRawData(sampleArraySize * 4) != sampleArraySize * 4)
    {
        readErrors++;
    }
    strings(1 + 255);          // dummy, mask names
    ints(3 * 256 * 2);         // mask colours
    bools(256 * 2);            // show, write
    shorts(256);               // contrast
    bools(256);                // lock
    shorts(3);                 // highest mask, selected masks
    doubles(3 * 10 * 8 + 8 + 8); // polynomial constants, Kall, order
    shorts(8 * 3);             // sparse, retries, converge
    doubles(8);                // scale
    shorts(8);                 // contrast
    shorts(1);                 // curve count
    strings(1 + 254);          // dummy, curve names
    ints(3 * 255);             // curve colours
    bools(255 * 2);            // closed, filled
    shorts(255 + 1);           // segment, selected curve
    shorts(201 * 2 + 1);       // output keys, resampling, count
    bools(256 * 8 * 201);      // output object components
    doubles(4);                // pixels and slices per mm, skews
    shorts(2 + 3 * 201);       // last and first output file, output colours
    bools(2);                  // toolbox settings
    shorts(5 + 3 + 6);         // zoom, brush and menu settings
    ints(1);                   // maximum triangles
    shorts(5);                 // menu settings
    shorts(2 + 8 + 8);         // colour scale, dummy, range base, top
    doubles(8 * 2);            // range centre, gradient
    bools(2);                  // range hard fill, selected only
    shorts(2 + 3);             // contrast, downsampling, pixel sensitivity
    bools(1 + 255 * 201);      // mirroring, output curves
    return readErrors > 0;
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
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    const ProjectEditingOptions options = requireProject()->editingOptions();
    const ProjectPanelSettings panels = requireProject()->panelSettings();
    // A saved project has its slices on disk too
    requireProject()->sliceWriter().flush();
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    //DumpSettings();

    int n;
    QString Fname = slices.files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString sfname = Fname.left(lastsep);
    sfname.append("/" + requireProject()->settingsFileName() + ".spe");
    QString dummy;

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
    out.setVersion(QDataStream::Qt_4_3);
    out.setByteOrder(QDataStream::LittleEndian);

    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    out << QString("SPIERSedit settings file");
    out << static_cast<int>(SPEFILEVERSION);
    out << requireProject()->settingsFileName();

    //Do all the simple stuff first
    out << requireProject()->fileNotes();

    out << (int)slices.fullFiles.count();

    out << requireProject()->currentFile() << geometry.cwidth << geometry.cheight;
    out << geometry.fwidth << geometry.fheight;
    out << static_cast<int>(display.zoom) << geometry.colMonoScale << display.transparency;
    out << display.contrastMin << display.contrastMax;
    out << generation.hiddenMasksLocked;
    out << brushSettings.segmentAppliesMasks;
    out << options.segmentsLocked;
    out << options.curveMarkersAsCrosses << options.curveShapeLocked;
    out << static_cast<int>(requireProject()->currentMode()) << requireProject()->currentSegment() << requireProject()->currentRightSegment();
    out << brushSettings.size << brushSettings.brightenUp << brushSettings.brightenDown;
    out << brushSettings.brightenSoft << display.lastTransparency << display.showThreshold << display.showMasks;
    out << display.showSegments << requireProject()->sampleArraySize() << maxUsedMask << requireProject()->selectedMask();
    out << requireProject()->selectedRightMask() << requireProject()->selectedCurve() << curveCount << outputObjectsCount;
    out << requireProject()->pixPerMM() << requireProject()->slicePerMM() << display.skewDown << display.skewLeft;
    const ProjectOutputSettings output = requireProject()->outputSettings();
    out << output.firstOutputFile << output.lastOutputFile << output.maxTriangles;
    out << generation.rangeHardFill << generation.rangeSelectedOnly << output.mirroring;
    out << output.pixelSensitivity << output.xyDownsample << output.zDownsample << brushSettings.square;
    out << segmentCount;

    const QByteArray sampleArray = requireProject()->sampleArray();
    out.writeRawData(sampleArray.constData(), requireProject()->sampleArraySize() * 4);

    foreach (QString str, slices.fullFiles) out << str;

    foreach (class Segment *seg, segments)
    {
        out << seg->Name;
        out << seg->Colour[0] << seg->Colour[1] << seg->Colour[2]; //r,g,b
        out << seg->LinPercent[0] << seg->LinPercent[1] << seg->LinPercent[2]; //r,g,b
        out << seg->LinGlobal << seg->LinInvert << seg->NeighbourBright << seg->NeighbourSparse;
        out << seg->NeighbourSingle << seg->PolyKall << static_cast<double>(seg->PolyOrder) << seg->PolySparse;
        out << seg->PolyRetries << seg->PolyConverge << seg->PolyScale << seg->PolyContrast;
        out << seg->RangeBase << seg->RangeTop << seg->RangeGradient << seg->RangeCenter;
        for (n = 0; n < 10; n++) out << seg->PolyRedConsts[n];
        for (n = 0; n < 10; n++) out << seg->PolyGreenConsts[n];
        for (n = 0; n < 10; n++) out << seg->PolyBlueConsts[n];
        out << seg->ListOrder;
        out << seg->Locked;
        out << seg->Activated;
    }

    foreach (class Mask *m, maskSettings)
    {
        out << m->Name;
        out << m->ForeColour[0] << m->ForeColour[1] << m->ForeColour[2]; //r,g,b
        out << m->BackColour[0] << m->BackColour[1] << m->BackColour[2]; //r,g,b
        out << m->Show << m->Write << m->Contrast << m->Lock;
        out << m->ListOrder;
    }

    foreach (class Curve *c, curves)
    {
        out << c->Name;
        out << c->Colour[0] << c->Colour[1] << c->Colour[2]; //r,g,b
        out << c->Closed << c->Filled << c->Segment;
        out << c->ListOrder;
        //now the hard stuff
        for (int i = 0; i < (int)slices.fullFiles.count(); i++)
        {
            out << c->SplinePoints[i]->Count;
            for (int k = 0; k < (c->SplinePoints[i]->Count); k++)
            {
                out << c->SplinePoints[i]->X[k];
                out << c->SplinePoints[i]->Y[k];
            }
        }
    }

    foreach (class OutputObject *o, outputObjects)
    {
        out << o->Name;
        out << o->Resample;
        out << o->Colour[0] << o->Colour[1] << o->Colour[2]; //r,g,b
        out << (int)o->ComponentMasks.count();
        out << (int) o->ComponentSegments.count();
        out << (int)o->CurveComponents.count();
        for (n = 0; n < (int)o->ComponentMasks.count(); n++) out << o->ComponentMasks[n];
        for (n = 0; n < (int)o->ComponentSegments.count(); n++) out << o->ComponentSegments[n];
        for (n = 0; n < (int)o->CurveComponents.count(); n++) out << o->CurveComponents[n];
        out << o->ListOrder;
        out << o->IsGroup;
        out << o->Parent;
        out << o->Key;
        out << o->Show;
        out << o->Merge;
    }

    out << requireProject()->windowLayout();

    out << panels.showGeneration;
    out << panels.showMasks;
    out << panels.showSegments;
    out << panels.showCurves;
    out << panels.showOutput;
    out << panels.showToolbox;
    out << panels.showSliceSelector;

    //new - check available on reload
    out << panels.showHistogram;
    out << panels.histogramSelectedOnly;
    out << options.curveShapeLocked;
    out << options.masksMoveBack;
    out << options.masksMoveForward;
    out << panels.showInfo;
    out << display.zoom;

    out << display.showSlicePosition;
    for (int i = 0; i < (int)slices.fullStretches.count(); i++)
        out << slices.fullStretches[i];
    out << slices.zsparsity;
    out << brushSettings.threeD;
    out <<  brushSettings.sizeY;
    out <<  brushSettings.sizeZ;
    out <<  display.yaw;
    out <<  display.pitch;
    out <<  display.roll;
    out << requireProject()->notes();

    out << generation.lceBoost;
    out << generation.lceRadius;
    out << generation.lceAdjust;

    out << generation.radialCentreX;
    out << generation.radialCentreY;
    out << generation.radialRadius;
    out << generation.radialAdjust;

    out << generation.gradientDensity;
    out << generation.gradientMaxDist;
    out << generation.gradientMaxDistValue;
    out << generation.gradientMinDist;
    out << generation.gradientMinDistValue;

    //ML stuff
    out << brushSettings.segmentAppliesLocks;
    // A value not known (no GUI has set it) is written as the controls' default
    const ProjectMLSettings mlSettings = requireProject()->mlSettings();
    out << mlSettings.incrementalSampling.value_or(false);
    out << mlSettings.samplePercent.value_or(100);
    out << mlSettings.treeDepth.value_or(10);
    out << mlSettings.treeCount.value_or(50);
    out << mlSettings.minSampleCount.value_or(2);

    out << (s_mlFeaturesForSaving ? s_mlFeaturesForSaving() : requireProject()->mlFeatureList());

    out << panels.show3DPreview;

    // Appended in SPE version 4 so older readers can still consume all
    // traditional curve geometry before ignoring this extension.
    out << kCurveAutomationMagic;
    out << static_cast<quint32>(curves.size());
    for (const Curve *curve : curves)
    {
        out << curve->AutomaticallyInterpolated;
        out << curve->AutomaticStartSlice;
        out << curve->AutomaticEndSlice;
        out << static_cast<quint32>(
                curve->SplinePoints.size());
        for (const PointList *points : curve->SplinePoints)
            out << points->Fixed;
    }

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
    QString header;
    in >> header;
    if (header != "SPIERSedit settings file")
    {
        Message("Warning - settings file " + settingsName + ".spe is not a valid SPIERSedit file");
        return false;
    }

    in >> version;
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
    in.setVersion(QDataStream::Qt_4_3);
    in.setByteOrder(QDataStream::LittleEndian);
    int version = 0;
    return ReadSettingsHeader(in, settingsName, version);
}

void ReadSettings()
{

    guiState().setActive(false);

    // Initially SettingsFileName has full name and path
    QString dummy;
    int version, dummy_int;
    int n, i;
    double dummy_double;
    QString path = requireProject()->fullSettingsFileName().left(qMax(requireProject()->fullSettingsFileName().lastIndexOf("\\"), requireProject()->fullSettingsFileName().lastIndexOf("/")));
    QFile file(requireProject()->fullSettingsFileName());

    int lastsep = qMax(requireProject()->fullSettingsFileName().lastIndexOf("\\"), requireProject()->fullSettingsFileName().lastIndexOf("/")); //this is last separator in path
    QString sfname = requireProject()->fullSettingsFileName().mid(lastsep + 1);
    int lastsep2 = sfname.lastIndexOf("."); //this is last separator in path
    requireProject()->setSettingsFileName(sfname.left(lastsep2));
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open settings file " + requireProject()->settingsFileName() + ".spe to read from");
        return;
    }
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_4_3);
    in.setByteOrder(QDataStream::LittleEndian);

    //First header - check it has standard text, appropriate v number, then SettingsFileName=myname
    if (!ReadSettingsHeader(in, requireProject()->settingsFileName(), version)) return;

    in >> dummy;
    if (dummy != requireProject()->settingsFileName()) Message("Warning - settings file name has been changed (from " + dummy + ") - it will be reset to " + requireProject()->settingsFileName() + ".spe when next saved");


    // At this point we assume the file is valid, so create a timestamped backup.
    createTieredSpeBackup(requireProject()->fullSettingsFileName(), requireProject()->settingsFileName());

    //Do all the simple stuff first
    QString fileNotes;
    in >> fileNotes;
    requireProject()->setFileNotes(fileNotes);
    int sourceWidth = 0;
    int sourceHeight = 0;
    int fileCount = 0;
    int currentFile = 0;
    in >> fileCount >> currentFile >> sourceWidth >> sourceHeight;
    requireProject()->setCurrentFile(currentFile);
    requireProject()->updateSlices([fileCount](ProjectSlices &slices)
    {
        slices.fileCount = fileCount;
    });
    int fileWidth = 0;
    int fileHeight = 0;
    in >> fileWidth >> fileHeight;
    int colMonoScale = 0;
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        in >> dummy_int >> colMonoScale >> display.transparency;
    });
    requireProject()->updateGeometry([sourceWidth, sourceHeight, fileWidth, fileHeight, colMonoScale](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.colMonoScale = colMonoScale;
        geometry.fwidth = fileWidth;
        // Kept in step with fwidth here so no reader sees a new width with the
        // previous project's row stride (the old code left fwidth4 until
        // SetUpGUIFromSettings recalculated it).
        geometry.fwidth4 = ProjectGeometry::paddedWidth(fileWidth);
        geometry.fheight = fileHeight;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        in >> display.contrastMin >> display.contrastMax;
    });

    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        in >> generation.hiddenMasksLocked;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        in >> brushSettings.segmentAppliesMasks;
    });
    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        in >> options.segmentsLocked; //this no longer used
        in >> options.curveMarkersAsCrosses >> options.curveShapeLocked;
    });
    int currentModeRead = 0;
    int currentSegmentRead = 0;
    int currentRightSegmentRead = 0;
    in >> currentModeRead >> currentSegmentRead >> currentRightSegmentRead;
    requireProject()->setCurrentMode(static_cast<EditMode>(currentModeRead));
    requireProject()->setCurrentSegment(currentSegmentRead);
    requireProject()->setCurrentRightSegment(currentRightSegmentRead);

    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        in >> brushSettings.size >> brushSettings.brightenUp >> brushSettings.brightenDown;
    });

    int brightenSoftRead = 0;
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        in >> brightenSoftRead >> display.lastTransparency >> display.showThreshold >> display.showMasks;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenSoft = brightenSoftRead;
    });
    int sampleArraySize = 0;
    int maxUsedMaskRead;
    int selectedMaskRead = 0;
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        in >> display.showSegments >> sampleArraySize >> maxUsedMaskRead >> selectedMaskRead;
    });
    requireProject()->setSelectedMask(selectedMaskRead);
    requireProject()->setMaxUsedMask(maxUsedMaskRead);
    requireProject()->setSampleArraySize(sampleArraySize);
    int curveCountRead;
    int outputObjectsCountRead;
    int selectedRightMaskRead = 0;
    int selectedCurveRead = 0;
    in >> selectedRightMaskRead >> selectedCurveRead >> curveCountRead >> outputObjectsCountRead;
    requireProject()->setSelectedRightMask(selectedRightMaskRead);
    requireProject()->setSelectedCurve(selectedCurveRead);
    requireProject()->setCurveCount(curveCountRead);
    requireProject()->setOutputObjectsCount(outputObjectsCountRead);

    double pixPerMM = 0.0;
    double slicePerMM = 0.0;
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        in >> pixPerMM >> slicePerMM >> display.skewDown >> display.skewLeft;
    });
    requireProject()->setPixPerMM(pixPerMM);
    requireProject()->setSlicePerMM(slicePerMM);
    ProjectOutputSettings output = requireProject()->outputSettings();
    in >> output.firstOutputFile >> output.lastOutputFile >> output.maxTriangles;

    bool rangeHardFillRead = false;
    bool rangeSelectedOnlyRead = false;
    in >> rangeHardFillRead >> rangeSelectedOnlyRead >> output.mirroring;
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = rangeHardFillRead;
        generation.rangeSelectedOnly = rangeSelectedOnlyRead;
    });
    bool squareRead = false;
    in >> output.pixelSensitivity >> output.xyDownsample >> output.zDownsample >> squareRead;
    requireProject()->setOutputSettings(output);
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = squareRead;
    });

    int segmentCountRead;
    in >> segmentCountRead;
    requireProject()->setSegmentCount(segmentCountRead);

    //return;
    //Read sample array
    QByteArray sampleArray = requireProject()->sampleArray();
    sampleArray.resize(requireProject()->sampleArraySize() * 4);
    in.readRawData(sampleArray.data(), requireProject()->sampleArraySize() * 4);
    requireProject()->setSampleArray(sampleArray);

    //Read Filenames
    QStringList readFiles;

    for (n = 0; n < requireProject()->slices().fileCount; n++)
    {
        in >> dummy;

        dummy = path + dummy.mid(qMax(dummy.lastIndexOf("\\"), dummy.lastIndexOf("/")));
        //RJG - Linux doesn't like backslashes - leads to accoasional, odd errors with cache when moving windows -->linux
        dummy.replace("\\", "/");

        readFiles.append(dummy);
    }

    //fix path if necessary
    requireProject()->updateSlices([&readFiles](ProjectSlices &slices)
    {
        slices.files = readFiles;
        slices.fullFiles = readFiles; //back it up - needed for curve import
    });

    //Segments
    qDeleteAll(requireProject()->takeSegments());

    Segment *seg;
    for (i = 0; i < requireProject()->segmentCount(); i++)
    {
        seg = new Segment("Default");
        requireProject()->addSegment(seg);
        in >> seg->Name;
        in >> seg->Colour[0] >> seg->Colour[1] >> seg->Colour[2]; //r,g,b
        in >> seg->LinPercent[0] >> seg->LinPercent[1] >> seg->LinPercent[2]; //r,g,b
        in >> seg->LinGlobal >> seg->LinInvert >> seg->NeighbourBright >> seg->NeighbourSparse;
        in >> seg->NeighbourSingle >> seg->PolyKall >> dummy_double >> seg->PolySparse;
        seg->PolyOrder = qRound(dummy_double);
        in >> seg->PolyRetries >> seg->PolyConverge >> seg->PolyScale >> seg->PolyContrast;
        in >> seg->RangeBase >> seg->RangeTop >> seg->RangeGradient >> seg->RangeCenter;
        for (n = 0; n < 10; n++) in >> seg->PolyRedConsts[n];
        for (n = 0; n < 10; n++) in >> seg->PolyGreenConsts[n];
        for (n = 0; n < 10; n++) in >> seg->PolyBlueConsts[n];
        in >> seg->ListOrder;
        in >> seg->Locked;
        in >> seg->Activated;
    }

    //Masks
    qDeleteAll(requireProject()->takeMaskSettings());
    Mask *m;
    for (i = 0; i <= requireProject()->maxUsedMask(); i++)
    {
        m = new Mask("Default");
        requireProject()->addMaskSetting(m);
        in >> m->Name;
        in >> m->ForeColour[0] >> m->ForeColour[1] >> m->ForeColour[2]; //r,g,b
        in >> m->BackColour[0] >> m->BackColour[1] >> m->BackColour[2]; //r,g,b

        //deal with bug in early versions that wrote out very large values for 3rd colour
        if (m->BackColour[2] > 255) m->BackColour[2] = 255;
        if (m->ForeColour[2] > 255) m->ForeColour[2] = 255;
        in >> m->Show >> m->Write >> m->Contrast >> m->Lock;
        in >> m->ListOrder;
    }

    qDeleteAll(requireProject()->takeCurves());
    Curve *c;

    for (i = 0; i < requireProject()->curveCount(); i++)
    {
        c = new Curve("Default");
        requireProject()->addCurve(c);
        in >> c->Name;
        in >> c->Colour[0] >> c->Colour[1] >> c->Colour[2]; //r,g,b
        //deal with bug in early versions that wrote out very large values for 3rd colour
        if (c->Colour[2] > 255) c->Colour[2] = 255;
        in >> c->Closed >> c->Filled >> c->Segment;
        in >> c->ListOrder;

        //now the hard stuff
        for (int j = 0; j < requireProject()->slices().files.count(); j++)
        {
            in >> c->SplinePoints[j]->Count;
            for (int k = 0; k < (c->SplinePoints[j]->Count); k++)
            {
                double dummy;
                in >> dummy;
                c->SplinePoints[j]->X.append(dummy);
                in >> dummy;
                c->SplinePoints[j]->Y.append(dummy);
            }
        }
    }

    //OutputObjects
    qDeleteAll(requireProject()->takeOutputObjects());
    OutputObject *o;
    for (i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        o = new OutputObject("Default");
        requireProject()->addOutputObject(o);
        in >> o->Name;
        in >> o->Resample;
        in >> o->Colour[0] >> o->Colour[1] >> o->Colour[2]; //r,g,b
        o->ComponentMasks.clear();
        o->ComponentSegments.clear();
        o->CurveComponents.clear();
        int cmcount;
        int cscount;
        int cccount;
        in >> cmcount;
        in >> cscount;
        in >> cccount;
        for (n = 0; n < cmcount; n++)
        {
            in >> dummy_int;
            o->ComponentMasks.append(dummy_int);
        }
        for (n = 0; n < cscount; n++)
        {
            in >> dummy_int;
            o->ComponentSegments.append(dummy_int);
        }
        for (n = 0; n < cccount; n++)
        {
            in >> dummy_int;
            o->CurveComponents.append(dummy_int);
        }
        in >> o->ListOrder;
        in >> o->IsGroup;
        in >> o->Parent;
        in >> o->Key;
        in >> o->Show;
        in >> o->Merge;
    }

    QByteArray layout;
    in >> layout;
    requireProject()->setWindowLayout(layout); // SetUpGUIFromSettings() restores it

    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        in >> panels.showGeneration;
        in >> panels.showMasks;
        in >> panels.showSegments;
        in >> panels.showCurves;
        in >> panels.showOutput;
        in >> panels.showToolbox;
        in >> panels.showSliceSelector;
    });

    //new - check available on reload
    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        if (!in.atEnd()) in >> panels.showHistogram;
        if (!in.atEnd()) in >> panels.histogramSelectedOnly;
    });
    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        if (!in.atEnd()) in >> options.curveShapeLocked;
        if (!in.atEnd()) in >> options.masksMoveBack;
        if (!in.atEnd()) in >> options.masksMoveForward;
    });
    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        if (!in.atEnd()) in >> panels.showInfo;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        if (!in.atEnd()) in >> display.zoom;
        if (!in.atEnd()) in >> display.showSlicePosition;
    });
    QList<double> readStretches;
    if (!in.atEnd())
        for (int i = 0; i < requireProject()->slices().fileCount; i++)
        {
            in >> dummy_double;
            readStretches.append(dummy_double);
        }
    requireProject()->updateSlices([&readStretches](ProjectSlices &slices)
    {
        slices.fullStretches = readStretches;
    });

    // Fix for zoom factors that are wrongly saved as 0.1
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        if (display.zoom == 0.1 && version <= 2)
        {
            display.zoom = 1.0;
        }
    });
    //Filenames are stored as absolute files - means can't relocate SPEs
    //To fix and retain back-compatibility, code belows fixes path of files
    //to path of SPE
    QString PathOfSPE = requireProject()->fullSettingsFileName().left(qMax(requireProject()->fullSettingsFileName().lastIndexOf("\\"), requireProject()->fullSettingsFileName().lastIndexOf("/")));
    requireProject()->updateSlices([&PathOfSPE](ProjectSlices &slices)
    {
        for (int i = 0; i < slices.fileCount; i++)
            slices.files[i] = PathOfSPE + slices.files[i].mid
                              (qMax(slices.files[i].lastIndexOf("\\"), slices.files[i].lastIndexOf("/")));
    });

    // Files from before z sampling end here: they use every slice. A stored 0
    // (never a valid sampling) is read as 1 too; 0 would map every slice's
    // curve to slice 0.
    int zsparsity = 1;
    if (!in.atEnd()) in >> zsparsity;
    zsparsity = qMax(1, zsparsity);
    requireProject()->updateSlices([zsparsity](ProjectSlices &slices)
    {
        slices.zsparsity = zsparsity;
    });
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        if (!in.atEnd()) in >> brushSettings.threeD;
        if (!in.atEnd()) in >> brushSettings.sizeY;
        if (!in.atEnd()) in >> brushSettings.sizeZ;
    });
    requireProject()->updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        if (!in.atEnd()) in >> display.yaw;
        if (!in.atEnd()) in >> display.pitch;
        if (!in.atEnd()) in >> display.roll;
    });

    if (!in.atEnd())
    {
        // Older files may end before the notes; then the notes are left as they were.
        QString notes;
        in >> notes;
        requireProject()->setNotes(notes);
    }

    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        if (!in.atEnd()) in >> generation.lceBoost;
        if (!in.atEnd()) in >> generation.lceRadius;
        if (!in.atEnd()) in >> generation.lceAdjust;
    });

    // A file that ends inside these keeps the project's values for the rest
    const ProjectGenerationSettings radialBefore = requireProject()->generationSettings();
    int tempX = -1;
    int tempY = radialBefore.radialCentreY;
    int tempRad = radialBefore.radialRadius;
    int tempAdjust = radialBefore.radialAdjust;
    if (!in.atEnd()) in >> tempX;
    if (!in.atEnd()) in >> tempY;
    if (!in.atEnd()) in >> tempRad;
    if (!in.atEnd()) in >> tempAdjust;

    if (tempX != -1) //an older file without them keeps the defaults
    {
        requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
        {
            generation.radialCentreX = tempX;
            generation.radialCentreY = tempY;
            generation.radialRadius = tempRad;
            generation.radialAdjust = tempAdjust;
        });
    }

    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        if (!in.atEnd()) in >> generation.gradientDensity;
        if (!in.atEnd()) in >> generation.gradientMaxDist;
        if (!in.atEnd()) in >> generation.gradientMaxDistValue;
        if (!in.atEnd()) in >> generation.gradientMinDist;
        if (!in.atEnd()) in >> generation.gradientMinDistValue;
    });

    // SetUpGUIFromSettings() shows the gradient settings in their boxes

    //now doctor Files array using zsparsity, if necessary
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.files.clear();
            for (int i = 0; i < slices.fullFiles.count(); i += slices.zsparsity)
            {
                slices.files.append(slices.fullFiles[i]);
            }
            slices.fileCount = slices.files.count();
        }
    });
    //do similar for stretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else slices.stretches = slices.fullStretches;
    });


    //ML stuff
    //ML stuff
    bool tempBool;
    int tempInt;
    if (!in.atEnd())
    {
        requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
        {
            in >> brushSettings.segmentAppliesLocks; // an older file without it keeps the default, off
        });
    }
    // Older files stop before some of these: those stay unknown, and the controls keep what they show
    ProjectMLSettings mlSettings;
    if (!in.atEnd())
    {
        in >> tempBool;
        mlSettings.incrementalSampling = tempBool;
    }
    if (!in.atEnd())
    {
        in >> tempInt;
        mlSettings.samplePercent = tempInt;
    }
    if (!in.atEnd())
    {
        in >> tempInt;
        mlSettings.treeDepth = tempInt;
    }
    if (!in.atEnd())
    {
        in >> tempInt;
        mlSettings.treeCount = tempInt;
    }
    if (!in.atEnd())
    {
        in >> tempInt;
        mlSettings.minSampleCount = tempInt;
    }
    requireProject()->setMlSettings(mlSettings); // SetUpGUIFromSettings() shows them

    if (!in.atEnd())
    {
        QByteArray features;
        in >> features;
        requireProject()->setMlFeatureList(features);
    }

    // Added after the ML feature list so old .spe files default to visible
    requireProject()->updatePanelSettings([&](ProjectPanelSettings &panels)
    {
        if (!in.atEnd()) in >> panels.show3DPreview;
        else panels.show3DPreview = true;
    });

    if (version >= 4 && !in.atEnd())
    {
        quint32 magic = 0;
        quint32 storedCurveCount = 0;
        in >> magic;
        in >> storedCurveCount;
        if (magic == kCurveAutomationMagic
                && storedCurveCount
                == static_cast<quint32>(requireProject()->curves().size()))
        {
            bool metadataValid = true;
            for (Curve *curve : requireProject()->curves())
            {
                quint32 storedSliceCount = 0;
                in >> curve->AutomaticallyInterpolated;
                in >> curve->AutomaticStartSlice;
                in >> curve->AutomaticEndSlice;
                in >> storedSliceCount;

                if (in.status() != QDataStream::Ok
                        || storedSliceCount
                        != static_cast<quint32>(
                            curve->SplinePoints.size()))
                {
                    metadataValid = false;
                    break;
                }

                for (quint32 slice = 0;
                        slice < storedSliceCount;
                        slice++)
                {
                    QByteArray fixed;
                    in >> fixed;
                    curve->SplinePoints[
                        static_cast<int>(slice)]
                        ->Fixed = fixed;
                }

                bool valid = in.status() == QDataStream::Ok;
                if (curve->AutomaticallyInterpolated)
                {
                    valid = valid
                            && curve->AutomaticStartSlice >= 0
                            && curve->AutomaticStartSlice
                            < curve->AutomaticEndSlice
                            && curve->AutomaticEndSlice
                            < curve->SplinePoints.size();
                    if (valid)
                    {
                        const int nodeCount =
                            curve->SplinePoints[
                                curve->AutomaticStartSlice]
                            ->Count;
                        valid = nodeCount > 0;
                        for (int slice =
                                    curve->AutomaticStartSlice;
                                valid
                                && slice
                                <= curve
                                ->AutomaticEndSlice;
                                slice++)
                        {
                            const PointList *points =
                                curve->SplinePoints[slice];
                            valid =
                                points->Count == nodeCount
                                && points->Fixed.size()
                                == nodeCount;
                        }
                        if (valid)
                        {
                            valid =
                                !curve
                                ->SplinePoints[
                                    curve
                                    ->AutomaticStartSlice]
                                ->Fixed.contains(char(0))
                                && !curve
                                ->SplinePoints[
                                    curve
                                    ->AutomaticEndSlice]
                                ->Fixed.contains(char(0));
                        }
                    }
                }

                if (!valid)
                {
                    qWarning()
                            << "Ignoring invalid automatic curve "
                               "metadata for"
                            << curve->Name;
                    curve->AutomaticallyInterpolated = false;
                    curve->AutomaticStartSlice = -1;
                    curve->AutomaticEndSlice = -1;
                    for (PointList *points :
                            curve->SplinePoints)
                    {
                        points->Fixed.clear();
                    }
                }
            }

            if (!metadataValid)
            {
                qWarning()
                        << "Ignoring truncated or incompatible automatic "
                           "curve metadata";
                for (Curve *curve : requireProject()->curves())
                {
                    curve->AutomaticallyInterpolated = false;
                    curve->AutomaticStartSlice = -1;
                    curve->AutomaticEndSlice = -1;
                    for (PointList *points : curve->SplinePoints)
                        points->Fixed.clear();
                }
            }
        }
        else
        {
            qWarning()
                    << "Ignoring incompatible automatic curve metadata";
        }
    }

    file.close();
    guiState().setActive(true);

}
