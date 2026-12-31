/**
 * @file
 * Source: The names of a slice's working files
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

#include "io/slices/workingfilepaths.h"

QString workingFileStem(const QString &sourceFile, const QString &workingFolder, const QString &prefix)
{
    const qsizetype lastSeparator = qMax(sourceFile.lastIndexOf(QLatin1Char('\\')), sourceFile.lastIndexOf(QLatin1Char('/')));
    const qsizetype lastDot = sourceFile.lastIndexOf(QLatin1Char('.'));
    return sourceFile.left(lastSeparator) + QLatin1Char('/') + workingFolder + QLatin1Char('/') + prefix
           + sourceFile.mid(lastSeparator + 1, lastDot - lastSeparator - 1);
}

QString segmentFileStem(const QString &sourceFile, const QString &workingFolder, int segment)
{
    return workingFileStem(sourceFile, workingFolder, QStringLiteral("s%1_").arg(segment + 1));
}

QString masksFilePath(const QString &sourceFile, const QString &workingFolder)
{
    return workingFileStem(sourceFile, workingFolder, QStringLiteral("m_")) + QStringLiteral(".bmp");
}

QString locksFilePath(const QString &sourceFile, const QString &workingFolder)
{
    return workingFileStem(sourceFile, workingFolder, QStringLiteral("l_")) + QStringLiteral(".bmp");
}
