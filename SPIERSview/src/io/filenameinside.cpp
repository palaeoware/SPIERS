/**
 * @file
 * Source: File Name Inside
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

#include "io/filenameinside.h"

#include <QDir>

bool isFileNameInsideFolder(const QString &folder, const QString &fileName)
{
    QString name = fileName;
    name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (name.isEmpty() || name.startsWith(QLatin1Char('/')) || name.contains(QLatin1Char(':')) || QDir::isAbsolutePath(name)) return false;

    const QString base = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    const QString joined = QDir::cleanPath(base + QLatin1Char('/') + name);
    return joined.startsWith(base + QLatin1Char('/'));
}
