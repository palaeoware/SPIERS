/**
 * @file
 * Source: Reading and writing the locks of a slice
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
#include "io/slices/lockfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/slicefileshared.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QFile>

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
