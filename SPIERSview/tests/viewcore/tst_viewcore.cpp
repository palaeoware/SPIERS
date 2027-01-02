/**
 * @file
 * Source: SPIERSview characterisation tests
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

#include "tst_viewcore.h"
#include "viewgolden.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

namespace {

/// How long one scenario may take, in milliseconds
constexpr int CHILD_TIMEOUT_MS = 180000;

/// A file the scenarios open, from tests/data
struct DataFile
{
    QString shortName;
    QString path;            /// From tests/data
    bool withFolder = false; /// The file needs the others in its folder (an SP2 file its SPV files, a VAXML file its STL files)
};

const QList<DataFile> &dataFiles()
{
    static const QList<DataFile> files =
    {
        {QStringLiteral("shapes"), QStringLiteral("spv/shapes.spv")},
        {QStringLiteral("groups"), QStringLiteral("spv/groups.spv")},
        {QStringLiteral("scaled"), QStringLiteral("spv/scaled.spv")},
        {QStringLiteral("segments"), QStringLiteral("spv/segments.spv")},
        {QStringLiteral("cube1000"), QStringLiteral("old/Cube_100x100x100px_1pxTo1mm.spv")},
        {QStringLiteral("sphere10"), QStringLiteral("old/Sphere_100x100x100px_1pxTo1mm.spv")},
        {QStringLiteral("shapesV11"), QStringLiteral("viewer/shapes_v11.spv")},
        {QStringLiteral("groupsV11"), QStringLiteral("viewer/groups_v11.spv")},
        {QStringLiteral("groupsPresurfaced"), QStringLiteral("viewer/groups_presurfaced.spv")},
        {QStringLiteral("shapesSpvf"), QStringLiteral("viewer/shapes.spvf")},
        {QStringLiteral("shapesCut"), QStringLiteral("viewer/shapes_cut.spv")},
        {QStringLiteral("pairSp2"), QStringLiteral("sp2/pair.sp2"), true},
        {QStringLiteral("groupsVaxml"), QStringLiteral("vaxml/groups/model.vaxml"), true},
        {QStringLiteral("urlVaxml"), QStringLiteral("vaxml/url/model.vaxml"), true},
        {QStringLiteral("outsideVaxml"), QStringLiteral("vaxml/outside/model.vaxml"), true},
    };
    return files;
}

const DataFile *dataFile(const QString &shortName)
{
    for (const DataFile &file : dataFiles())
    {
        if (file.shortName == shortName)
        {
            return &file;
        }
    }
    return nullptr;
}

/// Copies @p source (with what is beside it, if @p withFolder) into @p folder; returns the copy's path, or an empty string
QString copyInto(const QString &source, bool withFolder, const QString &folder)
{
    const QFileInfo sourceInfo(source);
    QStringList files{sourceInfo.fileName()};
    if (withFolder)
    {
        files.clear();
        QDirIterator iterator(sourceInfo.absolutePath(), QDir::Files, QDirIterator::Subdirectories);
        while (iterator.hasNext())
        {
            files.append(QDir(sourceInfo.absolutePath()).relativeFilePath(iterator.next()));
        }
    }
    for (const QString &file : std::as_const(files))
    {
        const QString target = folder + QLatin1Char('/') + file;
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile::remove(target);
        if (!QFile::copy(sourceInfo.absolutePath() + QLatin1Char('/') + file, target))
        {
            return QString();
        }
        QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner);
    }
    return folder + QLatin1Char('/') + sourceInfo.fileName();
}

/// The copy of data file @p shortName in @p folder, or an empty string
QString copyDataFile(const QString &shortName, const QString &folder)
{
    const DataFile *file = dataFile(shortName);
    if (file == nullptr)
    {
        return QString();
    }
    return copyInto(QStringLiteral(SPIERS_VIEW_DATA_DIR) + QLatin1Char('/') + file->path, file->withFolder, folder);
}

}

void TestViewCore::scenario_data()
{
    QTest::addColumn<QString>("scenario");
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("second");
    QTest::addColumn<QString>("reopen"); /// File the scenario writes into its work folder, opened afterwards; empty for none

    auto add = [](const QString &scenario, const QString &file, const QString &second = QString(), const QString &reopen = QString())
    {
        const QString tag = scenario + QLatin1Char('_') + file + (second.isEmpty() ? QString() : QLatin1Char('_') + second);
        QTest::newRow(qPrintable(tag)) << scenario << file << second << reopen;
    };

    for (const DataFile &file : dataFiles())
    {
        add(QStringLiteral("open"), file.shortName);
    }
    add(QStringLiteral("openPart"), QStringLiteral("shapesCut"));
    for (const QString &file : {QStringLiteral("shapes"), QStringLiteral("groups"), QStringLiteral("scaled"), QStringLiteral("segments"),
                                QStringLiteral("cube1000"), QStringLiteral("sphere10"), QStringLiteral("shapesV11"),
                                QStringLiteral("groupsPresurfaced"), QStringLiteral("pairSp2")})
    {
        add(QStringLiteral("saveAs"), file, QString(), QStringLiteral("saved.spv"));
    }
    for (const QString &file : {QStringLiteral("shapes"), QStringLiteral("groups")})
    {
        add(QStringLiteral("savePresurfaced"), file, QString(), QStringLiteral("presurfaced.spv"));
        add(QStringLiteral("saveFinalised"), file, QString(), QStringLiteral("finalised.spvf"));
        add(QStringLiteral("exportStl"), file, QString(), QStringLiteral("stl/model.vaxml"));
        add(QStringLiteral("exportDxf"), file);
        add(QStringLiteral("exportObj"), file);
        add(QStringLiteral("exportFbx"), file);
        add(QStringLiteral("filters"), file);
        add(QStringLiteral("quadricFilters"), file);
        add(QStringLiteral("grouping"), file);
    }
    add(QStringLiteral("saveChanges"), QStringLiteral("shapes"), QString(), QStringLiteral("shapes.spv"));
    add(QStringLiteral("visibility"), QStringLiteral("groups"));
    add(QStringLiteral("rescale"), QStringLiteral("scaled"));
    add(QStringLiteral("moveView"), QStringLiteral("shapes"));
    add(QStringLiteral("antiAliasing"), QStringLiteral("shapes"));
    add(QStringLiteral("liveLink"), QStringLiteral("shapes"));
    add(QStringLiteral("autoResurface"), QStringLiteral("shapes"));
    add(QStringLiteral("failures"), QStringLiteral("shapes"));
    add(QStringLiteral("saveMemory"), QStringLiteral("shapes"), QString(), QStringLiteral("saved.spv"));
    add(QStringLiteral("exportHidden"), QStringLiteral("shapes"), QString(), QStringLiteral("finalised.spvf"));
    add(QStringLiteral("information"), QStringLiteral("shapes"), QString(), QStringLiteral("saved.spv"));
    add(QStringLiteral("viewSettings"), QStringLiteral("shapes"), QString(), QStringLiteral("saved.spv"));
    add(QStringLiteral("importSpv"), QStringLiteral("shapes"), QStringLiteral("groups"));
    add(QStringLiteral("importSpv"), QStringLiteral("scaled"), QStringLiteral("sphere10"));
    add(QStringLiteral("importThenRemove"), QStringLiteral("shapes"), QStringLiteral("segments"));
    add(QStringLiteral("importReplacement"), QStringLiteral("shapes"), QStringLiteral("scaled"));
    add(QStringLiteral("importReplacement"), QStringLiteral("shapes"), QStringLiteral("shapesV11"));
    add(QStringLiteral("importReplacement"), QStringLiteral("groupsV11"), QStringLiteral("groupsPresurfaced"));
}

void TestViewCore::scenario()
{
    QFETCH(QString, scenario);
    QFETCH(QString, file);
    QFETCH(QString, second);
    QFETCH(QString, reopen);

    QTemporaryDir temporary(QDir::tempPath() + QStringLiteral("/spiersview-test-XXXXXX"));
    QVERIFY(temporary.isValid());
    temporary.setAutoRemove(qEnvironmentVariable("SPIERS_TEST_KEEP_FILES") != QStringLiteral("1"));
    const QString work = QDir::fromNativeSeparators(temporary.path());

    const QString opened = copyDataFile(file, work);
    QVERIFY2(!opened.isEmpty(), qPrintable(QStringLiteral("cannot copy ") + file));
    QString secondCopy;
    if (!second.isEmpty())
    {
        secondCopy = copyDataFile(second, work + QStringLiteral("/second"));
        QVERIFY2(!secondCopy.isEmpty(), qPrintable(QStringLiteral("cannot copy ") + second));
    }

    QStringList lines;
    QVERIFY2(runChild(scenario, opened, secondCopy, work, &lines), qPrintable(lines.join(QLatin1Char('\n'))));
    if (!reopen.isEmpty())
    {
        // What was written, opened in a fresh viewer
        const QString written = work + QLatin1Char('/') + reopen;
        lines << QStringLiteral("[reopened %1]").arg(reopen);
        if (QFile::exists(written))
        {
            QStringList reopened;
            QVERIFY2(runChild(QStringLiteral("open"), written, QString(), work, &reopened), qPrintable(reopened.join(QLatin1Char('\n'))));
            lines << reopened;
        }
        else
        {
            lines << QStringLiteral("not written");
        }
    }
    VERIFY_GOLDEN(QString::fromLatin1(QTest::currentDataTag()), lines);
}

bool TestViewCore::runChild(const QString &name, const QString &file, const QString &second, const QString &work, QStringList *lines)
{
    const QString out = work + QStringLiteral("/scenario-output.txt");
    QFile::remove(out);
    QStringList arguments{QStringLiteral("--scenario"), name, QStringLiteral("--file"), file, QStringLiteral("--work"), work,
                          QStringLiteral("--out"), out};
    if (!second.isEmpty())
    {
        arguments << QStringLiteral("--second") << second;
    }

    QProcess child;
    child.setProcessChannelMode(QProcess::MergedChannels);
    child.start(QCoreApplication::applicationFilePath(), arguments);
    if (!child.waitForStarted(30000))
    {
        *lines << QStringLiteral("the scenario process did not start");
        return false;
    }
    if (!child.waitForFinished(CHILD_TIMEOUT_MS))
    {
        child.kill();
        child.waitForFinished(5000);
        *lines << QStringLiteral("scenario %1 timed out (output file %2); its output:").arg(name)
                  .arg(QFile::exists(out) ? QStringLiteral("written") : QStringLiteral("not written"))
               << QString::fromLocal8Bit(child.readAll());
        return false;
    }
    const QString console = QString::fromLocal8Bit(child.readAll());
    if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0)
    {
        *lines << QStringLiteral("scenario %1 ended with exit code %2; its output:").arg(name).arg(child.exitCode()) << console;
        return false;
    }

    QFile output(out);
    if (!output.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        *lines << QStringLiteral("scenario %1 wrote no output; its console:").arg(name) << console;
        return false;
    }
    const QString text = QString::fromUtf8(output.readAll());
    *lines << text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return true;
}
