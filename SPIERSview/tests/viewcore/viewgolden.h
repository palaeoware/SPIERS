/**
 * @file
 * Header: Golden file comparison and hashes for the SPIERSview tests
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

#ifndef VIEWGOLDEN_H
#define VIEWGOLDEN_H

#include <QByteArray>
#include <QString>
#include <QStringList>

/// Short, stable hash of a byte buffer (first 16 hex digits of SHA-1) and its size
QString shortHash(const QByteArray &bytes);

/// shortHash() of a file's bytes, or "missing"
QString fileHash(const QString &path);

/**
 *
 * Compares @p actual with tests/viewcore/golden/@p name.txt. With the
 * environment variable SPIERS_UPDATE_GOLDEN=1 the golden file is rewritten
 * instead (LF line ends). On a mismatch, writes @p name.actual.txt next to the
 * test binary and returns false with the first differing lines in @p report.
 *
 **/
bool matchesGolden(const QString &name, const QStringList &actual, QString *report);

/// QVERIFY that @p lines match golden file @p name, printing the differences on failure
#define VERIFY_GOLDEN(name, lines) \
    do \
    { \
        QString goldenReport; \
        QVERIFY2(matchesGolden((name), (lines), &goldenReport), qPrintable(goldenReport)); \
    } while (false)

#endif // VIEWGOLDEN_H
