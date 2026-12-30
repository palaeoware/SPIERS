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
    data = nullptr;
    compressedData = nullptr;
}

CacheGreyData::~CacheGreyData()
{
    delete compressedData;
    delete data;
}

Cache::Cache(int segmentCount)
{
    fileNumber = -1;
    colData = nullptr;
    locks = nullptr;
    masks = nullptr;
    colDataCompressed = nullptr;
    size = 0;
    for (int i = 0; i < segmentCount; i++)
        greyData.append(new CacheGreyData); //create all my segment data structures
}

Cache::~Cache()
{
    delete colData;
    delete colDataCompressed;
    delete locks;
    delete masks;
    qDeleteAll(greyData.begin(), greyData.end()); //all internal deletion handled by destructor
}

void Cache::CalcMySize()
{
    size = 0;
    if (colData) size += static_cast<int>(colData->sizeInBytes());
    if (colDataCompressed) size += colDataCompressed->size();
    if (locks) size += locks->size();
    if (masks) size += masks->size();
    for (int i = 0; i < greyData.count(); i++)
    {
        if (greyData[i]->compressedData) size += (greyData[i]->compressedData->size());
        if (greyData[i]->data) size += static_cast<int>(greyData[i]->data->sizeInBytes());
    }
}

void Cache::Blank(int fnum, int segmentCount)
{
    delete colData;
    delete colDataCompressed;
    delete locks;
    delete masks;
    qDeleteAll(greyData.begin(), greyData.end()); //all internal deletion handled by destructor

    greyData.clear();

    for (int i = 0; i < segmentCount; i++)
        greyData.append(new CacheGreyData); //create all my segment data structures
    //recreate new GDs
    colData = nullptr;
    locks = nullptr;
    masks = nullptr;
    colDataCompressed = nullptr;
    fileNumber = fnum;
    lastUsed = QDateTime::currentDateTime();
    size = 0;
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
        if (entries[i]->fileNumber == fnum)
        {
            entries[i]->lastUsed = QDateTime::currentDateTime();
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
    long long int sizeTotal = 0;
    for (int j = 0; j < entries.count(); j++)
        sizeTotal += static_cast<long long int>(entries[j]->size);

    if (sizeTotal < memoryLimitBytes)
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
        if (entries[i]->fileNumber == -1) //empty
        {
            entries[i]->Blank(fnum, segmentCount);
            return i;
        }
        if (entries[i]->lastUsed <= oldest)
        {
            oldest = entries[i]->lastUsed;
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
        qDeleteAll(entries[i]->greyData.begin(), entries[i]->greyData.end());
        entries[i]->greyData.clear();
        entries[i]->CalcMySize();
    }
}
