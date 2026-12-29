/**
 * @file
 * Source: Reading and writing the masks of a slice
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
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/slicefileshared.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QMutexLocker>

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
