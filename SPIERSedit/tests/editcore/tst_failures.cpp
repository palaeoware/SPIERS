/**
 * @file
 * Source: Failures reported without quitting: program errors, file reads and writes, ML cache files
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

#include "app/failurereport.h"
#include "editcoretests.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/panels/segmentspanel.h"
#include "io/fileio.h"
#include "project/projectmanager.h"
#include "project/slicewriter.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QTest>
#include <QThread>
#include <QTreeWidgetItem>

namespace
{

/**
 *
 * Queues an answer for the next message box: records its title and text in
 * @p seen (newlines as \\n) and clicks its button labelled @p button.
 *
 **/
void answerNextBox(const QString &button, QStringList *seen, const std::function<void()> &beforeClicking = nullptr)
{
    DialogResponder::instance()->pushHandler([button, seen, beforeClicking](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr)
        {
            return false;
        }
        seen->append(box->windowTitle() + QStringLiteral(": ") + box->text().replace(QLatin1Char('\n'), QStringLiteral("\\n")));
        for (QAbstractButton *candidate : box->buttons())
        {
            if (candidate->text() == button)
            {
                if (beforeClicking)
                {
                    beforeClicking();
                }
                candidate->click();
                return true;
            }
        }
        seen->append(QStringLiteral("no button ") + button);
        box->reject();
        return true;
    });
}

/// The contents of @p path, or "(none)" if it is not a readable file
QByteArray fileContents(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return QByteArray("(none)");
    }
    return file.readAll();
}

/// A working file path that cannot be written: a folder of that name is in its way
QString blockedPath(const QString &name)
{
    const QString path = Harness::projectRoot() + QStringLiteral("/") + name;
    QDir().mkpath(path);
    return path;
}

/// The working file @p prefix + slice @p slice's name + @p extension (as fileio.cpp names them)
QString workingFile(const QString &prefix, int slice, const QString &extension)
{
    const QString source = requireProject()->slices().fullFiles.at(slice);
    const int lastSeparator = qMax(source.lastIndexOf(QLatin1Char('\\')), source.lastIndexOf(QLatin1Char('/')));
    const int lastDot = source.lastIndexOf(QLatin1Char('.'));
    return source.left(lastSeparator) + QStringLiteral("/") + requireProject()->settingsFileName() + QStringLiteral("/") + prefix
           + source.mid(lastSeparator + 1, lastDot - lastSeparator - 1) + extension;
}

/// The bytes of the saved .spe file
QByteArray speFileBytes()
{
    QFile file(Harness::settingsFile());
    if (!file.open(QIODevice::ReadOnly))
    {
        return QByteArray();
    }
    return file.readAll();
}

}

void TestFailures::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("failures");
    spec.slices = 4;
    spec.seed = 77;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
}

void TestFailures::cleanup()
{
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * A program error tells the user and, with Carry on, leaves the program
 * running and nothing saved.
 *
 **/
void TestFailures::programErrorCanCarryOn()
{
    Harness::saveProject();
    const QByteArray saved = speFileBytes();
    requireProject()->setFileNotes(QStringLiteral("changed after saving"));
    QStringList seen;
    answerNextBox(QStringLiteral("Carry on"), &seen);
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Test check failed.");
    reportProgramError(QStringLiteral("Test check failed."));
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Program error: SPIERSedit has found an internal error:\\n\\nTest check failed.")), qPrintable(seen[0]));
    QCOMPARE(speFileBytes(), saved);
}

/// With Carry on and save, the project is saved and the program goes on
void TestFailures::programErrorCanCarryOnAndSave()
{
    Harness::saveProject();
    const QByteArray saved = speFileBytes();
    requireProject()->setFileNotes(QStringLiteral("changed, then saved by the error box"));
    QStringList seen;
    answerNextBox(QStringLiteral("Carry on and save"), &seen);
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Test check failed.");
    reportProgramError(QStringLiteral("Test check failed."));
    QCOMPARE(seen.size(), 1);
    QVERIFY(speFileBytes() != saved);
    QVERIFY(speFileBytes().contains(QByteArray("c\0h\0a\0n\0g\0e\0d\0,\0", 16)));
}

/// Off the GUI thread a program error is only logged: no dialog
void TestFailures::programErrorOffTheGuiThreadIsOnlyLogged()
{
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Worker check failed.");
    QThread *worker = QThread::create([]()
    {
        reportProgramError(QStringLiteral("Worker check failed."));
    });
    worker->start();
    QVERIFY(worker->wait(10000));
    delete worker;
    QCoreApplication::processEvents();
    QCOMPARE(DialogResponder::instance()->messages().size(), 0);
}

/**
 *
 * A working file the background writer cannot write: the user is told and
 * chooses Keep trying later. The data stays queued (a read still finds it)
 * and the next flush (a save) writes it once the file can be written.
 *
 **/
void TestFailures::writeFailureCanBeRetriedLater()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_later.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("later"));
    QTRY_COMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Could not save a working file: Could not write the working file")), qPrintable(seen[0]));
    QByteArray pending;
    QVERIFY(writer.pendingBytes(path, &pending));
    QCOMPARE(pending, QByteArray("later"));

    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("later"));
    QVERIFY(!writer.pendingBytes(path, &pending));
}

