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
#include "testharness.h"

#include <QAbstractButton>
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
void answerNextBox(const QString &button, QStringList *seen)
{
    DialogResponder::instance()->pushHandler([button, seen](QWidget *widget) -> bool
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
                candidate->click();
                return true;
            }
        }
        seen->append(QStringLiteral("no button ") + button);
        box->reject();
        return true;
    });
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
