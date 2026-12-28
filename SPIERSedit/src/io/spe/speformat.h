/**
 * @file
 * Header: The .spe file format: SpeData written to and read from a stream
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

#ifndef SPEFORMAT_H
#define SPEFORMAT_H

#include "io/spe/spedata.h"

#include <QDataStream>

/**
 *
 * The .spe file is one stream (QDataStream, Qt 4.3 format, little endian):
 *
 * - the header: identifying text, version, project name;
 * - the fixed part: settings, slice files, segments, masks, curves, output
 *   objects, window layout, panels. Every file has all of it;
 * - the tail: fields added over the years, one after another. Older files
 *   end part way through it; a reader takes what is there and keeps its
 *   values for the rest.
 *
 * Changing it: append only. A new field goes at the end of the tail (see
 * speformat.cpp), never between existing ones, so older SPIERSedit builds
 * still read every field they know and stop before the new one. Bump
 * SPEFILEVERSION only if appending cannot express the change: builds that
 * know an older version refuse the file.
 *
 **/

/// The identifying text at the start of every .spe file
#define SPE_FILE_TEXT "SPIERSedit settings file"

/// Sets @p stream up as the .spe file is written: Qt 4.3 format, little endian
void setUpSpeStream(QDataStream &stream);

/// Writes @p data as a whole .spe file to @p out (set up with setUpSpeStream())
void writeSpe(QDataStream &out, const SpeData &data);

/**
 *
 * Reads the start of a .spe file: the identifying text and the version.
 * Returns false if the text is not SPE_FILE_TEXT; then @p version is not read.
 *
 **/
bool readSpeHeader(QDataStream &in, int &version);

/**
 *
 * Reads the rest of a .spe file (after readSpeHeader()) into @p data, whose
 * version must be the file's. A field the file does not reach keeps the
 * value @p data has, apart from these, which an older file sets as it always
 * has: the slice positions (none), z sampling (1), the 3D preview panel
 * (shown) and the machine-learning settings (not known). Fixes what early
 * versions wrote wrongly (colours over 255, a zoom saved as 0.1) and drops
 * curve interpolation data that does not fit its curves.
 *
 **/
void readSpe(QDataStream &in, SpeData &data);

#endif // SPEFORMAT_H
