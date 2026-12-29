/**
 * @file
 * Source: Segment generation and display composite characterisation tests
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

#include "app/appsettings.h"
#include "project/curve.h"
#include "app/guistate.h"
#include "gui/views/paintbrush.h"
#include "processing/curves.h"
#include "processing/beamhardening.h"
#include "processing/display.h"
#include "editcoretests.h"
#include "app/globals.h"
#include "io/fileio.h"
#include "io/slices/maskfiles.h"
#include "project/mask.h"
#include "io/slices/slicefiles.h"
#include "ml/features/mlfeature.h"
#include "ml/mlfeaturepresets.h"
#include "ml/mlfileio.h"
#include "ml/mlinterface.h"
#include "gui/dialogs/progressdialog.h"
#include "project/projectmanager.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/dialogs/resampledialog.h"
#include "project/segment.h"
#include "statedump.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QTableWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTest>
#include <QTimer>

extern QImage generateThresh(Project &project);

namespace {

bool generationProject(const QString &name, QString *error)
{
    DatasetSpec spec;
    spec.name = name;
    spec.slices = 12;
    spec.seed = 202;
    return Harness::createProject(spec, 1, error);
}

/**
 *
 * Two segments (bright material by linear generation, the rest by range),
 * locked training labels on slices 2, 6 and 9, and the Colour (simple)
 * preset: a project ready to train. Leaves slice 0 current.
 *
 **/
void setUpMachineLearningLabels()
{
    // Segment 0: bright material (linear); segment 1: everything darker (range).
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_SegmentAdd_pressed");
    Harness::fixRandomColours();
    QCOMPARE(requireProject()->segmentCount(), 2);
    requireProject()->setCurrentSegment(1);
    requireProject()->segments()[1]->RangeBase = 0;
    requireProject()->segments()[1]->RangeTop = 90;
    Harness::pressGenerate(2);
    requireProject()->setCurrentSegment(0);

    // Locked pixels are the training labels.
    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    const int slices[] = {2, 6, 9};
    for (int slice : slices)
    {
        Harness::gotoSlice(slice);
        guiState().brush().lock(40, 40, 255);    // inside the sphere
        guiState().brush().lock(8, 8, 255);      // background corner
        guiState().brush().lock(90, 68, 255);    // other background corner
    }
    Harness::gotoSlice(0);

    // A new project has no ML features; use the Colour (simple) preset from the ML menu.
    Harness::window()->applyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
    Harness::processEvents(200);
}

/**
 *
 * Watches the machine-learning progress dialog: the title of each one shown,
 * and the slices its "Slice N Feature: ..." text names as it is drawn. With
 * cancelOnShow, presses the dialog's Cancel as soon as it is shown.
 *
 **/
class MLProgressWatcher : public QObject
{
public:
    QStringList titles;   /// The window title of each dialog shown
    QSet<int> slices;     /// The slices named in the dialog's text
    bool cancelOnShow = false;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show && watched->inherits("MLUpdateBlockingDialog"))
        {
            QWidget *dialog = static_cast<QWidget *>(watched);
            titles.append(dialog->windowTitle());
            QPushButton *cancel = dialog->findChild<QPushButton *>();
            if (cancelOnShow && cancel != nullptr)
            {
                // Queued: the dialog takes it while it processes events during the work
                QMetaObject::invokeMethod(cancel, &QPushButton::click, Qt::QueuedConnection);
            }
        }
        else if (event->type() == QEvent::Paint && watched->parent() != nullptr && watched->parent()->inherits("MLUpdateBlockingDialog"))
        {
            QLabel *label = qobject_cast<QLabel *>(watched);
            static const QRegularExpression slicePattern(QStringLiteral("^Slice (\\d+) Feature"));
            const QRegularExpressionMatch match = label != nullptr ? slicePattern.match(label->text()) : QRegularExpressionMatch();
            if (match.hasMatch())
            {
                slices.insert(match.captured(1).toInt());
            }
        }
        return false;
    }
};

}

void TestGeneration::initTestCase()
{
    QVERIFY(Harness::window() != nullptr);
}

void TestGeneration::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

