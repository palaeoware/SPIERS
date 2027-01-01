/**
 * @file
 * Header: Compressed Slice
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

#ifndef COMPRESSEDSLICE_H
#define COMPRESSEDSLICE_H

#include <QString>

class SVObject;

/**
 * @brief The CompressedSlice class
 */
class CompressedSlice
{
public:
    CompressedSlice(SVObject *parent, bool isEmpty);
    ~CompressedSlice();

    void merge(CompressedSlice *slice);
    void getFullData(unsigned char *);
    bool isSameAs(const CompressedSlice &other) const;

    unsigned char *data;
    unsigned char *grid;
    bool empty;
    int datasize;
    SVObject *svObject;
};

#endif // COMPRESSEDSLICE_H
