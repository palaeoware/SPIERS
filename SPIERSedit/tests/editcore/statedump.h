/**
 * @file
 * Header: Canonical text snapshots of SPIERSedit project state for golden comparison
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

#ifndef STATEDUMP_H
#define STATEDUMP_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>

/**
 *
 * The state dump is the observer the regression tests compare against: one
 * "key = value" line per item, with large buffers reduced to hashes and every
 * path made relative to the project folder.
 *
 * While globals are moved into Project, the dump functions are the one place in
 * the tests that must follow each move (read the new accessor instead of the
 * global). The golden files must not change when that happens; if they do, the
 * move changed behaviour.
 *
 **/

/// Short, stable hash of a byte buffer (first 16 hex digits of SHA-1)
QString shortHash(const QByteArray &bytes);

/// Hash of an image's format, size and visible pixel bytes (row padding excluded)
QString hashImage(const QImage &image);

/// Hash of the first @p width bytes of each of the first @p height rows of an 8-bit image
QString hashImageRows(const QImage *image, int width, int height);

/// Every project-level global, including hashes of the current slice's buffers
QStringList dumpProjectState(const QString &projectRoot);

/// Everything the .spe file stores (including uninitialised Segment fields), for same-process save/reopen checks only
QStringList dumpPersistentSettings(const QString &projectRoot);

/// Hashes of every working file (segment greys, masks, locks) for every slice, read straight from disk
QStringList dumpWorkingFiles(const QString &projectRoot);

/**
 *
 * Compares @p actual with tests/editcore/golden/@p name.txt. With the
 * environment variable SPIERS_UPDATE_GOLDEN=1 the golden file is rewritten
 * instead. On a mismatch, writes @p name.actual.txt next to the test binary and
 * returns false with the first differing lines in @p report.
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

#endif // STATEDUMP_H
