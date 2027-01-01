/**
 * @file
 * Source: Tests of the dataset check: a project's files checked once, and fixed as the user chooses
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

#include "app/guistate.h"
#include "editcoretests.h"
#include "gui/dialogs/datasetcheckdialog.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/mainwindow/mainwindow.h"
#include "io/datasetcheck.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/workingfilepaths.h"
#include "io/spe/speformat.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include "project/slicewriter.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>

#include <functional>

namespace {

/// The project the suite checks, and the other it opens meanwhile
const QString CHECKED_NAME = QStringLiteral("datasetcheck");
const QString OTHER_NAME = QStringLiteral("datasetcheck_other");

/// Masks the checked project has (0 to 2)
constexpr int MASKS = 3;

/// The checked project's working slices' source images (initTestCase()): the paths below name its files whichever project is open
QStringList checkedSources;

/// The working slice @p slice's source image in the checked project
QString sourcePath(int slice)
{
    return checkedSources.at(slice);
}

/// The masks file of working slice @p slice of the checked project
QString masksPath(int slice)
{
    return masksFilePath(sourcePath(slice), CHECKED_NAME);
}

/// The locks file of working slice @p slice of the checked project
QString locksPath(int slice)
{
    return locksFilePath(sourcePath(slice), CHECKED_NAME);
}

/// The bytes of @p path
QByteArray fileBytes(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// Writes @p bytes to @p path, replacing it
bool writeBytes(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

/// The mask numbers in the masks file @p path, decompressed if it is not @p pixelCount bytes
QByteArray maskNumbers(const QString &path, qsizetype pixelCount)
{
    const QByteArray stored = fileBytes(path);
    return stored.size() == pixelCount ? stored : qUncompress(stored);
}

/// The .spe file @p path as read
SpeData readSpeFile(const QString &path)
{
    SpeData data;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return data;
    }
    QDataStream in(&file);
    setUpSpeStream(in);
    int version = 0;
    if (readSpeHeader(in, version))
    {
        data.version = version;
        readSpe(in, data);
    }
    return data;
}

/// Whether @p checks has every check of this build passed in its current version
bool allPassed(const QList<ProjectHealthCheck> &checks)
{
    return dueDatasetChecks(checks).isEmpty();
}

/// Whether @p checks records @p name as not passed
bool recordedFailed(const QList<ProjectHealthCheck> &checks, const QString &name)
{
    for (const ProjectHealthCheck &check : checks)
    {
        if (check.name == name)
        {
            return !check.passed;
        }
    }
    return false;
}

/// The names of every check this build runs
QStringList everyCheck()
{
    QStringList names;
    for (const DatasetCheckInfo &check : datasetChecks())
    {
        names.append(check.name);
    }
    return names;
}

/**
 *
 * What to do in the next DatasetCheckDialog.
 *
 **/
struct DialogAnswer
{
    bool apply = false;          /// Apply (and open); else Stop or Cancel
    QMap<int, int> writeAs;      /// Each unknown number's choice (a mask number, or DatasetCheckDialog::NEW_MASK); absent: as suggested
    bool fixNumbers = true;      /// Leave the Rewrite box ticked
    bool fixWorkingFiles = true; /// Leave the masks and locks Set aside box ticked
    bool fixSegments = true;     /// Leave the segment images Set aside box ticked
};

/**
 *
 * Answers the next DatasetCheckDialog as @p answer says, recording in
 * @p rows each unknown number's row ("number slices pixels choice") and
 * which sections it shows ("numbers", "working", "segments", "sources").
 *
 **/
