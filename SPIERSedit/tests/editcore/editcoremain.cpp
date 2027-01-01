/**
 * @file
 * Source: Runner for the SPIERSedit characterisation test suites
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
 * Usage: tst_editcore [--suite NAME]... [--benchmarks] [Qt Test options]
 *
 *   --suite NAME   run only the named suite (repeatable): ProjectLifecycle,
 *                  Editing, Generation, Export, SpeFile, Failures, DatasetCheck, Concurrency,
 *                  Benchmarks, RealData (the last two only when named)
 *   --benchmarks   also run the Benchmarks suite (left out by default)
 *
 * Environment:
 *   SPIERS_UPDATE_GOLDEN=1    rewrite the golden files instead of comparing
 *   SPIERS_STRESS_ROUNDS=N    rounds for the concurrency stress tests
 *   SPIERS_TEST_KEEP_FILES=1  keep the generated projects in the temp folder
 *   SPIERS_REALDATA_DIR=PATH  folder of real datasets for the RealData suite
 *   SPIERS_CACHE_COMPRESSION=N       slice cache compression level for the run (0-9)
 *   SPIERS_TEST_CACHE_MB=N           slice cache size for the run (0: one slice)
 *   SPIERS_TEST_WRITE_DELAY_MS=N     slow every background slice write by N ms
 *
 * The scripts in tests/scripts build and run this program (fullcheck.sh runs the full check).
 *
 **/

#include "editcoretests.h"
#include "app/globals.h"
#include "testharness.h"

#include <QApplication>
#include <QImageReader>
#include <QSurfaceFormat>
#include <QTest>

#include <cstdio>
#include <cstdlib>

namespace {

/**
 *
 * Nothing in SPIERSedit should call exit() (the fatal Error() is gone). This turns any
 * exit() before the suites finish into a failure (exit code 3), reports the
 * dialogs seen, and restores the developer's settings.
 *
 **/
void exitGuard()
{
    if (!Harness::finishedNormally())
    {
        std::fprintf(stderr, "FATAL: the application called exit() during the tests\n");
        const QStringList messages = DialogResponder::instance()->messages();
        for (const QString &message : messages)
        {
            std::fprintf(stderr, "  dialog seen: %s\n", qPrintable(message));
        }
        std::fflush(stderr);
        SettingsGuard::restoreOriginal();
        Harness::cleanup();
        std::_Exit(3);
    }
}

}

int main(int argc, char **argv)
{
    // Mirrors SPIERSedit's main() so the code under test runs in the same environment.
    QImageReader::setAllocationLimit(2048);
    QSurfaceFormat surfaceFormat;
    surfaceFormat.setMajorVersion(GL_MAJOR);
    surfaceFormat.setMinorVersion(GL_MINOR);
    surfaceFormat.setRenderableType(QSurfaceFormat::OpenGL);
    surfaceFormat.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // Qt's own file dialogs can be answered by the DialogResponder; native ones cannot.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);

    QApplication app(argc, argv);

    QStringList suites;
    bool benchmarks = false;
    QStringList passThrough;
    const QStringList arguments = app.arguments();
    passThrough.append(arguments.first());
    for (int i = 1; i < arguments.count(); i++)
    {
        if (arguments.at(i) == QStringLiteral("--suite") && i + 1 < arguments.count())
        {
            suites.append(arguments.at(++i));
        }
        else if (arguments.at(i) == QStringLiteral("--benchmarks"))
        {
            benchmarks = true;
        }
        else
        {
            passThrough.append(arguments.at(i));
        }
    }

    SettingsGuard settingsGuard;
    std::atexit(exitGuard);

    TestProjectLifecycle projectLifecycle;
    TestEditing editing;
    TestGeneration generation;
    TestExport exportTests;
    TestLiveLink liveLink;
    TestSpeFile speFile;
    TestFailures failureTests;
    TestDatasetCheck datasetCheck;
    TestConcurrency concurrency;
    TestBenchmarks benchmarkTests;
    TestRealData realData;

    struct Suite
    {
        QString name;
        QObject *object;
        bool runByDefault;
    };
    const QList<Suite> allSuites =
    {
        {QStringLiteral("ProjectLifecycle"), &projectLifecycle, true},
        {QStringLiteral("Editing"), &editing, true},
        {QStringLiteral("Generation"), &generation, true},
        {QStringLiteral("Export"), &exportTests, true},
        {QStringLiteral("LiveLink"), &liveLink, true},
        {QStringLiteral("SpeFile"), &speFile, true},
        {QStringLiteral("Failures"), &failureTests, true},
        {QStringLiteral("DatasetCheck"), &datasetCheck, true},
        {QStringLiteral("Concurrency"), &concurrency, true},
        {QStringLiteral("Benchmarks"), &benchmarkTests, false},
        {QStringLiteral("RealData"), &realData, false},
    };

    int failures = 0;
    for (const Suite &suite : allSuites)
    {
        const bool selected = suites.isEmpty() ? (suite.runByDefault || (benchmarks && suite.object == &benchmarkTests)) : suites.contains(suite.name);
        if (!selected)
        {
            continue;
        }
        // "-o file,format" would be overwritten by each suite: give every suite its own file.
        QStringList suiteArguments = passThrough;
        for (int i = 1; i + 1 < suiteArguments.count(); i++)
        {
            if (suiteArguments.at(i) == QStringLiteral("-o"))
            {
                QString target = suiteArguments.at(i + 1);
                const int comma = target.lastIndexOf(QLatin1Char(','));
                QString fileName = comma >= 0 ? target.left(comma) : target;
                const QString format = comma >= 0 ? target.mid(comma) : QString();
                if (fileName != QStringLiteral("-"))
                {
                    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
                    fileName = dot > 0 ? fileName.left(dot) + QLatin1Char('-') + suite.name + fileName.mid(dot)
                               : fileName + QLatin1Char('-') + suite.name;
                }
                suiteArguments[i + 1] = fileName + format;
            }
        }
        failures += QTest::qExec(suite.object, suiteArguments);
    }

    Harness::finishedNormally() = true;
    Harness::cleanup();
    SettingsGuard::restoreOriginal();

    // Leave without destroying the MainWindow: its destructor saves the open
    // test project and rewrites the global preferences.
    std::fflush(stdout);
    std::fflush(stderr);
    std::_Exit(failures > 0 ? 1 : 0);
}
