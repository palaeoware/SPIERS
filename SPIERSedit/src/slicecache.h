/**
 * @file
 * Header: Slice cache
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

#ifndef SLICECACHE_H
#define SLICECACHE_H

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QRecursiveMutex>

/**
 *
 * One segment's cached grey data for one slice: an image of its own (no cache
 * compression) or PNG bytes (compression on). Owns both.
 *
 **/
class CacheGreyData
{
public:
    CacheGreyData();
    ~CacheGreyData();
    QImage *Data;                  /// Uncompressed copy, owned here; never one of the project's grey arrays
    QByteArray *CompressedData;    /// PNG bytes when cache compression is on
};

/**
 *
 * Everything cached for one slice. Owns every buffer it points at.
 *
 **/
class Cache
{
public:
    explicit Cache(int segmentCount);
    ~Cache();
    void CalcMySize();
    void Blank(int fnum, int segmentCount);

    QImage *ColData;
    QByteArray *ColDataCompressed;
    QByteArray *Locks;
    QByteArray *Masks;
    QList<CacheGreyData *> GreyData;
    int Filenum;
    QDateTime LastUsed;
    int Size;
};

/**
 *
 * The slice cache of one project: recently used slices kept in memory so
 * moving between slices does not reread the working files. Owned by Project,
 * so a build still reading an old project keeps that project's cache alive.
 *
 * Guarded by mutex(), which the caller holds for a whole load or save (the
 * loaders keep Cache pointers across calls). It is recursive, as the loaders
 * nest. Lock order: the legacy mutex (while it remains), then this, then
 * Project's own locks; never taken inside a Project with...() or update...()
 * function.
 *
 **/
class SliceCache
{
public:
    SliceCache() = default;
    ~SliceCache();
    SliceCache(const SliceCache &) = delete;
    SliceCache &operator=(const SliceCache &) = delete;

    /// Index of the entry for slice @p fnum (marking it used), or -1 if there is none
    int indexOf(int fnum);
    /// Index of the entry for slice @p fnum, made (or reusing the oldest when the
    /// entries use @p memoryLimitBytes or more) if there is none
    int obtainIndex(int fnum, int segmentCount, qint64 memoryLimitBytes);
    /// Drop every entry
    void clear();
    /// Drop the grey data of every entry (after a segment is deleted)
    void invalidateGreyData();

    /// The lock for entries and everything they hold
    QRecursiveMutex &mutex();

    QList<Cache *> entries; /// The cached slices

private:
    QRecursiveMutex m_mutex; /// See the class comment
};

#endif // SLICECACHE_H
