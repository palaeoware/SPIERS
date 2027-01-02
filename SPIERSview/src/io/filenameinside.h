/**
 * @file
 * Header: File Name Inside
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

#ifndef FILENAMEINSIDE_H
#define FILENAMEINSIDE_H

#include <QString>

/**
 *
 * Whether @p fileName, a file name read from a file (a VAXML object's mesh), names a file inside @p folder or a
 * folder below it. False for an empty name, an absolute path, a drive ("C:mesh.stl"), anything with a colon, and
 * any name whose ".." parts lead out of @p folder. Both / and \ separate folders. The name is not looked up: a
 * link inside the folder to somewhere else is not caught.
 *
 **/
bool isFileNameInsideFolder(const QString &folder, const QString &fileName);

#endif // FILENAMEINSIDE_H