void answerDatasetCheck(const DialogAnswer &answer, QStringList *rows)
{
    DialogResponder::instance()->pushHandler([answer, rows](QWidget *widget) -> bool
    {
        DatasetCheckDialog *dialog = qobject_cast<DatasetCheckDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        QTableWidget *table = dialog->maskNumbersTable();
        for (int row = 0; table != nullptr && row < table->rowCount(); row++)
        {
            const int number = table->item(row, 0)->text().toInt();
            QComboBox *box = qobject_cast<QComboBox *>(table->cellWidget(row, DatasetCheckDialog::WRITE_AS_COLUMN));
            rows->append(QStringLiteral("%1 %2 %3 %4").arg(table->item(row, 0)->text(), table->item(row, 1)->text(), table->item(row, 2)->text(),
                                                           box->currentText()));
            if (answer.writeAs.contains(number))
            {
                box->setCurrentIndex(box->findData(answer.writeAs.value(number)));
            }
        }
        if (dialog->fixMaskNumbersBox() != nullptr)
        {
            rows->append(QStringLiteral("numbers"));
            dialog->fixMaskNumbersBox()->setChecked(answer.fixNumbers);
        }
        if (dialog->fixWorkingFilesBox() != nullptr)
        {
            rows->append(QStringLiteral("working"));
            dialog->fixWorkingFilesBox()->setChecked(answer.fixWorkingFiles);
        }
        if (dialog->fixSegmentImagesBox() != nullptr)
        {
            rows->append(QStringLiteral("segments"));
            dialog->fixSegmentImagesBox()->setChecked(answer.fixSegments);
        }
        (answer.apply ? dialog->applyButton() : dialog->stopButton())->click();
        return true;
    });
}

/**
 *
 * Answers the next message box with @p button (by its text), recording its
 * title and text in @p text.
 *
 **/
void answerBox(const QString &button, QString *text)
{
    DialogResponder::instance()->pushHandler([button, text](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr)
        {
            return false;
        }
        *text = box->windowTitle() + QStringLiteral(": ") + box->text();
        for (QAbstractButton *candidate : box->buttons())
        {
            if (candidate->text().remove(QLatin1Char('&')) == button)
            {
                candidate->click();
                return true;
            }
        }
        *text += QStringLiteral(" (no button ") + button + QLatin1Char(')');
        box->reject();
        return true;
    });
}

/// Opens the other project (File > New, the first time), closing the checked one
void openOtherProject()
{
    static QString otherSpe;
    QString error;
    if (otherSpe.isEmpty())
    {
        DatasetSpec spec;
        spec.name = OTHER_NAME;
        spec.slices = 2;
        spec.seed = 12;
        QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
        otherSpe = Harness::settingsFile();
        return;
    }
    QVERIFY2(Harness::openProject(otherSpe, &error), qPrintable(error));
}

/// Opens @p speFile through File > Open, @p answers queueing the answers to what is asked after the file dialog; whether it is the open project afterwards
bool openThrough(const QString &speFile, const std::function<void()> &answers = {})
{
    DialogResponder::instance()->answerNextFileDialog(speFile);
    if (answers)
    {
        answers();
    }
    Harness::invokeWindowSlot("fileOpen");
    Harness::stopBackgroundTimers();
    Harness::processEvents();
    return QDir::fromNativeSeparators(requireProject()->fullSettingsFileName()) == QDir::fromNativeSeparators(speFile);
}

/// Runs File > Check dataset files on the open project
void runCheckCommand()
{
    Harness::window()->actionCheckDatasetFiles->trigger();
    Harness::stopBackgroundTimers();
    Harness::processEvents();
}

}

/**
 *
 * The checked project: four slices, masks 0 to 2.
 *
 **/
void TestDatasetCheck::initTestCase()
{
    DatasetSpec spec;
    spec.name = CHECKED_NAME;
    spec.slices = 4;
    spec.seed = 31;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    for (int i = 1; i < MASKS; i++)
    {
        Harness::invokeWindowSlot("on_maskAdd_pressed");
    }
    QCOMPARE(requireProject()->maskSettings().size(), MASKS);
    m_speFile = Harness::settingsFile();
    checkedSources = requireProject()->slices().files;
    m_pixelCount = static_cast<qsizetype>(requireProject()->geometry().fwidth) * requireProject()->geometry().fheight;
    Harness::saveProject();
    qInfo("masks files decompressed with %s", qPrintable(datasetCheckDecompressor()));
}

