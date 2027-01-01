/**
 * @file
 * Source: Golden file comparison and hashes for the SPIERSview tests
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

#include "viewgolden.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTextStream>

QString shortHash(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16))
           + QStringLiteral(" (%1 bytes)").arg(bytes.size());
}

QString fileHash(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return QStringLiteral("missing");
    }
    return shortHash(file.readAll());
}

bool matchesGolden(const QString &name, const QStringList &actual, QString *report)
{
    const QString goldenPath = QStringLiteral(SPIERS_VIEW_GOLDEN_DIR) + QLatin1Char('/') + name + QStringLiteral(".txt");

    if (qEnvironmentVariable("SPIERS_UPDATE_GOLDEN") == QStringLiteral("1"))
    {
        QDir().mkpath(QStringLiteral(SPIERS_VIEW_GOLDEN_DIR));
        QFile file(goldenPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) // not Text: golden files keep LF line ends on Windows too
        {
            *report = QStringLiteral("cannot write golden file ") + goldenPath;
            return false;
        }
        QTextStream stream(&file);
        for (const QString &line : actual)
        {
            stream << line << '\n';
        }
        return true;
    }

    QFile file(goldenPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        *report = QStringLiteral("no golden file ") + goldenPath + QStringLiteral(" - run once with SPIERS_UPDATE_GOLDEN=1 on known-good code");
        return false;
    }
    QStringList expected;
    QTextStream stream(&file);
    while (!stream.atEnd())
    {
        expected.append(stream.readLine());
    }

    if (expected == actual)
    {
        return true;
    }

    const QString actualPath = QCoreApplication::applicationDirPath() + QLatin1Char('/') + name + QStringLiteral(".actual.txt");
    QFile actualFile(actualPath);
    if (actualFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) // LF, like the golden files
    {
        QTextStream out(&actualFile);
        for (const QString &line : actual)
        {
            out << line << '\n';
        }
    }

    QStringList differences;
    const qsizetype lineCount = qMax(expected.count(), actual.count());
    for (qsizetype i = 0; i < lineCount && differences.count() < 12; i++)
    {
        const QString expectedLine = i < expected.count() ? expected.at(i) : QStringLiteral("<none>");
        const QString actualLine = i < actual.count() ? actual.at(i) : QStringLiteral("<none>");
        if (expectedLine != actualLine)
        {
            differences.append(QStringLiteral("  line %1\n    expected: %2\n    actual:   %3").arg(i + 1).arg(expectedLine, actualLine));
        }
    }
    *report = QStringLiteral("differs from golden %1 (full output in %2):\n%3").arg(goldenPath, actualPath, differences.join(QLatin1Char('\n')));
    return false;
}
