/**
 * @file
 * Header: Import of the settings file of SPIERS 1.1 (the last Visual Basic version)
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

#ifndef LEGACYSETTINGS_H
#define LEGACYSETTINGS_H

class QDataStream;
class QDir;
class QString;

/**
 *
 * Reads imed/settings.dat of a SPIERS 1.1 dataset in @p srcdir into the
 * open project, over ApplyDefaultSettings(). Files of other old versions
 * are reported as not supported. Returns false if there is no settings file.
 *
 **/
bool GetSettings(QDir srcdir);

/// Why the settings file @p fileName cannot be imported (a version other than SPIERS 1.1's); empty if it can, or cannot be opened
QString legacySettingsUnsupported(const QString &fileName);

/// Whether the SPIERS 1.1 settings file @p fileName ends before everything GetSettings() reads (Import asks first)
bool LegacySettingsEndEarly(const QString &fileName);

/// A 16-bit value of an old SPIERS file; @p readErrors counts reads past the end
int GetShort(QDataStream *in, int &readErrors);

#endif // LEGACYSETTINGS_H