void TestDatasetCheck::cleanup()
{
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * Writes mask numbers the project lacks into the checked project (open):
 * slice 1's file (compressed as the project stores it) holds 7 and 200,
 * slice 2's (stored as it is) 200 and the known mask 1. Unless @p keepChecks, the project's checks are
 * forgotten. Then saves it.
 *
 **/
void TestDatasetCheck::plantUnknownNumbers(bool keepChecks)
{
    const ProjectPtr project = requireProject();
    Harness::gotoSlice(0);
    project->sliceWriter().flush();
    QByteArray first(m_pixelCount, 0);
    first[0] = static_cast<char>(7);
    first[1] = static_cast<char>(200);
    writeMasksFileDirect(*project, 1, first);
    QByteArray second(m_pixelCount, 0);
    second[5] = static_cast<char>(200);
    second[6] = static_cast<char>(1);
    QVERIFY(writeBytes(masksPath(2), second));
    clearSliceCache(*project);
    if (!keepChecks)
    {
        project->setHealthChecks({});
    }
    Harness::saveProject();
}

/// File > New records every check passed (it made every working file itself), with its version and a date, shown in the Info panel
void TestDatasetCheck::newProjectsHaveEveryCheckPassed()
{
    const QList<ProjectHealthCheck> checks = requireProject()->healthChecks();
    QCOMPARE(checks.size(), datasetChecks().size());
    for (int i = 0; i < checks.size(); i++)
    {
        QCOMPARE(checks.at(i).name, datasetChecks().at(i).name);
        QCOMPARE(checks.at(i).version, datasetChecks().at(i).version);
        QVERIFY(checks.at(i).passed);
        QVERIFY(checks.at(i).when.isValid());
    }
    QVERIFY(allPassed(readSpeFile(m_speFile).healthChecks));
    const QLabel *label = Harness::window()->findChild<QLabel *>(QStringLiteral("healthChecksLabel"));
    QVERIFY(label != nullptr);
    QVERIFY2(label->text().contains(QStringLiteral("Mask numbers the project does not have: passed, version 1")), qPrintable(label->text()));
}

/**
 *
 * A check is due until its current version has passed: never run, run in
 * an older version, or run with problems left. Checks this build does not
 * know are kept and never due.
 *
 **/
void TestDatasetCheck::checksAreDueUntilTheCurrentVersionPassed()
{
    QList<ProjectHealthCheck> done = withChecksRecorded({}, {{QStringLiteral(DATASET_CHECK_MASK_NUMBERS), true},
        {QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES), false}
    });
    ProjectHealthCheck old;
    old.name = QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES);
    old.version = 0;
    old.passed = true;
    ProjectHealthCheck later;
    later.name = QStringLiteral("aCheckOfALaterBuild");
    later.version = 4;
    done << old << later;
    const QStringList due = dueDatasetChecks(done);
    QCOMPARE(due, QStringList({QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES), QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES),
                               QStringLiteral(DATASET_CHECK_SOURCE_IMAGES)
                              }));
    const QStringList reasons = dueDatasetCheckReasons(done, due);
    QVERIFY2(reasons.at(0).contains(QStringLiteral("found problems that were left")), qPrintable(reasons.at(0)));
    QVERIFY2(reasons.at(1).contains(QStringLiteral("updated since it ran")), qPrintable(reasons.at(1)));
    QVERIFY2(reasons.at(2).contains(QStringLiteral("never run")), qPrintable(reasons.at(2)));

    const QList<ProjectHealthCheck> recorded = withChecksRecorded(done, {{QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES), true}});
    QCOMPARE(recorded.size(), done.size());
    QCOMPARE(recorded.at(2).version, 1);
    QCOMPARE(recorded.at(3).name, QStringLiteral("aCheckOfALaterBuild"));
    QCOMPARE(recorded.at(3).version, 4);
}

/**
 *
 * The scan counts each unknown number's slices and pixels, in compressed and
 * uncompressed files, and finds a masks file it cannot decompress, a locks
 * file of the wrong size, a segment image of the wrong size and a missing
 * source image. A file that cannot be read is not counted for numbers.
 *
 **/