void TestGeneration::linearGeneration()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_linear"), &error), qPrintable(error));
    requireProject()->segments()[0]->LinPercent[0] = 60;
    requireProject()->segments()[0]->LinPercent[1] = 30;
    requireProject()->segments()[0]->LinPercent[2] = 10;
    requireProject()->segments()[0]->LinGlobal = 120;
    Harness::pressGenerate(0);

    VERIFY_GOLDEN(QStringLiteral("generation_linear_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("generation_linear_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * A greyscale source stack: the source rows are padded to a multiple of 4
 * bytes (98 pixels wide, so cwidth4 is 100), and the grey branches of the
 * linear and range generators and of the display read through that stride.
 * Saving and reopening must recompute the same format.
 *
 **/
void TestGeneration::greyscaleSourceGeneration()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("generation_grey");
    spec.slices = 6;
    spec.seed = 303;
    spec.greyscale = true;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    requireProject()->segments()[0]->LinPercent[0] = 50;
    requireProject()->segments()[0]->LinPercent[1] = 30;
    requireProject()->segments()[0]->LinPercent[2] = 20;
    requireProject()->segments()[0]->LinGlobal = 110;
    Harness::pressGenerate(0);
    VERIFY_GOLDEN(QStringLiteral("generation_grey_linear_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("generation_grey_linear_files"), dumpWorkingFiles(Harness::projectRoot()));

    requireProject()->segments()[0]->RangeBase = 70;
    requireProject()->segments()[0]->RangeTop = 160;
    Harness::pressGenerate(2);
    VERIFY_GOLDEN(QStringLiteral("generation_grey_range_files"), dumpWorkingFiles(Harness::projectRoot()));

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    DatasetSpec other;
    other.name = QStringLiteral("generation_grey_other");
    other.slices = 3;
    other.seed = 7;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("generation_grey_reopened_state"), dumpProjectState(Harness::projectRoot()));
}

void TestGeneration::rangeGeneration()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_range"), &error), qPrintable(error));
    requireProject()->segments()[0]->RangeBase = 60;
    requireProject()->segments()[0]->RangeTop = 170;
    Harness::pressGenerate(2);

    VERIFY_GOLDEN(QStringLiteral("generation_range_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("generation_range_files"), dumpWorkingFiles(Harness::projectRoot()));
}

void TestGeneration::localContrastGeneration()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_lce"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::pressGenerate(3);

    VERIFY_GOLDEN(QStringLiteral("generation_lce_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("generation_lce_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * The image the editor paints (generateThresh) under each combination of the
 * threshold / masks / segments display flags, with a mask and a lock painted.
 *
 **/
void TestGeneration::displayComposite()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_display"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(40, 30, 1);
    guiState().brush().lock(20, 50, 255);

    QStringList lines;
    const ProjectDisplaySettings savedDisplay = requireProject()->displaySettings();
    for (int combination = 0; combination < 8; combination++)
    {
        requireProject()->updateDisplaySettings([combination](ProjectDisplaySettings &display)
        {
            display.showThreshold = (combination & 1) != 0;
            display.showMasks = (combination & 2) != 0;
            display.showSegments = (combination & 4) != 0;
        });
        const ProjectDisplaySettings display = requireProject()->displaySettings();
        const QImage composite = generateThresh(*requireProject());
        lines.append(QStringLiteral("thresh=%1 masks=%2 segs=%3 -> %4")
                     .arg(display.showThreshold).arg(display.showMasks).arg(display.showSegments)
                     .arg(hashImage(composite)));

        // Format_RGB32 requires every pixel's fourth byte to be 0xFF.
        QCOMPARE(composite.format(), QImage::Format_RGB32);
        int badAlpha = 0;
        for (int y = 0; y < composite.height(); y++)
        {
            const QRgb *row = reinterpret_cast<const QRgb *>(composite.constScanLine(y));
            for (int x = 0; x < composite.width(); x++)
            {
                if (qAlpha(row[x]) != 255)
                {
                    badAlpha++;
                }
            }
        }
        QVERIFY2(badAlpha == 0, qPrintable(QStringLiteral("combination %1: %2 pixels without alpha 0xFF").arg(combination).arg(badAlpha)));
    }
    requireProject()->setDisplaySettings(savedDisplay);

    VERIFY_GOLDEN(QStringLiteral("generation_display_composite"), lines);
}

/**
 *
 * Machine learning segmentation end to end: two segments, locked training
 * pixels on three slices, Train, then Generate with the ML tab. Training uses
 * OpenCV random forests across QtConcurrent workers, so this is also the
 * coverage for that thread pool.
 *
 **/
void TestGeneration::machineLearningTrainAndGenerate()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }

    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml"), &error), qPrintable(error));

    setUpMachineLearningLabels();

    DialogResponder::instance()->reset();
    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
             qPrintable(QStringLiteral("training reported: ") + DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    Harness::pressGenerate(1);
    Harness::processEvents(200);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
             qPrintable(QStringLiteral("generation reported: ") + DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    VERIFY_GOLDEN(QStringLiteral("generation_ml_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Machine-learning work shows its progress in the ML dialog, and the dialog's
 * Cancel stops it: Calculate features goes through every selected slice,
 * but stops after the first when Cancel is pressed.
 *
 **/
void TestGeneration::machineLearningShowsProgressAndCanBeCancelled()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_progress"), &error), qPrintable(error));
    Harness::window()->applyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
    Harness::processEvents(200);
    Harness::selectAllSlices();
    const int sliceCount = requireProject()->slices().files.count();
    QVERIFY(sliceCount > 2);

    MLProgressWatcher watcher;
    qApp->installEventFilter(&watcher);
    auto removeWatcher = qScopeGuard([&watcher]
    {
        qApp->removeEventFilter(&watcher);
    });

    Harness::invokeWindowSlot("on_actionCalculate_Features_triggered");
    Harness::processEvents(100);
    QCOMPARE(watcher.titles, QStringList{QStringLiteral("Calculating Feature Data")});
    QCOMPARE(watcher.slices.size(), sliceCount);

    watcher.titles.clear();
    watcher.slices.clear();
    watcher.cancelOnShow = true;
    Harness::invokeWindowSlot("on_actionCalculate_Features_triggered");
    Harness::processEvents(100);
    QCOMPARE(watcher.titles, QStringList{QStringLiteral("Calculating Feature Data")});
    QCOMPARE(watcher.slices, QSet<int>{0});
}

/**
 *
 * The machine-learning controls show what the model holds: the feature table
 * (activation, names, importances) and the status line follow a preset, a
 * refused and an accepted second preset, training, deactivating and deleting
 * a feature, and saving and loading the feature set. Generate changes only
 * the selected slices, and Remove feature files asks first.
 *
 **/
void TestGeneration::machineLearningPanelFollowsTheModel()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_panel"), &error), qPrintable(error));
    setUpMachineLearningLabels();
    MainWindow *window = Harness::window();
    QTableWidget *table = window->generationPanel->tblMLFeatureList;
    DialogResponder *responder = DialogResponder::instance();
    responder->reset();

    QStringList lines;
    const auto record = [&](const QString &stage)
    {
        lines << QStringLiteral("== %1").arg(stage);
        lines << QStringLiteral("Status: %1").arg(window->generationPanel->lblMLStatus->text());
        for (int row = 0; row < table->rowCount(); row++)
        {
            QStringList cells;
            cells << (table->item(row, 0) != nullptr && table->item(row, 0)->checkState() == Qt::Checked ? QStringLiteral("on") : QStringLiteral("off"));
            for (int column = 1; column < table->columnCount() - 1; column++)
            {
                cells << (table->item(row, column) != nullptr ? table->item(row, column)->text() : QStringLiteral("-"));
            }
            // The importance's value depends on the forest's random state, which earlier tests move on: only whether one is shown
            const QTableWidgetItem *importance = table->item(row, table->columnCount() - 1);
            cells << (importance != nullptr && importance->text() != QStringLiteral("-") ? QStringLiteral("importance") : QStringLiteral("-"));
            lines << QStringLiteral("Row %1: %2").arg(row).arg(cells.join(QStringLiteral(" | ")));
        }
        for (const QString &message : responder->messages())
        {
            lines << QStringLiteral("Message: %1").arg(message);
        }
        responder->reset();
    };
    const auto answer = [responder](QMessageBox::StandardButton button)
    {
        responder->pushHandler([button](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || box->button(button) == nullptr) return false;
            box->button(button)->click();
            return true;
        });
    };
    record(QStringLiteral("preset"));

    // A preset over existing features asks first
    answer(QMessageBox::No);
    Harness::invokeWindowSlot("on_actionCT_simpl_triggered");
    Harness::processEvents(100);
    QCOMPARE(responder->pendingHandlers(), 0);
    record(QStringLiteral("second preset refused"));
    // (Colour simple again: Colour complex is checked by machineLearningPresetsActivateEveryFeature)
    answer(QMessageBox::Yes);
    Harness::invokeWindowSlot("on_actionColour_simple_triggered");
    Harness::processEvents(100);
    QCOMPARE(responder->pendingHandlers(), 0);
    record(QStringLiteral("second preset accepted"));

    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);
    record(QStringLiteral("trained"));

    const QString featureFile = Harness::projectRoot() + QStringLiteral("/panel.feat");
    responder->answerNextFileDialog(featureFile);
    Harness::invokeWindowSlot("on_actionSave_feature_set_triggered");
    Harness::processEvents(100);
    QVERIFY(QFile::exists(featureFile));

    table->clearSelection();
    table->selectRow(1);
    Harness::invokeWindowSlot("on_btnMLDeactivateFeature_clicked");
    Harness::processEvents(100);
    record(QStringLiteral("second feature deactivated"));
    table->clearSelection();
    table->selectRow(table->rowCount() - 1);
    Harness::invokeWindowSlot("on_btnMLRemoveFeature_clicked");
    Harness::processEvents(100);
    record(QStringLiteral("last feature deleted"));

    responder->answerNextFileDialog(featureFile);
    Harness::invokeWindowSlot("on_actionLoad_feature_set_triggered");
    Harness::processEvents(100);
    record(QStringLiteral("feature set loaded"));

    // Generate on slices 2 and 6 only
    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);
    const QStringList before = dumpWorkingFiles(Harness::projectRoot());
    window->SliceSelectorList->clearSelection();
    window->SliceSelectorList->item(2)->setSelected(true);
    window->SliceSelectorList->item(6)->setSelected(true);
    window->generationPanel->tabWidget->setCurrentIndex(static_cast<int>(GenerationMethod::MachineLearning));
    Harness::processEvents();
    Harness::invokeWindowSlot("on_GenerateButton_clicked");
    Harness::processEvents(200);
    const QStringList after = dumpWorkingFiles(Harness::projectRoot());
    QCOMPARE(after.count(), before.count());
    QSet<QString> changedSlices;
    for (int i = 0; i < after.count(); i++)
    {
        if (after[i] != before[i])
        {
            changedSlices.insert(after[i].section(QLatin1Char('.'), 0, 0));
        }
    }
    QStringList changed(changedSlices.begin(), changedSlices.end());
    changed.sort();
    record(QStringLiteral("generated on slices 2 and 6"));
    lines << QStringLiteral("Changed: %1").arg(changed.join(QLatin1Char(' ')));

    // Remove feature files asks first; No keeps them
    const int cacheFiles = static_cast<int>(QDir(MLFileIO::GetWorkingPath(*requireProject())).entryList({QStringLiteral("ml_*")}, QDir::Files).count());
    QString question;
    responder->pushHandler([&question](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr) return false;
        question = box->text();
        box->button(QMessageBox::No)->click();
        return true;
    });
    Harness::invokeWindowSlot("on_actionRemove_feature_files_triggered");
    Harness::processEvents(100);
    QCOMPARE(responder->pendingHandlers(), 0);
    QCOMPARE(question, QStringLiteral("This will remove %1 feature cache files - proceed?").arg(cacheFiles));
    QCOMPARE(static_cast<int>(QDir(MLFileIO::GetWorkingPath(*requireProject())).entryList({QStringLiteral("ml_*")}, QDir::Files).count()), cacheFiles);
    lines << QStringLiteral("Feature cache files kept: %1").arg(cacheFiles > 0 ? QStringLiteral("some") : QStringLiteral("none"));

    QVERIFY2(responder->unexpectedDialogs().isEmpty(), qPrintable(responder->unexpectedDialogs().join(QStringLiteral(" | "))));
    VERIFY_GOLDEN(QStringLiteral("generation_ml_panel"), lines);
}

/**
 *
 * Each preset chosen from the ML menu over the features of another leaves
 * every feature it lists active. A preset that lists a feature already added
 * (as another's dependency) once looked up its index through the copy it had
 * just deleted, and sometimes indexed the feature list with -1 and crashed:
 * refusing one preset and accepting Colour complex, as a user might, five
 * times over made that show in two runs out of three.
 *
 **/
void TestGeneration::machineLearningPresetsActivateEveryFeature()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_presets"), &error), qPrintable(error));
    setUpMachineLearningLabels(); // segments, labels and a preset: what a user has when trying another preset
    QTableWidget *table = Harness::window()->generationPanel->tblMLFeatureList;
    const auto answer = [](QMessageBox::StandardButton button)
    {
        DialogResponder::instance()->pushHandler([button](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || box->button(button) == nullptr) return false;
            box->button(button)->click();
            return true;
        });
    };
    const auto describe = [](MLFeature *feature)
    {
        return QStringList{feature->GetPrettyName(), feature->GetPrettyChannel(), feature->GetPretty3D(), feature->GetPrettyArgs()}.join(QStringLiteral(" | "));
    };
    // Chooses @p slot's preset from the menu, answering Yes, and returns the listed features that are not active
    const auto applyPreset = [&](const char *slot, MLFeaturePresets::Preset preset)
    {
        answer(QMessageBox::Yes);
        Harness::invokeWindowSlot(slot);
        Harness::processEvents(100);
        DialogResponder::instance()->reset();
        QSet<QString> active;
        for (int row = 0; row < table->rowCount(); row++)
        {
            if (table->item(row, 0) != nullptr && table->item(row, 0)->checkState() == Qt::Checked)
            {
                active.insert(QStringList{table->item(row, 1)->text(), table->item(row, 2)->text(), table->item(row, 3)->text(), table->item(row, 4)->text()}.join(QStringLiteral(" | ")));
            }
        }
        const QList<MLFeature *> listed = MLFeaturePresets::GetPresetFeatureList(preset);
        QStringList missing;
        for (MLFeature *feature : listed)
        {
            if (!active.contains(describe(feature))) missing << describe(feature);
        }
        qDeleteAll(listed);
        return missing;
    };

    for (int round = 0; round < 5; round++)
    {
        answer(QMessageBox::No);
        Harness::invokeWindowSlot("on_actionCT_simpl_triggered");
        Harness::processEvents(100);
        QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
        const QStringList missing = applyPreset("on_actionColour_complex_triggered", MLFeaturePresets::Preset::Colour_Complex);
        QVERIFY2(missing.isEmpty(), qPrintable(QStringLiteral("Colour complex, round %1: not active: %2").arg(round).arg(missing.join(QStringLiteral("; ")))));
    }
    const QList<QPair<const char *, MLFeaturePresets::Preset>> presets = {
        {"on_actionCT_simpl_triggered", MLFeaturePresets::Preset::CT_Simple},
        {"on_actionCT_complex_triggered", MLFeaturePresets::Preset::CT_Complex},
        {"on_actionColour_simple_triggered", MLFeaturePresets::Preset::Colour_Simple},
        {"on_actionColour_complex_triggered", MLFeaturePresets::Preset::Colour_Complex}
    };
    for (const auto &preset : presets)
    {
        const QStringList missing = applyPreset(preset.first, preset.second);
        QVERIFY2(missing.isEmpty(), qPrintable(QStringLiteral("%1: not active: %2").arg(QString::fromLatin1(preset.first)).arg(missing.join(QStringLiteral("; ")))));
    }
}

