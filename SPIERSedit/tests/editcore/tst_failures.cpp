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
#include "io/fileio.h"
#include "project/projectmanager.h"
#include "project/slicewriter.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QTest>
#include <QThread>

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