void TestDatasetCheck::scanFindsEveryKindOfProblem()
{
    plantUnknownNumbers(true);
    const ProjectPtr project = requireProject();
    const QByteArray masksBefore = fileBytes(masksPath(3));
    const QByteArray locksBefore = fileBytes(locksPath(0));
    QVERIFY(writeBytes(masksPath(3), QByteArray(100, static_cast<char>(250))));
    QVERIFY(writeBytes(locksPath(0), qCompress(QByteArray(10, 0))));
    const QString segmentFile = segmentFileStem(sourcePath(2), CHECKED_NAME, 0) + QStringLiteral(".bmp");
    const QByteArray segmentBefore = fileBytes(segmentFile);
    QImage small(3, 3, QImage::Format_Grayscale8);
    small.fill(0);
    QVERIFY(small.save(segmentFile));
    const QString source = sourcePath(3);
    QVERIFY(QFile::rename(source, source + QStringLiteral(".away")));

    DatasetCheckResult result;
    {
        ProgressDialog progress;
        QVERIFY(checkDatasetFiles(datasetFilesOf(*project), everyCheck(), progress, result));
    }
    QVERIFY(QFile::rename(source + QStringLiteral(".away"), source));
    QVERIFY(writeBytes(masksPath(3), masksBefore));
    QVERIFY(writeBytes(locksPath(0), locksBefore));
    QVERIFY(writeBytes(segmentFile, segmentBefore));

    QCOMPARE(result.slices, 4);
    QCOMPARE(result.unknownMaskNumbers.keys(), QList<int>({7, 200}));
    QCOMPARE(result.unknownMaskNumbers.value(7).slices, 1);
    QCOMPARE(result.unknownMaskNumbers.value(7).pixels, 1);
    QCOMPARE(result.unknownMaskNumbers.value(200).slices, 2);
    QCOMPARE(result.unknownMaskNumbers.value(200).pixels, 2);
    QCOMPARE(result.filesWithUnknownMasks, QStringList({masksPath(1), masksPath(2)}));
    QStringList working;
    for (const DatasetProblem &problem : result.workingFileProblems)
    {
        working.append(QFileInfo(problem.file).fileName() + QLatin1Char(' ') + problem.what);
    }
    QCOMPARE(working, QStringList({QFileInfo(locksPath(0)).fileName() + QStringLiteral(" holds 10 bytes; a slice needs %1").arg(QLocale().toString(2 * m_pixelCount)),
                                   QFileInfo(masksPath(3)).fileName() + QStringLiteral(" cannot be read or decompressed")
                                  }));
    QCOMPARE(result.segmentImageProblems.size(), 1);
    QCOMPARE(result.segmentImageProblems.first().file, segmentFile);
    QVERIFY2(result.segmentImageProblems.first().what.startsWith(QStringLiteral("is 3 x 3 pixels")), qPrintable(result.segmentImageProblems.first().what));
    QCOMPARE(result.sourceImageProblems.size(), 1);
    QCOMPARE(result.sourceImageProblems.first().file, source);
    QCOMPARE(result.sourceImageProblems.first().what, QStringLiteral("is missing"));
}

/**
 *
 * A project with checks due asks first, saying why and how big the check
 * is. Stop there leaves the open project as it was; Open without checking
 * opens it as before (unknown numbers read as mask 0), changes no file and
 * records nothing, so the next opening asks again.
 *
 **/
void TestDatasetCheck::openingAsksBeforeChecking()
{
    plantUnknownNumbers(false);
    const QByteArray speBefore = fileBytes(m_speFile);
    const QString firstPath = masksPath(1);
    const QByteArray firstBefore = fileBytes(firstPath);
    openOtherProject();

    QString question;
    QVERIFY(!openThrough(m_speFile, [&]() { answerBox(QStringLiteral("Stop"), &question); }));
    QVERIFY2(question.contains(QStringLiteral("one-off check")), qPrintable(question));
    QVERIFY2(question.contains(QStringLiteral("4 slices")), qPrintable(question));
    QVERIFY2(question.contains(QStringLiteral("never run")), qPrintable(question));
    QCOMPARE(requireProject()->settingsFileName(), OTHER_NAME);
    QCOMPARE(fileBytes(m_speFile), speBefore);

    QVERIFY(openThrough(m_speFile, [&]() { answerBox(QStringLiteral("Open without checking"), &question); }));
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY(requireProject()->healthChecks().isEmpty());
    QCOMPARE(requireProject()->maskSettings().size(), MASKS);
    QCOMPARE(fileBytes(firstPath), firstBefore);
    Harness::gotoSlice(1);
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        QCOMPARE(static_cast<int>(static_cast<uchar>(requireProject()->masks().at(0))), 0);
    }
    Harness::gotoSlice(0);
    Harness::saveProject();
    QVERIFY(readSpeFile(m_speFile).healthChecks.isEmpty());
}