/**
 *
 * The radial correction's Measure samples the locked pixels of the selected
 * slices only: it reports what it measured in the panel's label, works out
 * the correction for each distance from the centre, and leaves the current
 * slice as it was.
 *
 **/
void TestGeneration::radialMeasureSamplesTheSelectedSlices()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_radial_measure"), &error), qPrintable(error));
    MainWindow *window = Harness::window();

    // Locked pixels at several distances from the centre, on slices 3 and 7; slice 5 is locked but not selected
    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().resize(4, PaintBrush::Shape::Square, 0);
    const int lockedSlices[] = {3, 5, 7};
    for (int slice : lockedSlices)
    {
        Harness::gotoSlice(slice);
        guiState().brush().lock(49, 37, 255);
        guiState().brush().lock(60 + slice, 37, 255);
        guiState().brush().lock(20, 10 + slice, 255);
        guiState().brush().lock(85, 66, 255);
    }
    Harness::gotoSlice(0);
    const QString before = Harness::currentSliceFingerprint();

    window->SliceSelectorList->clearSelection();
    window->SliceSelectorList->item(3)->setSelected(true);
    window->SliceSelectorList->item(7)->setSelected(true);
    Harness::processEvents();
    window->generationPanel->CentreX->setValue(49);
    window->generationPanel->CentreY->setValue(37);
    window->generationPanel->HardeningRadiusSpinBox->setValue(5);
    Harness::invokeWindowSlot("on_Measure_clicked");
    Harness::processEvents();

    QStringList lines;
    lines << QStringLiteral("Label %1").arg(window->generationPanel->labelHardeningData->text());
    lines << QStringLiteral("HasSample %1").arg(window->bh->HasSample() ? 1 : 0);
    const ProjectGeometry geometry = requireProject()->geometry();
    QStringList row;
    for (int x = 0; x < geometry.fwidth; x += 2)
    {
        row << QString::number(window->bh->GetCorrectionAtWorkingImageCoordinates(x, 37, geometry));
    }
    lines << QStringLiteral("Row 37: %1").arg(row.join(QLatin1Char(' ')));
    QStringList column;
    for (int y = 0; y < geometry.fheight; y += 2)
    {
        column << QString::number(window->bh->GetCorrectionAtWorkingImageCoordinates(20, y, geometry));
    }
    lines << QStringLiteral("Column 20: %1").arg(column.join(QLatin1Char(' ')));
    lines << QStringLiteral("Current slice unchanged %1").arg(Harness::currentSliceFingerprint() == before ? 1 : 0);
    VERIFY_GOLDEN(QStringLiteral("generation_radial_measure"), lines);
}