/// Retry now writes it again at once (here the folder in the way goes first)
void TestFailures::writeFailureCanBeRetriedNow()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_now.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [path]()
    {
        QDir(path).removeRecursively();
    });
    writer.writeBytes(path, QByteArray("now"));
    QTRY_COMPARE(seen.size(), 1);
    QTRY_COMPARE(fileContents(path), QByteArray("now"));
}

/// Stop trying drops the data: nothing is written, and nothing more is asked
void TestFailures::writeFailureCanBeStopped()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_stop.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Stop trying"), &seen);
    writer.writeBytes(path, QByteArray("stop"));
    QTRY_COMPARE(seen.size(), 1);
    QByteArray pending;
    QTRY_VERIFY(!writer.pendingBytes(path, &pending));
    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("(none)"));
    QCOMPARE(seen.size(), 1);
}

/// A newer write of a file whose last write failed replaces the held data: the newer data is what is written
void TestFailures::newerWriteReplacesAHeldOne()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_newer.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("older"));
    QTRY_COMPARE(seen.size(), 1);
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("newer"));
    QTRY_COMPARE(seen.size(), 2);
    QByteArray pending;
    QVERIFY(writer.pendingBytes(path, &pending));
    QCOMPARE(pending, QByteArray("newer"));

    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("newer"));
}

/**
 *
 * Masks written straight to their file (as resample does) when a folder is
 * in the way: Retry now writes them once the way is clear; Stop trying
 * leaves the file unwritten. It used to quit.
 *
 **/
void TestFailures::directMaskWriteFailureCanBeRetriedOrStopped()
{
    requireProject()->sliceWriter().flush();
    const QString path = workingFile(QStringLiteral("m_"), 1, QStringLiteral(".bmp"));
    const QString moved = path + QStringLiteral(".moved");
    QFile::remove(moved);
    const bool hadFile = QFile::exists(path); // a slice with no masks yet has none
    if (hadFile)
    {
        QVERIFY(QFile::rename(path, moved));
    }
    const ProjectGeometry geometry = requireProject()->geometry();
    const QByteArray masks(geometry.fwidth * geometry.fheight, 7);

    QVERIFY(QDir().mkpath(path));
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [path]()
    {
        QDir(path).removeRecursively();
    });
    SimpleSaveMasks(1, masks);
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].contains(QStringLiteral("Could not write the masks file")), qPrintable(seen[0]));
    QByteArray read;
    QVERIFY(SimpleLoadMasks(1, masks.size(), &read));
    QCOMPARE(read, masks);

    QVERIFY(QFile::remove(path));
    QVERIFY(QDir().mkpath(path));
    answerNextBox(QStringLiteral("Stop trying"), &seen);
    SimpleSaveMasks(1, masks);
    QCOMPARE(seen.size(), 2);
    QVERIFY(QFileInfo(path).isDir());

    QVERIFY(QDir(path).removeRecursively());
    if (hadFile)
    {
        QVERIFY(QFile::rename(moved, path));
    }
}

/**
 *
 * Deleting a segment renames the later segments' files. One that cannot be
 * renamed (held open here) is reported; Retry now renames it once it is
 * free. It used to quit, part way through.
 *
 **/
void TestFailures::segmentFileRenameFailureCanBeRetried()
{
    while (requireProject()->segmentCount() < 3)
    {
        Harness::invokeWindowSlot("on_SegmentAdd_pressed");
    }
    WriteAllData(requireProject()->currentFile());
    requireProject()->sliceWriter().flush();
    QString third = workingFile(QStringLiteral("s3_"), 0, QStringLiteral(".bmp"));
    if (!QFile::exists(third))
    {
        third = workingFile(QStringLiteral("s3_"), 0, QStringLiteral(".png"));
    }
    QVERIFY2(QFile::exists(third), qPrintable(third));
    const QByteArray thirdBytes = fileContents(third);
    const QString second = QString(third).replace(QStringLiteral("/s3_"), QStringLiteral("/s2_"));

    for (int i = 0; i < requireProject()->segmentCount(); i++)
    {
        Harness::window()->segmentsPanel->item(i)->setSelected(i == 1);
    }
    QFile holder(third);
    QVERIFY(holder.open(QIODevice::ReadOnly)); // Windows does not rename an open file
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || box->windowTitle() != QStringLiteral("Delete Segments"))
        {
            return false;
        }
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [&holder]()
    {
        holder.close();
    });
    Harness::invokeWindowSlot("on_SegmentDelete_pressed");
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].contains(QStringLiteral("Could not rename the segment file")), qPrintable(seen[0]));
    QCOMPARE(requireProject()->segmentCount(), 2);
    QVERIFY(!QFile::exists(third));
    QCOMPARE(fileContents(second), thirdBytes);
}