/**
 *
 * Stop in the report, after checking, leaves the project that was open as
 * it was, and changes no file of the one not opened.
 *
 **/
void TestDatasetCheck::stopWhileOpeningKeepsTheOpenProject()
{
    const QByteArray speBefore = fileBytes(m_speFile);
    const QString firstPath = masksPath(1);
    const QString secondPath = masksPath(2);
    const QByteArray firstBefore = fileBytes(firstPath);
    const QByteArray secondBefore = fileBytes(secondPath);
    openOtherProject();

    QString question;
    QStringList rows;
    QVERIFY(!openThrough(m_speFile, [&]() { answerBox(QStringLiteral("Check now"), &question); answerDatasetCheck(DialogAnswer(), &rows); }));
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(rows, QStringList({QStringLiteral("7 1 1 New mask 3"), QStringLiteral("200 2 2 New mask 4"), QStringLiteral("numbers")}));
    QCOMPARE(requireProject()->settingsFileName(), OTHER_NAME);
    QVERIFY(guiState().active());
    QCOMPARE(fileBytes(m_speFile), speBefore);
    QCOMPARE(fileBytes(firstPath), firstBefore);
    QCOMPARE(fileBytes(secondPath), secondBefore);
}

/**
 *
 * Apply and open rewrites the files as chosen (7 as the background, 200 as
 * a new mask 3), sets a damaged masks file aside, adds the mask and saves the project with every check passed; it then
 * opens with no question.
 *
 **/
void TestDatasetCheck::fixWhileOpeningRenumbersAndSaves()
{
    const QString damagedPath = masksPath(3);
    QVERIFY(writeBytes(damagedPath, QByteArray(100, static_cast<char>(250))));
    QString question;
    QStringList rows;
    DialogAnswer answer;
    answer.apply = true;
    answer.writeAs = {{7, 0}};
    QVERIFY(openThrough(m_speFile, [&]() { answerBox(QStringLiteral("Check now"), &question); answerDatasetCheck(answer, &rows); }));
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    // Row 7 is read, then set to mask 0: 200 moves up to the first new number
    QCOMPARE(rows, QStringList({QStringLiteral("7 1 1 New mask 3"), QStringLiteral("200 2 2 New mask 3"), QStringLiteral("numbers"), QStringLiteral("working")}));

    const ProjectPtr project = requireProject();
    QCOMPARE(project->maskSettings().size(), MASKS + 1);
    QCOMPARE(project->maskSettings().at(MASKS)->name, QStringLiteral("Unknown mask 200"));
    QVERIFY(allPassed(project->healthChecks()));

    const QByteArray first = maskNumbers(masksPath(1), m_pixelCount);
    QCOMPARE(static_cast<int>(static_cast<uchar>(first.at(0))), 0);
    QCOMPARE(static_cast<int>(static_cast<uchar>(first.at(1))), MASKS);
    const QByteArray second = maskNumbers(masksPath(2), m_pixelCount);
    QCOMPARE(static_cast<int>(static_cast<uchar>(second.at(5))), MASKS);
    QCOMPARE(static_cast<int>(static_cast<uchar>(second.at(6))), 1);
    QVERIFY(!QFile::exists(damagedPath));
    QVERIFY(QFile::exists(damagedPath + QStringLiteral(".damaged")));
    QVERIFY(QFile::remove(damagedPath + QStringLiteral(".damaged")));

    const SpeData saved = readSpeFile(m_speFile);
    QVERIFY(allPassed(saved.healthChecks));
    QCOMPARE(saved.masks.size(), MASKS + 1);
    QCOMPARE(saved.masks.at(MASKS).name, QStringLiteral("Unknown mask 200"));

    openOtherProject();
    QVERIFY(openThrough(m_speFile)); // every check passed: no question (cleanup() fails on one)
    QCOMPARE(requireProject()->maskSettings().size(), MASKS + 1);
}

/**
 *
 * A problem the user leaves (its box unticked) is recorded as not passed,
 * the others as passed; the next opening asks again, for that check only.
 *
 **/