namespace
{
/// Locks a square of pixels on @p slice with the 3D brush off, then goes back to slice 0
void lockPixelsOnSlice(int slice)
{
    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().resize(4, PaintBrush::Shape::Square, 0);
    Harness::gotoSlice(slice);
    guiState().brush().lock(60, 37, 255);
    Harness::gotoSlice(0);
}

/// Selects only @p slices in the slice list and presses the radial correction's Measure, centred on lockPixelsOnSlice()'s square
void measureRadialOn(const QList<int> &slices)
{
    MainWindow *window = Harness::window();
    window->SliceSelectorList->clearSelection();
    for (int slice : slices)
    {
        window->SliceSelectorList->item(slice)->setSelected(true);
    }
    Harness::processEvents();
    // The centre on the locked square, so the middle region is sampled
    window->generationPanel->CentreX->setValue(60);
    window->generationPanel->CentreY->setValue(37);
    window->generationPanel->HardeningRadiusSpinBox->setValue(5);
    Harness::invokeWindowSlot("on_Measure_clicked");
    Harness::processEvents();
}
}

/**
 *
 * Measure with no slices selected forgets the sample it had: there is no
 * correction to apply, and a later Measure starts afresh (it once freed the
 * sample's memory but kept using it, and freed it again on the next Measure).
 *
 **/
void TestGeneration::radialMeasureWithNoSlicesSelectedForgetsTheSample()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_radial_none"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    lockPixelsOnSlice(3);

    measureRadialOn({3});
    QVERIFY(window->bh->HasSample());

    measureRadialOn({});
    QCOMPARE(window->generationPanel->labelHardeningData->text(), QStringLiteral("No files with locked (selected) pixels are selected. No measurements made."));
    QVERIFY(!window->bh->HasSample());

    measureRadialOn({3});
    QVERIFY(window->bh->HasSample());
    QVERIFY(window->generationPanel->labelHardeningData->text().startsWith(QStringLiteral("Measurement completed.")));
}

/**
 *
 * Measure on slices with no locked pixels measures nothing and leaves the
 * current slice in the editor (it once left the last slice it read there).
 *
 **/
void TestGeneration::radialMeasureWithoutLockedPixelsKeepsTheCurrentSlice()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_radial_nolocks"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    lockPixelsOnSlice(0); // the current slice only
    const QString before = Harness::currentSliceFingerprint();
    QString colourBefore;
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        colourBefore = shortHash(QByteArray(reinterpret_cast<const char *>(requireProject()->colourArray().constBits()), requireProject()->colourArray().sizeInBytes()));
    }

    measureRadialOn({3, 7});
    QCOMPARE(window->generationPanel->labelHardeningData->text(), QStringLiteral("No files with locked (selected) pixels are selected. No measurements made."));
    QVERIFY(!window->bh->HasSample());
    QCOMPARE(Harness::currentSliceFingerprint(), before);
    PixelBuffersLocker pixelsLocker(*requireProject());
    QCOMPARE(shortHash(QByteArray(reinterpret_cast<const char *>(requireProject()->colourArray().constBits()), requireProject()->colourArray().sizeInBytes())), colourBefore);
}

/**
 *
 * Legacy polynomial generation runs only for a segment carrying a fitted
 * polynomial from an older project. A segment made by the current program
 * must be left untouched. For a legacy segment the output is pinned to the
 * golden file, including the known slip that uses the red constants for all
 * three channels (changing the green or blue constants has no effect).
 *
 **/
void TestGeneration::legacyPolynomialOnlyForOlderProjects()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_poly"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Segment *segment = requireProject()->segments()[0];

    PixelBuffersLocker pixelsLocker(*requireProject());
    // Current-program segment: no polynomial, nothing changes.
    QVERIFY(!hasLegacyPolynomial(segment));
    const QString linear = hashImageRows(requireProject()->greyArrays()[0], requireProject()->geometry().fwidth, requireProject()->geometry().fheight);
    makePolyGreyScale(*requireProject(), 0, requireProject()->currentFile(), true);
    QCOMPARE(hashImageRows(requireProject()->greyArrays()[0], requireProject()->geometry().fwidth, requireProject()->geometry().fheight), linear);
    segment->PolyScale = 0.0;
    QVERIFY(!hasLegacyPolynomial(segment));

    // As loaded from an older project with a fitted polynomial.
    segment->PolyScale = 4.0;
    segment->PolyOrder = 2;
    segment->PolyKall = -40.0;
    segment->PolyRedConsts[0] = 0.2;
    segment->PolyRedConsts[1] = -0.0004;
    QVERIFY(hasLegacyPolynomial(segment));
    makePolyGreyScale(*requireProject(), 0, requireProject()->currentFile(), true);
    const QString legacy = hashImageRows(requireProject()->greyArrays()[0], requireProject()->geometry().fwidth, requireProject()->geometry().fheight);
    QVERIFY(legacy != linear);

    segment->PolyGreenConsts[0] = 5.0;
    segment->PolyBlueConsts[0] = -5.0;
    makePolyGreyScale(*requireProject(), 0, requireProject()->currentFile(), true);
    QCOMPARE(hashImageRows(requireProject()->greyArrays()[0], requireProject()->geometry().fwidth, requireProject()->geometry().fheight), legacy);

    VERIFY_GOLDEN(QStringLiteral("generation_legacy_polynomial"), QStringList({QStringLiteral("GA[0] = ") + legacy}));
}

/**
 *
 * Settings > Change downsampling with a new XY binning (1 to 2) on a project
 * with generated grey data, a painted mask and a painted lock. Resample
 * rebuilds the working image size, then resamples every slice's locks, masks
 * and grey data to it. The default 98 x 75 dataset gives a 49 x 37 working
 * image, whose row stride (52) is padded.
 *
 **/
void TestGeneration::resampleChangesBinning()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_resample"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(40, 30, 1);
    guiState().brush().lock(20, 50, 255);
    Harness::endStroke();
    Harness::saveProject();

    {
        ResampleDialog dialog;
        dialog.spinBox->setValue(2);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();

    VERIFY_GOLDEN(QStringLiteral("generation_resample_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("generation_resample_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Resample with a new XY binning keeps a pixel in the last mask number
 * (MAX_MASKS - 1): the table that counts each mask's pixels in a binned
 * pixel holds every mask number (it used to end one short).
 *
 **/
void TestGeneration::resampleKeepsTheLastMask()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_resample_last_mask"), &error), qPrintable(error));
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    while (requireProject()->maskSettings().count() < MAX_MASKS)
    {
        requireProject()->addMaskSetting(new Mask(*requireProject(), QStringLiteral("Mask")));
        requireProject()->adjustMaxUsedMask(1);
    }
    QCOMPARE(requireProject()->maxUsedMask(), MAX_MASKS - 1);
    requireProject()->setSelectedMask(MAX_MASKS - 1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(40, 30, MAX_MASKS - 1);
    Harness::endStroke();
    Harness::saveProject();

    {
        ResampleDialog dialog;
        dialog.spinBox->setValue(2);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();

    const ProjectGeometry geometry = requireProject()->geometry();
    QByteArray masks;
    QVERIFY(readMasksFileDirect(*requireProject(), requireProject()->currentFile(), geometry.fwidth * geometry.fheight, &masks) == WorkingFileRead::Read);
    QVERIFY2(masks.count(static_cast<char>(MAX_MASKS - 1)) > 0, "the last mask was lost");
}

/**
 *
 * Gradient generation over a selection wider than the selected curve: slices
 * where the curve has nodes get the gradient, the others are left as they
 * were. It used to read before the start of the curve's empty point list on
 * those slices, and crash.
 *
 **/
void TestGeneration::gradientSkipsSlicesWithoutTheCurve()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_gradient"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);
    const int drawn[] = {4, 5};
    for (int slice : drawn)
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{30, 20}, {70, 24}, {66, 60}, {32, 56}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
    }
    requireProject()->curves()[0]->Closed = true;
    requireProject()->curves()[0]->Filled = true;
    Harness::window()->curvesPanel->item(0)->setSelected(true);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);

    QStringList before;
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        before.append(Harness::currentSliceFingerprint());
    }
    Harness::gotoSlice(0);
    Harness::pressGenerate(5);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(), qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        const bool hasCurve = slice == 4 || slice == 5;
        if (hasCurve)
        {
            QVERIFY2(Harness::currentSliceFingerprint() != before.at(slice), qPrintable(QStringLiteral("slice %1 has the curve but did not change").arg(slice)));
        }
        else
        {
            QVERIFY2(Harness::currentSliceFingerprint() == before.at(slice), qPrintable(QStringLiteral("slice %1 has no curve but changed").arg(slice)));
        }
    }
}

