/**
 * @file
 * Source: Runner for the SPIERSview characterisation tests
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

/**
 *
 * Usage: tst_viewcore [Qt Test options]
 *   Runs the tests (tst_viewcore.h); each row starts this program again as a scenario process.
 *
 * tst_viewcore --scenario NAME --file PATH --work FOLDER --out FILE [--second PATH]
 *   Runs one scenario in this process (viewscenarios.h) and writes its lines to FILE.
 *   Exit code 0 when the scenario ran (what it found is in FILE), 2 for bad arguments,
 *   3 if the program called exit() during the scenario.
 *
 **/

#include "tst_viewcore.h"
#include "viewdialogresponder.h"
#include "viewscenarios.h"

#include <QApplication>
#include <QFile>
#include <QTest>
#include <QTimer>

#include <cstdio>
#include <cstdlib>

namespace {

bool scenarioFinished = false;

/**
 *
 * Nothing in SPIERSview should call exit() while a scenario runs. This turns such an
 * exit() into exit code 3, and reports the dialogs seen.
 *
 **/
void exitGuard()
{
    if (!scenarioFinished)
    {
        std::fprintf(stderr, "FATAL: the application called exit() during the scenario\n");
        const QStringList messages = ViewDialogResponder::instance()->messages();
        for (const QString &message : messages)
        {
            std::fprintf(stderr, "  dialog seen: %s\n", qPrintable(message));
        }
        std::fflush(stderr);
        std::_Exit(3);
    }
}

/// The value after @p option in @p arguments, or an empty string
QString optionValue(const QStringList &arguments, const QString &option)
{
    const qsizetype place = arguments.indexOf(option);
    return place >= 0 && place + 1 < arguments.count() ? arguments.at(place + 1) : QString();
}

int runScenarioProcess(const QStringList &arguments)
{
    ScenarioRun run;
    run.name = optionValue(arguments, QStringLiteral("--scenario"));
    run.file = optionValue(arguments, QStringLiteral("--file"));
    run.second = optionValue(arguments, QStringLiteral("--second"));
    run.work = optionValue(arguments, QStringLiteral("--work"));
    const QString out = optionValue(arguments, QStringLiteral("--out"));
    if (run.name.isEmpty() || run.file.isEmpty() || run.work.isEmpty() || out.isEmpty())
    {
        std::fprintf(stderr, "--scenario, --file, --work and --out are needed\n");
        return 2;
    }

    std::atexit(exitGuard);
    prepareViewerApplication();

    // Run inside the event loop, as the program's start does: QCoreApplication::quit() does nothing outside it
    QTimer::singleShot(0, qApp, [run, out]()
    {
        QStringList lines;
        const bool isRun = runScenario(run, &lines);
        QFile file(out);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            std::fprintf(stderr, "cannot write %s\n", qPrintable(out));
            QCoreApplication::exit(2);
            return;
        }
        file.write(lines.join(QLatin1Char('\n')).toUtf8());
        file.write("\n");
        file.close();
        std::fprintf(stderr, "output written\n");
        // End here, as main() does after the event loop: leaving the loop has hung now and then (about one row in
        // 350, after the output was written), and nothing after this point is under test
        scenarioFinished = true;
        std::fflush(stdout);
        std::fflush(stderr);
        std::_Exit(isRun ? 0 : 2);
    });
    return QApplication::exec();
}

}

int main(int argc, char **argv)
{
    prepareViewerEnvironment();
    QApplication app(argc, argv);
    const QStringList arguments = app.arguments();

    int result = 0;
    if (arguments.contains(QStringLiteral("--scenario")))
    {
        result = runScenarioProcess(arguments);
    }
    else
    {
        TestViewCore tests;
        result = QTest::qExec(&tests, argc, argv);
    }

    // Leave without destroying the window: as in the application, nothing after this is under test
    scenarioFinished = true;
    std::fflush(stdout);
    std::fflush(stderr);
    std::_Exit(result);
}