void TestDatasetCheck::leftProblemsAreAskedAboutAgain()
{
    const ProjectPtr project = requireProject();
    Harness::gotoSlice(0);
    project->sliceWriter().flush();
    const QString locks = locksPath(2);
    const QByteArray locksBefore = fileBytes(locks);
    QVERIFY(writeBytes(locks, qCompress(QByteArray(10, 0))));
    clearSliceCache(*project);

    QStringList rows;
    DialogAnswer answer;
    answer.apply = true;
    answer.fixWorkingFiles = false;
    answerDatasetCheck(answer, &rows);
    runCheckCommand();
    QCOMPARE(rows, QStringList({QStringLiteral("working")}));
    QCOMPARE(fileBytes(locks), qCompress(QByteArray(10, 0)));
    const QList<ProjectHealthCheck> checks = readSpeFile(m_speFile).healthChecks;
    QVERIFY(recordedFailed(checks, QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES)));
    QVERIFY(recordedFailed(checks, QStringLiteral(DATASET_CHECK_MASK_NUMBERS))); // a masks or locks file left is not checked for numbers
    QCOMPARE(dueDatasetChecks(checks), QStringList({QStringLiteral(DATASET_CHECK_MASK_NUMBERS), QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES)}));

    openOtherProject();
    QString question;
    QVERIFY(openThrough(m_speFile, [&]() { answerBox(QStringLiteral("Open without checking"), &question); }));
    QVERIFY2(question.contains(QStringLiteral("found problems that were left")), qPrintable(question));
    QVERIFY2(!question.contains(QStringLiteral("Segment images")), qPrintable(question));
    QVERIFY(writeBytes(locks, locksBefore));
    requireProject()->setHealthChecks(withChecksRecorded(requireProject()->healthChecks(), {{QStringLiteral(DATASET_CHECK_MASK_NUMBERS), true},
        {QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES), true}
    }));
    Harness::saveProject();
}

/**
 *
 * Masks files copied in after the check go unseen at opening (they read as
 * mask 0); File > Check dataset files finds them. Cancel changes nothing;
 * Apply renumbers the files, adds the mask, shows the slice with the new
 * number and clears the undo history (the files changed outside it). A
 * clean project: the command says so.
 *
 **/
void TestDatasetCheck::checkCommandFixesAnOpenProject()
{
    const ProjectPtr project = requireProject();
    const int masks = static_cast<int>(project->maskSettings().size());
    Harness::gotoSlice(0);
    project->sliceWriter().flush();
    QByteArray planted(m_pixelCount, 0);
    planted[3] = static_cast<char>(150);
    writeMasksFileDirect(*project, 1, planted);
    clearSliceCache(*project);
    Harness::gotoSlice(1);
    {
        PixelBuffersLocker pixelsLocker(*project);
        QCOMPARE(static_cast<int>(static_cast<uchar>(project->masks().at(3))), 0);
    }
    const QByteArray before = fileBytes(masksPath(1));

    QStringList rows;
    answerDatasetCheck(DialogAnswer(), &rows);
    runCheckCommand();
    QCOMPARE(rows, QStringList({QStringLiteral("150 1 1 New mask %1").arg(masks), QStringLiteral("numbers")}));
    QCOMPARE(fileBytes(masksPath(1)), before);
    QCOMPARE(project->maskSettings().size(), masks);

    rows.clear();
    DialogAnswer answer;
    answer.apply = true;
    answerDatasetCheck(answer, &rows);
    runCheckCommand();
    QCOMPARE(rows.size(), 2);
    QCOMPARE(project->maskSettings().size(), masks + 1);
    QCOMPARE(static_cast<int>(static_cast<uchar>(maskNumbers(masksPath(1), m_pixelCount).at(3))), masks);
    {
        PixelBuffersLocker pixelsLocker(*project);
        QCOMPARE(static_cast<int>(static_cast<uchar>(project->masks().at(3))), masks);
    }
    QVERIFY(allPassed(project->healthChecks()));
    QCOMPARE(project->undoHistory().undoSteps().size(), 1); // only the new start step
    QVERIFY(allPassed(readSpeFile(m_speFile).healthChecks));

    QString message;
    answerBox(QStringLiteral("OK"), &message);
    runCheckCommand();
    QVERIFY2(message.contains(QStringLiteral("found no problems")), qPrintable(message));
    Harness::gotoSlice(0);
}