/**
 *
 * Gradient generation on a z-sampled project (12 slices, every third used, so
 * 4 working slices): a curve keeps its points at working slice x zsparsity,
 * and the gradient must read them there. It read them at the working slice
 * number, so it found the curve on the wrong slices (here: none of the two
 * drawn on, and slice 3, which has no curve).
 *
 **/
void TestGeneration::gradientUsesTheCurveOnAZSampledSlice()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("generation_gradient_zsampled");
    spec.slices = 12;
    spec.seed = 203;
    spec.zSparsity = 3;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().fileCount, 4);
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);
    const int drawn[] = {1, 2};
    for (int slice : drawn)
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{30, 20}, {70, 24}, {66, 60}, {32, 56}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
    }
    QVERIFY(requireProject()->curves()[0]->SplinePoints[1 * 3]->Count > 0);
    requireProject()->curves()[0]->Closed = true;
    requireProject()->curves()[0]->Filled = true;
    Harness::window()->curvesPanel->item(0)->setSelected(true);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);

    QStringList before;
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        before.append(Harness::currentSliceFingerprint());
    }
    Harness::gotoSlice(0);
    Harness::pressGenerate(5);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(), qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        const bool hasCurve = slice == 1 || slice == 2;
        if (hasCurve)
        {
            QVERIFY2(Harness::currentSliceFingerprint() != before.at(slice), qPrintable(QStringLiteral("slice %1 has the curve but did not change").arg(slice)));
        }
        else
        {
            QVERIFY2(Harness::currentSliceFingerprint() == before.at(slice), qPrintable(QStringLiteral("slice %1 has no curve but changed").arg(slice)));
        }
    }
}

/**
 *
 * Gradient generation changes the current segment once per slice: with a
 * second segment activated the result is the same as with it deactivated.
 * (It used to apply the gradient once per activated segment.)
 *
 **/
void TestGeneration::gradientAppliesOnceWhateverSegmentsAreActive()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_gradient_once"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_SegmentAdd_pressed");
    QCOMPARE(requireProject()->segmentCount(), 2);
    Harness::invokeWindowSlot("on_Curve_Add_pressed");
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);
    for (int slice : {4, 5})
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{30, 20}, {70, 24}, {66, 60}, {32, 56}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
    }
    requireProject()->curves()[0]->Closed = true;
    requireProject()->curves()[0]->Filled = true;
    Harness::window()->curvesPanel->item(0)->setSelected(true);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    Harness::gotoSlice(4);
    const QString before = Harness::currentSliceFingerprint();

    // Both segments activated
    QVERIFY(requireProject()->segments()[0]->Activated && requireProject()->segments()[1]->Activated);
    Harness::pressGenerate(5);
    const QString withTwoActive = Harness::currentSliceFingerprint();
    QVERIFY2(withTwoActive != before, "the gradient changed nothing");

    // The same with segment 1 deactivated, from the same start
    Harness::invokeWindowSlot("undo");
    Harness::processEvents();
    QCOMPARE(Harness::currentSliceFingerprint(), before);
    requireProject()->segments()[1]->Activated = false;
    Harness::pressGenerate(5);
    const QString withOneActive = Harness::currentSliceFingerprint();
    requireProject()->segments()[1]->Activated = true;
    QCOMPARE(withTwoActive, withOneActive);
    const QStringList messages = DialogResponder::instance()->messages();
    QVERIFY2(messages.filter(QStringLiteral("Cannot proceed")).isEmpty(), qPrintable(messages.join(QStringLiteral(" | ")))); //the gradient ran each time
}

/**
 *
 * The generation settings at values other than their defaults, set through the
 * window as a user would: local contrast (radius, boost, adjust), range (hard
 * fill, selected slices only), hidden masks locked for generation, and the
 * gradient distances, values and point density. LCE, range and gradient
 * generation use them; the .spe saves them and reopening restores the values
 * and the controls.
 *
 **/
void TestGeneration::generationSettingsReachGenerationAndFile()
{
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_settings"), &error), qPrintable(error));
    MainWindow *window = Harness::window();

    window->generationPanel->BoostRadiusSpinBox->setValue(3);
    window->generationPanel->BoostSpinBox->setValue(14);
    window->generationPanel->BoostAdjustSpinBox->setValue(2);
    window->generationPanel->CheckBoxRangeHardFill->setChecked(true);
    window->generationPanel->CheckBoxRangeSelectedOnly->setChecked(true);
    window->actionHidden_masks_locked_for_generation->trigger();
    window->generationPanel->spinGradientsDistMinEffect->setValue(3);
    window->generationPanel->spinGradientsDistMaxEffect->setValue(20);
    window->generationPanel->spinGradientsDistMin->setValue(5);
    window->generationPanel->spinGradientsDistMax->setValue(40);
    window->generationPanel->spinGradientsPointDensity->setValue(2);
    Harness::processEvents();

    // Local contrast over the linear result
    Harness::pressGenerate(0);
    Harness::pressGenerate(3);
    VERIFY_GOLDEN(QStringLiteral("generation_settings_lce_files"), dumpWorkingFiles(Harness::projectRoot()));

    // Range with hard fill, on the selected slices only
    requireProject()->segments()[0]->RangeBase = 60;
    requireProject()->segments()[0]->RangeTop = 170;
    Harness::gotoSlice(2);
    Harness::pressGenerate(2);
    VERIFY_GOLDEN(QStringLiteral("generation_settings_range_files"), dumpWorkingFiles(Harness::projectRoot()));

    // Gradient from a closed curve on two slices
    Harness::invokeWindowSlot("on_Curve_Add_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);
    const int drawn[] = {4, 5};
    for (int slice : drawn)
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{30, 20}, {70, 24}, {66, 60}, {32, 56}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
    }
    requireProject()->curves()[0]->Closed = true;
    requireProject()->curves()[0]->Filled = true;
    Harness::window()->curvesPanel->item(0)->setSelected(true);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    Harness::gotoSlice(0);
    Harness::pressGenerate(5);
    VERIFY_GOLDEN(QStringLiteral("generation_settings_gradient_files"), dumpWorkingFiles(Harness::projectRoot()));

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    Harness::fixRandomColours();
    VERIFY_GOLDEN(QStringLiteral("generation_settings_reopened_state"), dumpProjectState(Harness::projectRoot()));
    QCOMPARE(window->generationPanel->BoostRadiusSpinBox->value(), 3);
    QCOMPARE(window->generationPanel->BoostSpinBox->value(), 14);
    QCOMPARE(window->generationPanel->BoostAdjustSpinBox->value(), 2);
    QVERIFY(window->generationPanel->CheckBoxRangeHardFill->isChecked());
    QVERIFY(window->generationPanel->CheckBoxRangeSelectedOnly->isChecked());
    QVERIFY(window->actionHidden_masks_locked_for_generation->isChecked());
    QStringList gradientBoxes;
    gradientBoxes << QStringLiteral("Gradient boxes = %1 %2 %3 %4 %5")
                  .arg(window->generationPanel->spinGradientsDistMinEffect->value()).arg(window->generationPanel->spinGradientsDistMaxEffect->value())
                  .arg(window->generationPanel->spinGradientsDistMin->value()).arg(window->generationPanel->spinGradientsDistMax->value())
                  .arg(window->generationPanel->spinGradientsPointDensity->value());
    VERIFY_GOLDEN(QStringLiteral("generation_settings_reopened_boxes"), gradientBoxes);

    // Back to the defaults for the tests that follow
    window->generationPanel->CheckBoxRangeHardFill->setChecked(false);
    window->generationPanel->CheckBoxRangeSelectedOnly->setChecked(false);
    window->actionHidden_masks_locked_for_generation->trigger();
}

