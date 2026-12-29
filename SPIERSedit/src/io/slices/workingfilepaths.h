/**
 * @file
 * Header: The names of a slice's working files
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

#ifndef WORKINGFILEPATHS_H
#define WORKINGFILEPATHS_H

#include <QString>

/**
 *
 * A slice's working files sit in the working folder @p workingFolder (the
 * project's settings file name) beside its source image @p sourceFile, named
 * by a prefix and the source image's name without its extension:
 * s<segment>_ for the segment images (.bmp, or .png when compressed), m_ for
 * the masks and l_ for the locks (both .bmp).
 *
 **/
/// The working file @p prefix + the source image's name, with no extension
QString workingFileStem(const QString &sourceFile, const QString &workingFolder, const QString &prefix);
/// The segment image of @p segment (counted from 0), with no extension
QString segmentFileStem(const QString &sourceFile, const QString &workingFolder, int segment);
/// The masks file
QString masksFilePath(const QString &sourceFile, const QString &workingFolder);
/// The locks file
QString locksFilePath(const QString &sourceFile, const QString &workingFolder);

#endif // WORKINGFILEPATHS_H
