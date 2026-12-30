/**
 * @file
 * Source: Slice cache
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

#include "project/slicecache.h"
#include "app/logging.h"

#include <QtGlobal>

CacheGreyData::CacheGreyData()
{
    Data = nullptr;
    CompressedData = nullptr;
}

CacheGreyData::~CacheGreyData()
{
    delete CompressedData;
    delete Data;
}

Cache::Cache(int segmentCount)
{
    Filenum = -1;
    ColData = nullptr;
    Locks = nullptr;
    Masks = nullptr;
    ColDataCompressed = nullptr;
    Size = 0;
    for (int i = 0; i < segmentCount; i++)
        GreyData.append(new CacheGreyData); //create all my segment data structures
}

Cache::~Cache()
{
    delete ColData;
    delete ColDataCompressed;
    delete Locks;
    delete Masks;
    qDeleteAll(GreyData.begin(), GreyData.end()); //all internal deletion handled by destructor
}

void Cache::CalcMySize()
{
    Size = 0;
    if (ColData) Size += static_cast<int>(ColData->sizeInBytes());
    if (ColDataCompressed) Size += ColDataCompressed->size();
    if (Locks) Size += Locks->size();
    if (Masks) Size += Masks->size();
    for (int i = 0; i < GreyData.count(); i++)
    {
        if (GreyData[i]->CompressedData) Size += (GreyData[i]->CompressedData->size());
        if (GreyData[i]->Data) Size += static_cast<int>(GreyData[i]->Data->sizeInBytes());
    }
}

void Cache::Blank(int fnum, int segmentCount)
{
    delete ColData;
    delete ColDataCompressed;
    delete Locks;
    delete Masks;
    qDeleteAll(GreyData.begin(), GreyData.end()); //all internal deletion handled by destructor

    GreyData.clear();

    for (int i = 0; i < segmentCount; i++)
        GreyData.append(new CacheGreyData); //create all my segment data structures
    //recreate new GDs
    ColData = nullptr;
    Locks = nullptr;
    Masks = nullptr;
    ColDataCompressed = nullptr;
    Filenum = fnum;
    LastUsed = QDateTime::currentDateTime();
    Size = 0;
}

SliceCache::~SliceCache()
{
    clear();
}

int SliceCache::indexOf(int fnum)
{
    //find cache index for this file
    for (int i = 0; i < entries.count(); i++)
    {
        if (entries[i]->Filenum == fnum)
        {
            entries[i]->LastUsed = QDateTime::currentDateTime();
            return i;
        }
    }
    return -1; //not found
}

int SliceCache::obtainIndex(int fnum, int segmentCount, qint64 memoryLimitBytes)
{
    //First - does this exist?
    int i = indexOf(fnum);
    if (i >= 0)
    {
        return i;
    }

    //if not, let's create a new entry if space, or use oldest otherwise
    long long int SizeTotal = 0;
    for (int j = 0; j < entries.count(); j++)
        SizeTotal += static_cast<long long int>(entries[j]->Size);

    if (SizeTotal < memoryLimitBytes)
    {
        entries.append(new Cache(segmentCount));
        entries[entries.count() - 1]->Blank(fnum, segmentCount);
        return entries.count() - 1;
    }

    //use an old one
    QDateTime oldest = QDateTime::currentDateTime();
    int bestindex = -1;
    for (i = 0; i < entries.count(); i++)
    {
        if (entries[i]->Filenum == -1) //empty
        {
            entries[i]->Blank(fnum, segmentCount);
            return i;
        }
        if (entries[i]->LastUsed <= oldest)
        {
            oldest = entries[i]->LastUsed;
            bestindex = i;
        }
    }
    if (bestindex == -1)
    {
        //only with no entries at all and no memory allowed: make one anyway
        qCWarning(lcProject, "Slice cache: no entry to reuse");
        entries.append(new Cache(segmentCount));
        bestindex = entries.count() - 1;
    }
    entries[bestindex]->Blank(fnum, segmentCount);
    return bestindex;
}

QRecursiveMutex &SliceCache::mutex()
{
    return m_mutex;
}

void SliceCache::clear()
{
    qDeleteAll(entries.begin(), entries.end());
    entries.clear();
}

void SliceCache::invalidateGreyData()
{
    for (int i = 0; i < entries.count(); i++)
    {
        qDeleteAll(entries[i]->GreyData.begin(), entries[i]->GreyData.end());
        entries[i]->GreyData.clear();
        entries[i]->CalcMySize();
    }
}
