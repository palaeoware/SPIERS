/**
 * @file
 * Source: Compressedslice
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
#include "project/compressedslice.h"
#include "zlib.h"
#include <stdlib.h>
#include <QFile>
#include <QTextStream>
#include <QDebug>

#include "project/spv.h"
#include "project/svobject.h"
#include "app/globals.h"

/**
 * @brief CompressedSlice::CompressedSlice
 * @param parent
 * @param isEmpty
 */
CompressedSlice::CompressedSlice(SVObject *parent, bool isEmpty)
{
    empty = isEmpty; //for now
    svObject = parent;
    data = nullptr;
    datasize = 0;
    grid = static_cast<unsigned char *>(malloc(static_cast<size_t>(parent->spv->GridSize)));

    for (int i = 0; i < parent->spv->GridSize; i++)
        grid[i] = 0;
}

/**
 * @brief CompressedSlice::~CompressedSlice
 */
CompressedSlice::~CompressedSlice()
{
    if (data) free (data);
    free (grid);
}

/**
 * @brief CompressedSlice::merge
 * Adds another object's version of this slice to this one
 * @param slice
 */
void CompressedSlice::merge(CompressedSlice *slice)
{
    if (slice->empty) return;

    if (empty)
    {
        //I'm empty, this one isn't, so can just copy data
        datasize = slice->datasize;
        data = static_cast<unsigned char *>(malloc(static_cast<size_t>(datasize)));
        memcpy(data, slice->data, static_cast<size_t>(datasize)); //copy it
        empty = false;

        //and copy the grid
        for (int i = 0; i < (svObject->spv->GridSize); i++)
            grid[i] = slice->grid[i];

        return;
    }

    //Both have data.
    //Decompress both arrays, merge, recompress
    int size = svObject->spv->size;
    uLongf asize = static_cast<uLong>(size);

    unsigned char *mergearray = static_cast<unsigned char *>(malloc(static_cast<size_t>(size))); //THIS slice
    unsigned char *mergearray2 = static_cast<unsigned char *>(malloc(static_cast<size_t>(size))); //for the new one to be merged in

    for (int i = 0; i < size; i++) mergearray[i] = static_cast<unsigned char>(0);
    for (int i = 0; i < size; i++) mergearray2[i] = static_cast<unsigned char>(0);

    uncompress(mergearray, &asize, data, static_cast<uLong>(datasize)); //uncompress THIS slice

    asize = static_cast<uLong>(size);
    uncompress(mergearray2, &asize, slice->data, static_cast<uLong>(slice->datasize)); //uncompress the new slice

    // Do the merge
    for (int i = 0; i < size; i++)
        if (mergearray[i])
            mergearray2[i] = static_cast<unsigned char>(255); //New array (merge2) will be the joint one

    // ... and recompress it
    // compress() needs to be told how much room it has, and noise can come out larger than it went in
    uLongf tempsize = compressBound(static_cast<uLong>(size));
    free(mergearray);
    mergearray = static_cast<unsigned char *>(malloc(static_cast<size_t>(tempsize)));
    compress(mergearray, &tempsize, mergearray2, static_cast<uLong>(size));

    datasize = static_cast<int>(tempsize);
    free(data); //free up old memory
    free(mergearray2);
    data = static_cast<unsigned char *>(malloc(static_cast<size_t>(datasize)));
    memcpy(data, mergearray, static_cast<size_t>(datasize));

    free(mergearray);

    // Merge the grids
    for (int i = 0; i < (svObject->spv->GridSize); i++)
        if (slice->grid[i])
            grid[i] = slice->grid[i]; //copy non-zeroes

    return;
}

/**
 * @brief CompressedSlice::getFullData
 * @param dest
 */
void CompressedSlice::getFullData(unsigned char *dest)
{
    int size = svObject->spv->size;
    uLongf asize =  static_cast<uLongf>(size);
    uncompress(dest, &asize, data, static_cast<uLong>(datasize));
    return;
}

/**
 * @brief CompressedSlice::isSameAs
 * @return true if both hold the same compressed data, or both are empty
 */
bool CompressedSlice::isSameAs(const CompressedSlice &other) const
{
    if (empty || other.empty) return empty == other.empty;
    return datasize == other.datasize && memcmp(data, other.data, static_cast<size_t>(datasize)) == 0;
}