/**
 *
 * The gradient preview box: ticking it shows the gradient in the slice view;
 * File > New turns the preview off (applyDefaultSettings) without unticking
 * the box; generating a gradient unticks it.
 *
 **/
void TestGeneration::gradientPreviewFollowsTheCheckBox()
{
    MainWindow *window = Harness::window();
    auto untick = qScopeGuard([window]
    {
        window->generationPanel->chkGradientsPreview->setChecked(false);
    });
    auto makeProject = [window](const QString &name, QString *error)
    {
        if (!generationProject(name, error))
        {
            return false;
        }
        // Gradient values that change the view (the defaults add nothing). Set
        // directly: the boxes keep their values between projects, so setting
        // a box to the value it shows would not reach the new project.
        requireProject()->updateGenerationSettings([](ProjectGenerationSettings &generation)
        {
            generation.gradientMinDistValue = 3;
            generation.gradientMaxDistValue = 20;
            generation.gradientMinDist = 5;
            generation.gradientMaxDist = 40;
            generation.gradientDensity = 2;
        });
        Harness::invokeWindowSlot("on_Curve_Add_pressed");
        Harness::fixRandomColours();
        requireProject()->setSelectedCurve(0);
        requireProject()->setCurrentMode(EditMode::Curve);
        Harness::gotoSlice(4);
        const int points[][2] = {{30, 20}, {70, 24}, {66, 60}, {32, 56}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0]);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
        requireProject()->curves()[0]->Closed = true;
        requireProject()->curves()[0]->Filled = true;
        Harness::window()->curvesPanel->item(0)->setSelected(true);
        requireProject()->setCurrentMode(EditMode::Brighten);
        requireProject()->setCurrentSegment(0);
        // The grey view shows the gradient directly
        requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
        {
            display.showThreshold = false;
        });
        return true;
    };

    QString error;
    QVERIFY2(makeProject(QStringLiteral("generation_gradient_preview"), &error), qPrintable(error));
    QStringList lines;
    auto record = [&](const QString &label)
    {
        lines << QStringLiteral("%1: box %2, preview %3, view %4")
                 .arg(label).arg(window->generationPanel->chkGradientsPreview->isChecked()).arg(guiState().gradientPreview())
                 .arg(hashImage(generateThresh(*requireProject())));
    };
    record(QStringLiteral("start"));
    window->generationPanel->chkGradientsPreview->setChecked(true);
    Harness::processEvents();
    record(QStringLiteral("box ticked"));

    QVERIFY2(makeProject(QStringLiteral("generation_gradient_preview_new"), &error), qPrintable(error));
    record(QStringLiteral("after File > New"));

    window->generationPanel->chkGradientsPreview->setChecked(false);
    window->generationPanel->chkGradientsPreview->setChecked(true);
    Harness::processEvents();
    record(QStringLiteral("box ticked again"));
    Harness::pressGenerate(5);
    record(QStringLiteral("after generating"));

    VERIFY_GOLDEN(QStringLiteral("generation_gradient_preview"), lines);
}

/**
 *
 * File > New resets the project's gradient values; the five gradient boxes
 * must show them, not the values the previous project left in the boxes
 * (generation uses the project's values).
 *
 **/
