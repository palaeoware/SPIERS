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
 * - the tail: fields added over the years, one after another, ending with
 *   the curve interpolation block. Older files end part way through it; a
 *   reader takes what is there and keeps its values for the rest. The tail
 *   is closed: nothing more is added to it;
 * - the chunk area, only if there are chunks: SPE_CHUNK_AREA_MARKER, then
 *   chunks to the end of the file, each a quint32 id, a quint32 length and
 *   that many bytes (a QDataStream of its own, set up as this one).
 *
 * Changing it: new data goes in a new chunk with an id of its own, never in
 * the tail or the fixed part. Builds from before the chunk area stop reading
 * after the tail; builds that do not know a chunk skip it. The top bit of an
 * id (SPE_CHUNK_COPY_SAFE) says whether a build that does not know the chunk
 * may write it back unchanged when it saves: set it only for data that stays
 * right whatever else in the project changes. Of two chunks with the same id,
 * the first is used. Bump SPEFILEVERSION only if a chunk cannot express the
 * change: builds that know an older version refuse the file.
 *
 **/

/// The identifying text at the start of every .spe file
#define SPE_FILE_TEXT "SPIERSedit settings file"

/// "CHNK": the start of the chunk area
#define SPE_CHUNK_AREA_MARKER 0x4B4E4843u

/// The top bit of a chunk id: a build that does not know the chunk may write it back unchanged
#define SPE_CHUNK_COPY_SAFE 0x80000000u

/**
 *
 * Chunk 1: the checks of the project's files that have run
 * (SpeData::healthChecks): a quint32 count, then for each its name (QString),
 * version (qint32), whether it passed (bool) and when it ran (qint64
 * milliseconds since 1970 UTC, -1 if not known). Written only when a check
 * has run. Safe to copy: SPIERSedit, of any version, does not make the
 * problems the checks look for.
 *
 **/
#define SPE_CHUNK_HEALTH_CHECKS (SPE_CHUNK_COPY_SAFE | 1u)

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
 * version must be the file's. Of the chunks, those this build does not know
 * and marked safe to copy go in keptChunks (replacing what it held); the
 * others are skipped. A field the file does not reach keeps the
 * value @p data has, apart from these, which an older file sets as it always
 * has: the slice positions (none), z sampling (1), the 3D preview panel
 * (shown) and the machine-learning settings (not known). Fixes what early
 * versions wrote wrongly (colours over 255, a zoom saved as 0.1) and drops
 * curve interpolation data that does not fit its curves.
 *
 **/
void readSpe(QDataStream &in, SpeData &data);

#endif // SPEFORMAT_H
