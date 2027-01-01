/**
 * @file
 * Header: SPV File Check
 *
 * All SPIERSview code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERSview code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef SPVFILECHECK_H
#define SPVFILECHECK_H

#include <QString>

class QIODevice;

/**
 *
 * Checks that an SPV file (any version) is whole before SPVReader loads it.
 *
 * SPVReader trusts the counts and sizes in a file, so one that is cut short
 * would crash it or, worse, open with part of the model missing. This walks
 * through the file without loading it and checks that every size makes sense
 * and that all the model's data is there. It does not decompress anything, so
 * it does not notice bytes that changed inside a compressed slice.
 *
 * What follows the model (names and groups in old files, colours, lighting)
 * may be missing, as SPVReader allows; it is only checked for counts that
 * SPVReader could not hold.
 *
 * Returns an empty string for a sound file, otherwise a sentence for the user
 * saying what is wrong. Uses Qt Core only and shows nothing itself.
 *
 * canOpenPart, if given, is set to true when the only problem is that the file
 * ends too early, after the model's data began: SPVReader can then open it with
 * the missing slices blank.
 *
 **/
QString spvFileProblem(const QString &filename, bool *canOpenPart = nullptr);

/**
 *
 * The same check on an open device that can seek, such as a QBuffer.
 *
 **/
QString spvFileProblem(QIODevice &device, bool *canOpenPart = nullptr);

#endif // SPVFILECHECK_H