void TestGeneration::newProjectGradientBoxesShowItsValues()
{
    MainWindow *window = Harness::window();
    QString error;
    DatasetSpec first;
    first.name = QStringLiteral("generation_gradient_boxes_first");
    first.slices = 3;
    first.seed = 83;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));

    struct Box
    {
        QSpinBox *box;
        int (*value)(const ProjectGenerationSettings &); /// The project's value the box shows
    };
    const QList<Box> boxes = {
        {window->generationPanel->spinGradientsPointDensity, [](const ProjectGenerationSettings &g) { return g.gradientDensity; }},
        {window->generationPanel->spinGradientsDistMin, [](const ProjectGenerationSettings &g) { return g.gradientMinDist; }},
        {window->generationPanel->spinGradientsDistMax, [](const ProjectGenerationSettings &g) { return g.gradientMaxDist; }},
        {window->generationPanel->spinGradientsDistMinEffect, [](const ProjectGenerationSettings &g) { return g.gradientMinDistValue; }},
        {window->generationPanel->spinGradientsDistMaxEffect, [](const ProjectGenerationSettings &g) { return g.gradientMaxDistValue; }},
    };
    for (const Box &box : boxes)
    {
        const int changed = box.box->value() == box.box->maximum() ? box.box->value() - 1 : box.box->value() + 1;
        box.box->setValue(changed);
        QCOMPARE(box.value(requireProject()->generationSettings()), changed);
    }

    DatasetSpec second;
    second.name = QStringLiteral("generation_gradient_boxes_second");
    second.slices = 3;
    second.seed = 89;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    QStringList problems;
    for (const Box &box : boxes)
    {
        const int projectValue = box.value(requireProject()->generationSettings());
        if (box.box->value() != projectValue)
        {
            problems << QStringLiteral("%1 shows %2, the project has %3").arg(box.box->objectName()).arg(box.box->value()).arg(projectValue);
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

void TestGeneration::generationPausesTheTimers_data()
{
    QTest::addColumn<int>("tab");
    QTest::newRow("linear") << 0;
    QTest::newRow("range") << 2;
    QTest::newRow("lce") << 3;
}

/**
 *
 * Generate over several slices lets events through between slices, so that
 * Escape can stop it; meanwhile the undo, autosave and screen update timers
 * are paused, so none of them stores, saves or draws a half-done run. A probe
 * timer looks each time events run while the progress dialog shows. The
 * timers used to run on.
 *
 **/
void TestGeneration::generationPausesTheTimers()
{
    QFETCH(int, tab);
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_pauses_timers_%1").arg(tab), &error), qPrintable(error));
    Harness::pressGenerate(0); // grey for local contrast to work on
    QVERIFY(!guiState().timersPaused());

    int looks = 0;
    int unpaused = 0;
    QTimer probe;
    probe.setInterval(0);
    QObject::connect(&probe, &QTimer::timeout, [&looks, &unpaused]()
    {
        const QWidgetList windows = QApplication::topLevelWidgets();
        for (QWidget *widget : windows)
        {
            if (qobject_cast<ProgressDialog *>(widget) && widget->isVisible())
            {
                looks++;
                if (!guiState().timersPaused()) unpaused++;
                return;
            }
        }
    });
    probe.start();
    Harness::pressGenerate(tab);
    probe.stop();
    QVERIFY2(looks > 0, "the probe ran while Generate worked");
    QCOMPARE(unpaused, 0);
    QVERIFY2(!guiState().timersPaused(), "the timers run again afterwards");
}

/// The whole-slice machine-learning cache files of the open project
QStringList machineLearningCacheFiles()
{
    QStringList paths;
    const QDir folder(MLFileIO::GetWorkingPath(*requireProject()));
    for (const QString &name : folder.entryList({QStringLiteral("ml_*.bin")}, QDir::Files, QDir::Name))
    {
        paths << folder.filePath(name);
    }
    return paths;
}

/// Overwrites every file in @p paths with bytes that are not a cache file
void damageFiles(const QStringList &paths)
{
    for (const QString &path : paths)
    {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            file.write(QByteArray(64, 'x'));
        }
    }
}

/// How many of the responder's logged messages are machine-learning cache warnings
int cacheWarnings()
{
    int count = 0;
    for (const QString &message : DialogResponder::instance()->messages())
    {
        if (message.startsWith(QStringLiteral("Machine-learning cache: ")))
        {
            count++;
        }
    }
    return count;
}

/**
 *
 * A machine-learning cache file that is not one (damaged, or from another
 * version) is treated as missing: the user is warned once for the run
 * (however many files), the feature is computed again and the file written
 * anew. "Don't warn me again" stops the warnings for the rest of the
 * session. It used to quit.
 *
 **/
void TestGeneration::machineLearningRebuildsADamagedCacheFile()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }

    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_cache"), &error), qPrintable(error));
    setUpMachineLearningLabels();
    MainWindow *window = Harness::window();
    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);
    const QStringList cacheFiles = machineLearningCacheFiles();
    QVERIFY(!cacheFiles.isEmpty());
    const auto generateSlice2 = [window]()
    {
        window->mlInterface()->ResetCachedData(); // nothing kept in memory: the files are read
        window->SliceSelectorList->clearSelection();
        window->SliceSelectorList->item(2)->setSelected(true);
        window->generationPanel->tabWidget->setCurrentIndex(static_cast<int>(GenerationMethod::MachineLearning));
        Harness::processEvents();
        Harness::invokeWindowSlot("on_GenerateButton_clicked");
        Harness::processEvents(200);
    };

    // Damaged, whole-slice and tiled: warned once (the responder answers Ok), computed again and rewritten
    damageFiles(cacheFiles);
    const QDir folder(MLFileIO::GetWorkingPath(*requireProject()));
    QStringList tiledFiles;
    for (const QString &name : folder.entryList({QStringLiteral("ml_000002_*.tiles")}, QDir::Files, QDir::Name))
    {
        tiledFiles << folder.filePath(name);
    }
    QVERIFY(!tiledFiles.isEmpty());
    damageFiles(tiledFiles);
    DialogResponder::instance()->reset();
    generateSlice2();
    QCOMPARE(cacheWarnings(), 1);
    QCOMPARE(DialogResponder::instance()->messages().size(), 1);
    const QString warning = DialogResponder::instance()->messages().at(0);
    QVERIFY2(warning.contains(QStringLiteral(" machine-learning cache files could not be used")), qPrintable(warning));
    QVERIFY2(warning.contains(QStringLiteral(".bin: it is not a cache file")), qPrintable(warning));
    QVERIFY2(warning.startsWith(QStringLiteral("Machine-learning cache: %1 machine-learning cache files").arg(cacheFiles.size() + tiledFiles.size())), qPrintable(warning));
    int rewritten = 0;
    for (const QString &path : cacheFiles)
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly) && file.read(4) != QByteArray(4, 'x'))
        {
            rewritten++;
        }
    }
    QVERIFY2(rewritten > 0, "no damaged cache file was written again");

    // Damaged again (now with the whole-slice features Generate wrote too): the
    // first warning's "Don't warn me again" silences the rest
    damageFiles(machineLearningCacheFiles());
    DialogResponder::instance()->reset();
    bool ticked = false;
    DialogResponder::instance()->pushHandler([&ticked](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || box->checkBox() == nullptr)
        {
            return false;
        }
        box->checkBox()->setChecked(true);
        ticked = true;
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    generateSlice2();
    damageFiles(machineLearningCacheFiles());
    generateSlice2();
    QVERIFY(ticked);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(), qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

/**
 *
 * A source image machine learning cannot read asks Retry now or Continue
 * without it; going on, the slice is seen as black and, while any source is
 * unreadable, no cache file is written (3D features of other slices may
 * use the black one). Once the image reads again, machine learning drops
 * what it worked out from the black copy and reads it. It used to quit.
 *
 **/
void TestGeneration::machineLearningSkipsAnUnreadableSourceImage()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }

    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_source"), &error), qPrintable(error));
    setUpMachineLearningLabels();
    MainWindow *window = Harness::window();
    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);

    // Slice 4: no cache files, and a source image that is not an image
    const QDir folder(MLFileIO::GetWorkingPath(*requireProject()));
    const QStringList slice4Pattern = {QStringLiteral("ml_000004_*")};
    for (const QString &name : folder.entryList(slice4Pattern, QDir::Files))
    {
        QVERIFY(QFile::remove(folder.filePath(name)));
    }
    const QString source = requireProject()->slices().files.at(4);
    QFile sourceFile(source);
    QVERIFY(sourceFile.open(QIODevice::ReadOnly));
    const QByteArray original = sourceFile.readAll();
    sourceFile.close();
    const auto restoreSource = qScopeGuard([source, original]()
    {
        QFile file(source);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            file.write(original);
        }
    });
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("not an image");
    }

    QStringList seen;
    DialogResponder::instance()->reset();
    DialogResponder::instance()->pushHandler([&seen](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr)
        {
            return false;
        }
        seen << box->text();
        for (QAbstractButton *button : box->buttons())
        {
            if (button->text() == QStringLiteral("Continue without it"))
            {
                button->click();
                return true;
            }
        }
        box->reject();
        return true;
    });
    const auto cacheState = [folder]()
    {
        QStringList state;
        for (const QFileInfo &info : folder.entryInfoList({QStringLiteral("ml_*")}, QDir::Files, QDir::Name))
        {
            state << QStringLiteral("%1 %2 %3").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
        }
        return state;
    };
    const auto generateSlice4 = [window]()
    {
        window->SliceSelectorList->clearSelection();
        window->SliceSelectorList->item(4)->setSelected(true);
        window->generationPanel->tabWidget->setCurrentIndex(static_cast<int>(GenerationMethod::MachineLearning));
        Harness::processEvents();
        Harness::invokeWindowSlot("on_GenerateButton_clicked");
        Harness::processEvents(200);
    };
    window->mlInterface()->ResetCachedData();
    const QStringList cacheBefore = cacheState();
    generateSlice4();

    QCOMPARE(cacheState(), cacheBefore); // nothing written while slice 4 is black
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Could not read the source image %1 for machine learning").arg(source)), qPrintable(seen[0]));
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(), qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
    QCOMPARE(folder.entryList(slice4Pattern, QDir::Files), QStringList());

    // The image is good again and the editor reads it: machine learning reads it too
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(original);
    }
    clearSliceCache(*requireProject());
    Harness::gotoSlice(4);
    Harness::gotoSlice(0);
    generateSlice4();
    QCOMPARE(seen.size(), 1);
    QVERIFY2(folder.entryList(slice4Pattern, QDir::Files).contains(QStringLiteral("ml_000004_src.bin")),
             qPrintable(folder.entryList(slice4Pattern, QDir::Files).join(QLatin1Char(' '))));
}

/**
 *
 * With the machine-learning cache too small for the features in use (here
 * one slice, for 3D features that need three), Train and Generate stop
 * with a message and the program carries on, the current slice as it was.
 * The exception used to end the program.
 *
 **/
void TestGeneration::machineLearningStopsWhenItsCacheIsTooSmall()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }

    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_ml_small"), &error), qPrintable(error));
    setUpMachineLearningLabels();
    MainWindow *window = Harness::window();
    const int oldCacheGB = appSettings().mlCacheMemoryGB();
    const auto restoreCache = qScopeGuard([window, oldCacheGB]()
    {
        appSettings().setMlCacheMemoryGB(oldCacheGB);
        window->mlInterface()->ResetCachedData();
        window->mlInterface()->ResizeCache();
    });
    appSettings().setMlCacheMemoryGB(0); // one slice
    window->mlInterface()->ResetCachedData();
    window->mlInterface()->ResizeCache();

    Harness::gotoSlice(5);
    const QString before = Harness::currentSliceFingerprint();
    DialogResponder::instance()->reset();
    Harness::selectAllSlices();
    Harness::invokeWindowSlot("on_trainML_clicked");
    Harness::processEvents(200);

    const QStringList messages = DialogResponder::instance()->messages();
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages[0].contains(QStringLiteral("The machine-learning cache is too small")), qPrintable(messages[0]));
    QCOMPARE(requireProject()->currentFile(), 5);
    QCOMPARE(Harness::currentSliceFingerprint(), before);
    QVERIFY(QApplication::activeModalWidget() == nullptr);
}

/// The working file @p prefix (m_, l_, s1_, ...) of slice @p slice (an index into the full file list), without extension
QString workingFileStem(const QString &prefix, int slice)
{
    const QString source = requireProject()->slices().fullFiles.at(slice);
    const QFileInfo info(source);
    return info.absolutePath() + QStringLiteral("/") + requireProject()->settingsFileName() + QStringLiteral("/") + prefix + info.completeBaseName();
}

/// The responder's logged messages that report slices blanked by a resample
QStringList blankedSliceReports()
{
    QStringList reports;
    for (const QString &message : DialogResponder::instance()->messages())
    {
        if (message.contains(QStringLiteral("could not be read, so resampling gave them blank")))
        {
            reports << message;
        }
    }
    return reports;
}

/// Answers the next @p count "could not read" boxes with Continue without it, running @p first before the first answer
void continueWithoutNextReads(int count, const std::function<void()> &first = nullptr)
{
    for (int i = 0; i < count; i++)
    {
        DialogResponder::instance()->pushHandler([i, first](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || box->windowTitle() != QStringLiteral("Could not read a file"))
            {
                return false;
            }
            if (i == 0 && first)
            {
                first();
            }
            for (QAbstractButton *button : box->buttons())
            {
                if (button->text() == QStringLiteral("Continue without it"))
                {
                    button->click();
                    return true;
                }
            }
            return false;
        });
    }
}

/**
 *
 * Changing the XY binning while a slice's masks file cannot be read (held
 * by another program) and the user continues without it: the slice gets a
 * blank masks file at the new size, which is readable again afterwards, and
 * the user is told which slices were blanked. It used to keep the old-size
 * file, which no longer fits.
 *
 **/
void TestGeneration::resampleBlanksAnUnreadableMasksFile()
{
#ifndef Q_OS_WIN
    QSKIP("Holding a file so it cannot be read needs Windows");
#endif
    QString error;
    QVERIFY2(generationProject(QStringLiteral("generation_resample_blank"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    Harness::gotoSlice(1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(40, 30, 1);
    Harness::endStroke();
    Harness::gotoSlice(0);
    Harness::saveProject();
    clearSliceCache(*requireProject());

    const QString masksFile = workingFileStem(QStringLiteral("m_"), 1) + QStringLiteral(".bmp");
    QVERIFY(QFile::exists(masksFile));
    ExclusiveHold hold(masksFile);
    QVERIFY(hold.held());
    DialogResponder::instance()->reset();
    continueWithoutNextReads(1, [&hold]()
    {
        hold.release(); // free again by the time the blank is written
    });
    {
        ResampleDialog dialog;
        dialog.spinBox->setValue(2);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();

    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    const QStringList messages = blankedSliceReports();
    QCOMPARE(messages.size(), 1);
    QVERIFY2(messages[0].contains(QStringLiteral("slice_001")), qPrintable(messages[0]));
    const ProjectGeometry geometry = requireProject()->geometry();
    QByteArray masks;
    QVERIFY(readMasksFileDirect(*requireProject(), 1, geometry.fwidth * geometry.fheight, &masks) == WorkingFileRead::Read);
    QCOMPARE(masks, QByteArray(geometry.fwidth * geometry.fheight, 0));
    QVERIFY(!requireProject()->fileUnreadable(masksFile));
}

/**
 *
 * Changing the slice spacing (z) where the new slices' source images cannot
 * be read and the user continues without them: those slices get blank
 * segments, not segments generated from the black stand-in (here a range
 * from 0, which would fill them), and the user is told which.
 *
 **/
void TestGeneration::resampleBlanksSlicesWithAnUnreadableSource()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("generation_resample_z_blank");
    spec.slices = 12;
    spec.seed = 54;
    spec.zSparsity = 3;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    requireProject()->segments()[0]->RangeBase = 0;
    requireProject()->segments()[0]->RangeTop = 255;
    Harness::pressGenerate(2);
    Harness::saveProject();

    // Every source image not in use now is damaged
    const ProjectSlices slices = requireProject()->slices();
    QStringList damaged;
    for (const QString &file : slices.fullFiles)
    {
        if (!slices.files.contains(file))
        {
            QFile image(file);
            QVERIFY(image.open(QIODevice::WriteOnly | QIODevice::Truncate));
            image.write("not an image");
            damaged << file;
        }
    }
    QVERIFY(!damaged.isEmpty());

    DialogResponder::instance()->reset();
    continueWithoutNextReads(damaged.size());
    {
        ResampleDialog dialog;
        dialog.SpinBoxZ->setValue(1);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();

    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0); // each damaged image was asked about once
    const QStringList messages = blankedSliceReports();
    QCOMPARE(messages.size(), 1);
    int blankSegments = 0;
    for (const QString &file : damaged)
    {
        const QFileInfo info(file);
        QVERIFY2(messages[0].contains(info.completeBaseName()), qPrintable(messages[0]));
        const int slice = requireProject()->slices().fullFiles.indexOf(file);
        QVERIFY(slice >= 0);
        const QString stem = workingFileStem(QStringLiteral("s1_"), slice);
        QImage segment(QFile::exists(stem + QStringLiteral(".bmp")) ? stem + QStringLiteral(".bmp") : stem + QStringLiteral(".png"));
        QVERIFY2(!segment.isNull(), qPrintable(stem));
        bool blank = true;
        for (int y = 0; y < segment.height() && blank; y++)
        {
            for (int x = 0; x < segment.width(); x++)
            {
                if (qGray(segment.pixel(x, y)) != 0)
                {
                    blank = false;
                    break;
                }
            }
        }
        if (blank)
        {
            blankSegments++;
        }
    }
    QCOMPARE(blankSegments, damaged.size());
}
