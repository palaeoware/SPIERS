/**
 * @file
 * Source: Brush editing, navigation and undo characterisation tests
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

#include "project/curve.h"
#include "app/guistate.h"
#include "app/appsettings.h"
#include "../../../SPIERScommon/src/customstyletheme.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "gui/views/paintbrush.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/views/rangehistogramscene.h"
#include "gui/dialogs/curveresizedialog.h"
#include "processing/curves.h"
#include "gui/dialogs/contrastdialog.h"
#include "gui/dialogs/deletemaskdialog.h"
#include "project/segment.h"
#include "gui/dialogs/selectsegmentdialog.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "editcoretests.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/slicescene.h"
#include "gui/views/threedstrokepainter.h"
#include "project/slicewriter.h"
#include "statedump.h"
#include "testharness.h"
#include "undo/undo.h"
#include "gui/panels/undohistorypanel.h"

#include <QActionGroup>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGraphicsRectItem>
#include <QGraphicsSceneMouseEvent>
#include <QScrollBar>
#include <QSettings>
#include <QToolBar>
#include <QFile>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QCheckBox>
#include <QSpinBox>
#include <QColorDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QSlider>
#include <QTest>
#include <QTimer>
#include <QTreeWidgetItem>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>

#include <cmath>

namespace {

/**
 *
 * Each editing test starts from its own new 10-slice project so the tests do
 * not depend on each other's order.
 *
 **/
bool freshProject(const QString &name, QString *error)
{
    DatasetSpec spec;
    spec.name = name;
    spec.slices = 10;
    spec.seed = 101;
    return Harness::createProject(spec, 1, error);
}

void invokeSlot(const char *slot)
{
    Harness::invokeWindowSlot(slot);
    Harness::processEvents();
    Harness::fixRandomColours();
}

/**
 *
 * Select exactly the given rows of one of the editor's lists (masks,
 * segments, curves or output objects), as clicks in the list would.
 *
 **/
void selectOnly(const QList<OutputObject *> &objects, const QList<int> &rows)
{
    for (int i = 0; i < objects.count(); i++)
    {
        QTreeWidgetItem *widgetItem = Harness::window()->outputObjectsPanel->item(i);
        QVERIFY(widgetItem != nullptr);
        widgetItem->setSelected(rows.contains(i));
    }
}

/// The masks overload: their rows are the Masks panel's
void selectOnly(const QList<Mask *> &masks, const QList<int> &rows)
{
    for (int i = 0; i < masks.count(); i++)
    {
        QTreeWidgetItem *widgetItem = Harness::window()->masksPanel->item(i);
        QVERIFY(widgetItem != nullptr);
        widgetItem->setSelected(rows.contains(i));
    }
}

/// The curves overload: their rows are the Curves panel's
void selectOnly(const QList<Curve *> &curves, const QList<int> &rows)
{
    for (int i = 0; i < curves.count(); i++)
    {
        QTreeWidgetItem *widgetItem = Harness::window()->curvesPanel->item(i);
        QVERIFY(widgetItem != nullptr);
        widgetItem->setSelected(rows.contains(i));
    }
}

/// The segments overload: their rows are the Segments panel's
void selectOnly(const QList<Segment *> &segments, const QList<int> &rows)
{
    for (int i = 0; i < segments.count(); i++)
    {
        QTreeWidgetItem *widgetItem = Harness::window()->segmentsPanel->item(i);
        QVERIFY(widgetItem != nullptr);
        widgetItem->setSelected(rows.contains(i));
    }
}

}

void TestEditing::initTestCase()
{
    QVERIFY(Harness::window() != nullptr);
}

void TestEditing::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

/// Each slice's count of pixels in masks 1 and 2, as its file (or the write queue) holds them
QStringList maskCountsPerSlice()
{
    requireProject()->sliceWriter().flush();
    QStringList lines;
    const int sliceCount = requireProject()->slices().fileCount;
    for (int slice = 0; slice < sliceCount; slice++)
    {
        const QByteArray masks = readMasks(*requireProject(), requireProject()->settingsFileName(), slice);
        lines << QStringLiteral("  slice %1: mask 1 %2, mask 2 %3").arg(slice).arg(masks.count(static_cast<char>(1))).arg(masks.count(static_cast<char>(2)));
    }
    return lines;
}

/// Selects exactly the given working slices in the slice list
void selectSlices(const QList<int> &slices)
{
    QListWidget *list = Harness::window()->SliceSelectorList;
    list->clearSelection();
    for (int slice : slices) list->item(slice)->setSelected(true);
}

/**
 *
 * Add mask stops at MAX_MASKS masks (a pixel's mask number is one byte): the
 * next press says so and adds nothing.
 *
 **/
void TestEditing::addMaskStopsAtTheLimit()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_mask_limit"), &error), qPrintable(error));
    QCOMPARE(requireProject()->maxUsedMask(), requireProject()->maskSettings().count() - 1);
    while (requireProject()->maskSettings().count() < MAX_MASKS - 1)
    {
        requireProject()->addMaskSetting(new Mask(*requireProject(), QStringLiteral("Mask")));
        requireProject()->adjustMaxUsedMask(1);
    }
    invokeSlot("on_MaskAdd_pressed"); // the last one
    QCOMPARE(requireProject()->maskSettings().count(), MAX_MASKS);
    QCOMPARE(requireProject()->maxUsedMask(), MAX_MASKS - 1);
    QVERIFY(DialogResponder::instance()->messages().isEmpty());

    invokeSlot("on_MaskAdd_pressed");
    QCOMPARE(requireProject()->maskSettings().count(), MAX_MASKS);
    QCOMPARE(requireProject()->maxUsedMask(), MAX_MASKS - 1);
    QCOMPARE(DialogResponder::instance()->messages().count(), 1);
    QVERIFY(DialogResponder::instance()->messages().constFirst().contains(QString::number(MAX_MASKS)));
}

/**
 *
 * The Masks menu's copy commands (copy the selected masks from the previous
 * slice, from the current one or from the next one into the selected
 * slices, and from one selected slice into the current one), each slice's
 * masks after each, and the messages for no mask selected and the first
 * slice. A locked mask is never painted over. Baseline before the work
 * moves out of ProgressDialog.
 *
 **/
void TestEditing::maskCopyCommands()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_mask_copy"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    QCOMPARE(requireProject()->maskSettings().count(), 3);
    requireProject()->setCurrentMode(EditMode::Mask);
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    Harness::gotoSlice(3);
    requireProject()->setSelectedMask(1);
    guiState().brush().mask(30, 30, 1);
    requireProject()->setSelectedMask(2);
    guiState().brush().mask(60, 50, 2);
    Harness::gotoSlice(5);
    guiState().brush().mask(32, 32, 2); // overlaps mask 1's square from slice 3
    Harness::gotoSlice(0);
    requireProject()->maskSettings().at(2)->lock = true; // copies must not paint over it

    QStringList lines;
    const auto record = [&lines](const QString &step)
    {
        lines << QStringLiteral("%1 (current slice %2)").arg(step).arg(requireProject()->currentFile());
        lines << maskCountsPerSlice();
        lines << DialogResponder::instance()->messages();
        DialogResponder::instance()->reset();
    };
    record(QStringLiteral("painted"));

    QList<Mask *> masks = requireProject()->maskSettings();
    Harness::gotoSlice(4);
    selectSlices({4, 5, 6});
    selectOnly(masks, {1});
    invokeSlot("on_actionMaskCopy_selected_from_Previous_triggered");
    record(QStringLiteral("mask 1 from the previous slice (3) to slices 4, 5, 6"));

    Harness::gotoSlice(3);
    requireProject()->maskSettings().at(2)->lock = false;
    selectSlices({3, 7, 8});
    selectOnly(masks, {1, 2});
    invokeSlot("on_actionMaskCopy_all_from_previous_triggered");
    record(QStringLiteral("masks 1 and 2 from the current slice (3) to slices 7, 8"));

    Harness::gotoSlice(2);
    selectSlices({0, 1});
    selectOnly(masks, {2});
    invokeSlot("on_actionMaskCopy_selected_from_next_triggered");
    record(QStringLiteral("mask 2 from the next slice (3) to slices 0, 1"));

    Harness::gotoSlice(9);
    selectSlices({5});
    selectOnly(masks, {1, 2});
    invokeSlot("on_actionMaskCopy_all_from_next_triggered");
    record(QStringLiteral("masks 1 and 2 from the selected slice (5) to the current one (9)"));

    selectOnly(masks, {});
    invokeSlot("on_actionMaskCopy_all_from_previous_triggered");
    record(QStringLiteral("no mask selected"));

    Harness::gotoSlice(0);
    selectOnly(masks, {1});
    invokeSlot("on_actionMaskCopy_selected_from_Previous_triggered");
    record(QStringLiteral("from the previous slice on the first slice"));

    VERIFY_GOLDEN(QStringLiteral("editing_mask_copy"), lines);
}

void TestEditing::maskBrush()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_mask"), &error), qPrintable(error));

    invokeSlot("on_MaskAdd_pressed");
    QCOMPARE(requireProject()->maskSettings().count(), 2);
    requireProject()->setCurrentMode(EditMode::Mask);
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(30, 30, 1);
    guiState().brush().mask(34, 32, 1);
    guiState().brush().mask(60, 50, 1);
    guiState().brush().resize(3, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(0, 0, 1);       // corner: brush partly outside the image
    guiState().brush().mask(97, 74, 1);     // opposite corner
    QVERIFY(requireProject()->masksDirty());

    VERIFY_GOLDEN(QStringLiteral("editing_mask_state"), dumpProjectState(Harness::projectRoot()));
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    VERIFY_GOLDEN(QStringLiteral("editing_mask_files"), dumpWorkingFiles(Harness::projectRoot()));
}

void TestEditing::lockBrush()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_lock"), &error), qPrintable(error));

    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().resize(9, PaintBrush::Shape::Square, 0);
    guiState().brush().lock(40, 40, 255);
    guiState().brush().lock(48, 40, 255);
    guiState().brush().resize(3, PaintBrush::Shape::Square, 0);
    guiState().brush().lock(44, 40, 0);     // unlock a hole in the middle
    QVERIFY(requireProject()->locksDirty());

    VERIFY_GOLDEN(QStringLiteral("editing_lock_state"), dumpProjectState(Harness::projectRoot()));
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    VERIFY_GOLDEN(QStringLiteral("editing_lock_files"), dumpWorkingFiles(Harness::projectRoot()));
}

void TestEditing::brightenBrush()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_brighten"), &error), qPrintable(error));
    Harness::pressGenerate(0);

    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    // No endStroke() first: the first stroke after opening relies on the
    // stroke buffer starting at zero.
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    guiState().brush().brighten(20, 20, 0, 40);
    guiState().brush().brighten(22, 24, 0, 40);   // same stroke: overlapping pixels are not brightened twice
    Harness::endStroke();
    guiState().brush().brighten(70, 60, 0, -30);
    Harness::endStroke();

    VERIFY_GOLDEN(QStringLiteral("editing_brighten_state"), dumpProjectState(Harness::projectRoot()));
}

void TestEditing::segmentBrush()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_segment"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    invokeSlot("on_SegmentAdd_pressed");
    QCOMPARE(requireProject()->segmentCount(), 2);

    requireProject()->setCurrentMode(EditMode::Segment);
    requireProject()->setCurrentSegment(1);
    guiState().brush().resize(8, PaintBrush::Shape::Square, 0);
    guiState().brush().segment(50, 40, 255);
    guiState().brush().segment(56, 44, 255);
    requireProject()->setCurrentRightSegment(-2);      // right button in delete mode
    guiState().brush().resize(4, PaintBrush::Shape::Square, 0);
    guiState().brush().segment(53, 42, 0);

    VERIFY_GOLDEN(QStringLiteral("editing_segment_state"), dumpProjectState(Harness::projectRoot()));
}

/**
 *
 * Moving to another slice writes the current one out and loads the next; the
 * edits on each slice must be exactly what comes back on return.
 *
 **/
void TestEditing::editsPersistAcrossSliceChanges()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_navigation"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);

    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(25, 25, 1);
    const QString sliceZero = Harness::currentSliceFingerprint();

    Harness::gotoSlice(4);
    QCOMPARE(requireProject()->currentFile(), 4);
    guiState().brush().lock(60, 30, 255);
    guiState().brush().mask(65, 35, 1);
    const QString sliceFour = Harness::currentSliceFingerprint();
    QVERIFY(sliceFour != sliceZero);

    Harness::gotoSlice(0);
    QCOMPARE(Harness::currentSliceFingerprint(), sliceZero);
    Harness::gotoSlice(4);
    QCOMPARE(Harness::currentSliceFingerprint(), sliceFour);
    Harness::gotoSlice(9);
    Harness::gotoSlice(4);
    QCOMPARE(Harness::currentSliceFingerprint(), sliceFour);

    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    VERIFY_GOLDEN(QStringLiteral("editing_navigation_files"), dumpWorkingFiles(Harness::projectRoot()));
}

void TestEditing::undoRedoRestoresBuffers()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_undo"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);

    const QString before = Harness::currentSliceFingerprint();
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(30, 30, 1);
    guiState().brush().lock(50, 30, 255);
    const QString after = Harness::currentSliceFingerprint();
    QVERIFY(before != after);

    // In the application Undo only becomes available once the undo timer has
    // stored a step.
    invokeSlot("undoTimer");
    QVERIFY(Harness::window()->actionUndo->isEnabled());
    invokeSlot("undo");
    QCOMPARE(Harness::currentSliceFingerprint(), before);
    invokeSlot("redo");
    QCOMPARE(Harness::currentSliceFingerprint(), after);

    // Undo across a slice change: the move is itself an undo step.
    Harness::gotoSlice(3);
    guiState().brush().mask(40, 40, 1);
    const QString sliceThreeEdited = Harness::currentSliceFingerprint();
    invokeSlot("undoTimer");
    invokeSlot("undo");
    QVERIFY(Harness::currentSliceFingerprint() != sliceThreeEdited);
    invokeSlot("redo");
    QCOMPARE(Harness::currentSliceFingerprint(), sliceThreeEdited);

    VERIFY_GOLDEN(QStringLiteral("editing_undo_state"), dumpProjectState(Harness::projectRoot()));
}

/**
 *
 * Undo and Redo with no history left must do nothing. They used to call
 * Error(), which ends the program. Undo straight after an edit, before the
 * undo timer has stored a step, must still undo that edit.
 *
 **/
void TestEditing::undoWithoutHistoryDoesNothing()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_undo_empty"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    const QString start = Harness::currentSliceFingerprint();

    // Run out of history in both directions.
    for (int i = 0; i < 4; i++)
    {
        invokeSlot("undo");
    }
    QCOMPARE(Harness::currentSliceFingerprint(), start);
    QVERIFY(requireProject()->undoHistory().undoSteps().count() < 2);
    QVERIFY(!Harness::window()->actionUndo->isEnabled());
    while (!requireProject()->undoHistory().redoSteps().isEmpty())
    {
        invokeSlot("redo");
    }
    invokeSlot("redo");
    QCOMPARE(Harness::currentSliceFingerprint(), start);
    QVERIFY(!Harness::window()->actionRedo->isEnabled());

    // Edit, then undo at once: the pending edit is stored and undone.
    for (int i = 0; i < 4; i++)
    {
        invokeSlot("undo");
    }
    const QString beforeEdit = Harness::currentSliceFingerprint();
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(30, 30, 1);
    QVERIFY(Harness::currentSliceFingerprint() != beforeEdit);
    invokeSlot("undo");
    QCOMPARE(Harness::currentSliceFingerprint(), beforeEdit);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

/**
 *
 * The save (Dirty) and undo (UndoDirty) flags for masks, locks and curves,
 * and the undo and redo history sizes, after each kind of edit, the undo
 * timer, writing the slice, Undo, Redo and a slice change. The last Redo
 * follows a lock stroke made after an Undo: it records which flag a lock
 * restore clears.
 *
 **/
void TestEditing::dirtyFlagsFollowEditsSavesAndUndo()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_dirty"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_Curve_Add_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->setSelectedCurve(0);

    QStringList lines;
    auto record = [&lines](const QString &step)
    {
        lines << QStringLiteral("%1: dirty masks %2 locks %3 curves %4; undo dirty masks %5 locks %6 curves %7; undo events %8, redo events %9")
              .arg(step)
              .arg(requireProject()->masksDirty())
              .arg(requireProject()->locksDirty())
              .arg(requireProject()->curvesDirty())
              .arg(requireProject()->masksUndoDirty())
              .arg(requireProject()->locksUndoDirty())
              .arg(requireProject()->curvesUndoDirty())
              .arg(requireProject()->undoHistory().undoSteps().count())
              .arg(requireProject()->undoHistory().redoSteps().count());
    };
    record(QStringLiteral("new"));

    requireProject()->setCurrentMode(EditMode::Mask);
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(30, 30, 1);
    record(QStringLiteral("mask stroke"));
    invokeSlot("undoTimer");
    record(QStringLiteral("undo timer"));

    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().lock(50, 30, 255);
    record(QStringLiteral("lock stroke"));

    requireProject()->setCurrentMode(EditMode::Curve);
    guiState().setLastMouseX(20);
    guiState().setLastMouseY(20);
    addNode(*requireProject());
    record(QStringLiteral("curve node"));
    invokeSlot("undoTimer");
    record(QStringLiteral("undo timer"));

    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    record(QStringLiteral("slice written"));

    invokeSlot("undo");
    record(QStringLiteral("undo"));
    invokeSlot("redo");
    record(QStringLiteral("redo"));
    invokeSlot("undo");
    record(QStringLiteral("undo again"));

    requireProject()->setCurrentMode(EditMode::Lock);
    guiState().brush().lock(10, 10, 255);
    record(QStringLiteral("lock stroke after undo"));
    invokeSlot("redo");
    record(QStringLiteral("redo after lock stroke"));
    invokeSlot("undoTimer");
    record(QStringLiteral("undo timer"));

    Harness::gotoSlice(2);
    record(QStringLiteral("slice change"));
    invokeSlot("undo");
    record(QStringLiteral("undo slice change"));

    VERIFY_GOLDEN(QStringLiteral("editing_dirty_flags"), lines);
}

/**
 *
 * With the undo memory limit at 1 MB, the oldest undo steps are dropped as
 * new ones are stored. Record how many steps are kept as edits are stored,
 * after several Undos (which move steps to the redo list), and after new
 * edits that clear the redo list; Undo still restores the last stored step.
 * A step keeps only what changed, so each edit also fills segment 1's grey
 * data with noise (which does not compress): about 7.5 kB a step.
 *
 **/
void TestEditing::undoHistoryIsTrimmedToTheMemoryLimit()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_undo_limit"), &error), qPrintable(error));
    const int savedUndoMem = appSettings().undoMemoryMB();
    auto restore = qScopeGuard([savedUndoMem]()
    {
        appSettings().setUndoMemoryMB(savedUndoMem);
    });
    appSettings().setUndoMemoryMB(1);
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->setCurrentMode(EditMode::Mask);
    guiState().brush().resize(5, PaintBrush::Shape::Square, 0);

    QStringList lines;
    auto record = [&lines](const QString &step)
    {
        lines << QStringLiteral("%1: undo events %2, redo events %3")
              .arg(step)
              .arg(requireProject()->undoHistory().undoSteps().count())
              .arg(requireProject()->undoHistory().redoSteps().count());
    };
    auto noise = [](quint32 seed)
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        QImage *grey = requireProject()->greyArrays()[0];
        QRandomGenerator random(seed);
        uchar *bits = grey->bits();
        for (qsizetype i = 0; i < grey->sizeInBytes(); i++) bits[i] = static_cast<uchar>(random.bounded(256));
        requireProject()->segments()[0]->undoDirty = true;
        requireProject()->segments()[0]->dirty = true;
    };
    record(QStringLiteral("start"));
    for (int i = 1; i <= 200; i++)
    {
        guiState().brush().mask(5 + (i % 80), 10 + (i % 50), 1);
        noise(static_cast<quint32>(i));
        invokeSlot("undoTimer");
        if (i % 20 == 0)
        {
            record(QStringLiteral("after %1 stored edits").arg(i));
        }
    }

    const QString lastEdit = Harness::currentSliceFingerprint();
    for (int i = 1; i <= 5; i++)
    {
        invokeSlot("undo");
    }
    record(QStringLiteral("after 5 undos"));
    QVERIFY(Harness::currentSliceFingerprint() != lastEdit);
    for (int i = 1; i <= 5; i++)
    {
        invokeSlot("redo");
    }
    record(QStringLiteral("after 5 redos"));
    QCOMPARE(Harness::currentSliceFingerprint(), lastEdit);

    for (int i = 1; i <= 5; i++)
    {
        invokeSlot("undo");
    }
    for (int i = 1; i <= 20; i++)
    {
        guiState().brush().mask(60, 5 + i, 1);
        noise(static_cast<quint32>(1000 + i));
        invokeSlot("undoTimer");
    }
    record(QStringLiteral("after 5 undos and 20 new stored edits"));

    const QString beforeLast = Harness::currentSliceFingerprint();
    guiState().brush().mask(80, 60, 1);
    invokeSlot("undoTimer");
    invokeSlot("undo");
    QCOMPARE(Harness::currentSliceFingerprint(), beforeLast);
    record(QStringLiteral("after the last undo"));

    VERIFY_GOLDEN(QStringLiteral("editing_undo_limit"), lines);
}

/**
 *
 * An undo memory limit of 2048 MB or more (the Settings box allows far
 * more) must not overflow: every stored edit is kept and Undo still works.
 * The limit used to be worked out in an int, so 3000 MB came out negative
 * and the trim loop ran past the last step.
 *
 **/
void TestEditing::undoMemoryLimitAboveTwoGigabytes()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_undo_big_limit"), &error), qPrintable(error));
    const int savedUndoMem = appSettings().undoMemoryMB();
    auto restore = qScopeGuard([savedUndoMem]()
    {
        appSettings().setUndoMemoryMB(savedUndoMem);
    });
    appSettings().setUndoMemoryMB(3000);
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->setCurrentMode(EditMode::Mask);
    guiState().brush().resize(5, PaintBrush::Shape::Square, 0);

    const int stepsBefore = requireProject()->undoHistory().undoSteps().count();
    QString beforeLast;
    for (int i = 1; i <= 5; i++)
    {
        beforeLast = Harness::currentSliceFingerprint();
        guiState().brush().mask(10 + i * 5, 20, 1);
        invokeSlot("undoTimer");
    }
    QCOMPARE(requireProject()->undoHistory().undoSteps().count(), stepsBefore + 5);
    invokeSlot("undo");
    QCOMPARE(Harness::currentSliceFingerprint(), beforeLast);
}

namespace
{

/// Every curve on every stored slice, with its automatic range: what curve undo must put back
QStringList curveState()
{
    QStringList state;
    const QList<Curve *> curves = requireProject()->curves();
    for (int curve = 0; curve < curves.count(); curve++)
    {
        const Curve *item = curves.at(curve);
        state << QStringLiteral("Curve[%1] automatic=%2 %3-%4").arg(curve).arg(item->automaticallyInterpolated ? 1 : 0)
              .arg(item->automaticStartSlice).arg(item->automaticEndSlice);
        for (int slice = 0; slice < item->splinePoints.count(); slice++)
        {
            const PointList *points = item->splinePoints.at(slice);
            if (points->count == 0 && points->x.isEmpty() && points->fixed.isEmpty()) continue;
            QStringList nodes;
            for (int node = 0; node < points->x.count() && node < points->y.count(); node++)
            {
                nodes << QStringLiteral("%1,%2").arg(points->x.at(node), 0, 'f', 4).arg(points->y.at(node), 0, 'f', 4);
            }
            state << QStringLiteral("  [%1] count=%2 fixed=%3 %4").arg(slice).arg(points->count)
                  .arg(QString::fromLatin1(points->fixed.toHex())).arg(nodes.join(QLatin1Char(' ')));
        }
    }
    return state;
}

/// Draws nodes of the selected curve on the current slice, as clicks in curve mode do, and stores them as a step
void drawNodes(int curve, const QList<QPoint> &nodes)
{
    requireProject()->setSelectedCurve(curve);
    requireProject()->setCurrentMode(EditMode::Curve);
    for (const QPoint &node : nodes)
    {
        guiState().setLastMouseX(node.x());
        guiState().setLastMouseY(node.y());
        addNode(*requireProject());
    }
    invokeSlot("undoTimer");
}

}

void TestEditing::curveUndoRestoresEveryCurveCommand_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<int>("zSparsity");
    const QStringList commands = {QStringLiteral("draw nodes"), QStringLiteral("remove node"), QStringLiteral("copy to selected"),
                                  QStringLiteral("copy from previous"), QStringLiteral("copy to current"), QStringLiteral("interpolate"),
                                  QStringLiteral("remove from selected slices"), QStringLiteral("resize"), QStringLiteral("automate"),
                                  QStringLiteral("stop automation"), QStringLiteral("release node"), QStringLiteral("release slice")
                                 };
    for (int zSparsity : {1, 2})
    {
        for (const QString &command : commands)
        {
            QTest::newRow(qPrintable(QStringLiteral("%1, %2").arg(command, zSparsity == 1 ? QStringLiteral("every slice") : QStringLiteral("every second slice"))))
                    << command << zSparsity;
        }
    }
}

/**
 *
 * Every curve command, then Undo: the curves on every slice (points, fixed
 * nodes, automatic range) must be exactly as before the command. Two curves:
 * curve 0 drawn on slices 0 and 5 with four nodes each, curve 1 on slice 2
 * only (so it can be automated; to release nodes, it is automated over
 * slices 1 to 6 and copied to slice 4, which fixes that slice's nodes). Run with every slice used and with every
 * second slice of 20, where the curves are stored per source slice.
 *
 * Each is one undo step, with no question: Redo gives the state after it
 * back, and Undo again the state before it. (Commands that can change other
 * slices used to store every curve first, ask "There is no Redo!" on Undo and
 * leave nothing to redo.)
 *
 **/
void TestEditing::curveUndoRestoresEveryCurveCommand()
{
    QFETCH(QString, command);
    QFETCH(int, zSparsity);
    DatasetSpec spec;
    // A project of its own for each row (File > New will not overwrite one)
    spec.name = QStringLiteral("editing_curve_commands_%1_%2").arg(QString(command).replace(QLatin1Char(' '), QLatin1Char('_'))).arg(zSparsity);
    spec.slices = 10 * zSparsity;
    spec.seed = 101;
    spec.zSparsity = zSparsity;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().files.count(), 10);
    MainWindow *window = Harness::window();
    invokeSlot("on_Curve_Add_pressed");
    invokeSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 2);
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60), QPoint(18, 55)});
    Harness::gotoSlice(5);
    drawNodes(0, {QPoint(30, 25), QPoint(60, 24), QPoint(62, 50), QPoint(28, 52)});
    Harness::gotoSlice(2);
    drawNodes(1, {QPoint(40, 30), QPoint(55, 35), QPoint(45, 45)});
    Harness::gotoSlice(0);
    invokeSlot("undoTimer");

    // Commands that work on an automated curve start from curve 1 automated over slices 1 to 6
    const bool automated = command == QStringLiteral("stop automation") || command == QStringLiteral("release node")
                           || command == QStringLiteral("release slice");
    if (automated)
    {
        selectOnly(requireProject()->curves(), {1});
        selectSlices({1, 2, 3, 4, 5, 6});
        invokeSlot("on_actionAutomate_curve_over_selected_slices_triggered");
        QVERIFY(requireProject()->curves()[1]->automaticallyInterpolated);
        // Every node inside the range is calculated; copying the curve to slice 4 fixes that slice's nodes
        Harness::gotoSlice(2);
        selectSlices({4});
        invokeSlot("on_actionCopy_from_current_slice_to_selected_triggered");
        Harness::gotoSlice(4);
        invokeSlot("undoTimer");
    }

    const QStringList before = curveState();
    const QStringList messagesBefore = DialogResponder::instance()->messages();
    if (command == QStringLiteral("draw nodes"))
    {
        drawNodes(0, {QPoint(50, 70)});
    }
    else if (command == QStringLiteral("remove node"))
    {
        requireProject()->setSelectedCurve(0);
        guiState().setLastMouseX(70);
        guiState().setLastMouseY(22);
        invokeSlot("on_actionRemove_node_under_cursor_triggered");
    }
    else if (command == QStringLiteral("copy to selected"))
    {
        selectOnly(requireProject()->curves(), {0});
        selectSlices({1, 2, 3});
        invokeSlot("on_actionCopy_from_current_slice_to_selected_triggered");
    }
    else if (command == QStringLiteral("copy from previous"))
    {
        Harness::gotoSlice(1);
        invokeSlot("undoTimer");
        selectOnly(requireProject()->curves(), {0});
        selectSlices({7, 8});
        invokeSlot("on_actionCopyCurvesFromPrevious_triggered");
    }
    else if (command == QStringLiteral("copy to current"))
    {
        Harness::gotoSlice(3);
        invokeSlot("undoTimer");
        selectOnly(requireProject()->curves(), {0});
        selectSlices({5});
        invokeSlot("on_actionCopyCurvesToCurrent_triggered");
    }
    else if (command == QStringLiteral("interpolate"))
    {
        selectOnly(requireProject()->curves(), {0});
        selectSlices({0, 1, 2, 3, 4, 5});
        invokeSlot("on_actionInterpolate_over_selected_slices_triggered");
    }
    else if (command == QStringLiteral("remove from selected slices"))
    {
        selectOnly(requireProject()->curves(), {0});
        selectSlices({0, 5});
        invokeSlot("on_actionRemove_selected_curves_from_selected_slices_triggered");
    }
    else if (command == QStringLiteral("resize"))
    {
        selectOnly(requireProject()->curves(), {0});
        selectSlices({0, 5});
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            CurveResizeDialog *dialog = qobject_cast<CurveResizeDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->doubleSpinBox->setValue(150.0);
            QMetaObject::invokeMethod(dialog, "on_buttonBox_accepted", Qt::DirectConnection);
            return true;
        });
        invokeSlot("on_actionResize_keeping_curve_shape_triggered");
        QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    }
    else if (command == QStringLiteral("automate"))
    {
        selectOnly(requireProject()->curves(), {1});
        selectSlices({1, 2, 3, 4, 5, 6});
        invokeSlot("on_actionAutomate_curve_over_selected_slices_triggered");
    }
    else if (command == QStringLiteral("stop automation"))
    {
        selectOnly(requireProject()->curves(), {1});
        invokeSlot("on_actionStop_automatic_curve_interpolation_triggered");
    }
    else if (command == QStringLiteral("release node") || command == QStringLiteral("release slice"))
    {
        requireProject()->setSelectedCurve(1);
        const PointList *points = requireProject()->curves()[1]->splinePoints[4 * zSparsity];
        QVERIFY(points->count > 0);
        QVERIFY(points->fixed.contains(char(1)));
        guiState().setLastMouseX(qRound(points->x.at(0)));
        guiState().setLastMouseY(qRound(points->y.at(0)));
        invokeSlot(command == QStringLiteral("release node") ? "on_actionMake_node_under_cursor_calculated_triggered"
                   : "on_actionMake_current_slice_nodes_calculated_triggered");
    }
    const QStringList after = curveState();
    QVERIFY2(after != before, qPrintable(QStringLiteral("the command changed no curve; messages: ")
                                         + DialogResponder::instance()->messages().mid(messagesBefore.count()).join(QStringLiteral(" | "))));

    const int messagesAfterCommand = DialogResponder::instance()->messages().count();
    invokeSlot("undo");
    QCOMPARE(curveState(), before);
    QVERIFY(window->actionRedo->isEnabled());
    invokeSlot("redo");
    QCOMPARE(curveState(), after);
    invokeSlot("undo");
    QCOMPARE(curveState(), before);
    QCOMPARE(DialogResponder::instance()->messages().count(), messagesAfterCommand); //no question
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * Remove node takes the node nearest the mouse off the selected curve. With
 * four nodes left (the fewest a curve may have) it asks whether to remove
 * every node from the slice instead: Cancel leaves the four, Ok removes them.
 *
 **/
void TestEditing::removeNodeAsksBeforeEmptyingASlice()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("editing_remove_node_question");
    spec.slices = 3;
    spec.seed = 103;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    invokeSlot("on_Curve_Add_pressed");
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22)}); // the first click makes four nodes, the second a fifth
    const auto nodeCount = []()
    {
        return requireProject()->curves()[0]->splinePoints[0]->count;
    };
    QCOMPARE(nodeCount(), 5);
    const auto removeNodeAt = [](int x, int y)
    {
        requireProject()->setSelectedCurve(0);
        guiState().setLastMouseX(x);
        guiState().setLastMouseY(y);
        invokeSlot("on_actionRemove_node_under_cursor_triggered");
    };
    const auto answer = [](QMessageBox::StandardButton button)
    {
        DialogResponder::instance()->pushHandler([button](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || !box->text().startsWith(QStringLiteral("Minimum of four points"))) return false;
            box->button(button)->click();
            return true;
        });
    };

    DialogResponder::instance()->reset();
    removeNodeAt(70, 22); // five nodes: no question
    QCOMPARE(nodeCount(), 4);
    QVERIFY(DialogResponder::instance()->messages().isEmpty());

    answer(QMessageBox::Cancel);
    removeNodeAt(20, 20);
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(nodeCount(), 4);

    answer(QMessageBox::Ok);
    removeNodeAt(20, 20);
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(nodeCount(), 0);
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * Deleting a curve renumbers the curves after it, and is an undo step. Undo
 * of the delete puts the deleted curve back at its place (curve 0), so the
 * other is curve 1 again with every point it had; each further Undo gives
 * it the points it had at that step, on every slice.
 *
 **/
void TestEditing::curveUndoAfterDeletingACurve()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curve_undo_delete"), &error), qPrintable(error));
    invokeSlot("on_Curve_Add_pressed");
    invokeSlot("on_Curve_Add_pressed");
    // Curve 1's points on every slice, without its index (it is renumbered)
    auto pointsOf = [](int curve)
    {
        QStringList lines = curveState();
        const QString header = QStringLiteral("Curve[%1] ").arg(curve);
        const qsizetype start = lines.indexOf(QRegularExpression(QStringLiteral("^") + QRegularExpression::escape(header) + QStringLiteral(".*")));
        QStringList points;
        for (qsizetype i = start + 1; start >= 0 && i < lines.count() && lines.at(i).startsWith(QLatin1Char(' ')); i++) points << lines.at(i);
        return points;
    };
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60)});
    const QStringList empty = pointsOf(1);
    drawNodes(1, {QPoint(30, 30), QPoint(60, 32), QPoint(50, 60)});
    Harness::gotoSlice(4);
    drawNodes(1, {QPoint(35, 35), QPoint(65, 37), QPoint(55, 65)});
    const QStringList drawnOnTwoSlices = pointsOf(1);
    drawNodes(1, {QPoint(40, 70)});
    const QStringList extended = pointsOf(1);
    QVERIFY(empty.isEmpty() && drawnOnTwoSlices.count() == 2 && extended != drawnOnTwoSlices);

    selectOnly(requireProject()->curves(), {0});
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || !box->text().startsWith(QStringLiteral("This will remove"))) return false;
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    invokeSlot("on_CurveDelete_pressed");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(requireProject()->curveCount(), 1);
    QCOMPARE(pointsOf(0), extended);

    invokeSlot("undo"); //the delete
    QCOMPARE(requireProject()->curveCount(), 2);
    QCOMPARE(pointsOf(1), extended);
    QVERIFY(!pointsOf(0).isEmpty());
    invokeSlot("undo");
    QCOMPARE(requireProject()->curveCount(), 2);
    QCOMPARE(pointsOf(1), drawnOnTwoSlices);
    // Back past the slice change and the drawing on slice 0: curve 1 had no points then
    for (int press = 0; press < 3 && pointsOf(1) != empty; press++) invokeSlot("undo");
    QCOMPARE(pointsOf(1), empty);
    QCOMPARE(requireProject()->curveCount(), 2);
    DialogResponder::instance()->reset();
}

/**
 *
 * Undo after a curve is deleted and a new one added in its place in the
 * list: each step must go back to the curve it was made on. Curves 0 and 1
 * are drawn, curve 0 deleted (curve 1 becomes curve 0), a new curve added
 * (curve 1 again) and drawn. Undo empties the new curve and leaves the other;
 * the next removes the new curve, the next puts the deleted one back (the
 * other is curve 1 again, with its points), the next empties the other.
 * Redo of all four ends where it began. Curves are told apart by Curve::id.
 *
 **/
void TestEditing::curveUndoKeepsToEachCurveAfterDeleteAndAdd()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curve_undo_delete_add"), &error), qPrintable(error));
    invokeSlot("on_Curve_Add_pressed");
    invokeSlot("on_Curve_Add_pressed");
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60)});
    drawNodes(1, {QPoint(30, 30), QPoint(60, 32), QPoint(50, 60)});
    auto pointCount = [](int curve)
    {
        return requireProject()->curves()[curve]->splinePoints[0]->count;
    };

    selectOnly(requireProject()->curves(), {0});
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || !box->text().startsWith(QStringLiteral("This will remove"))) return false;
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    invokeSlot("on_CurveDelete_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    invokeSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 2);
    const int keptPoints = pointCount(0);
    drawNodes(1, {QPoint(40, 40), QPoint(65, 45), QPoint(45, 66), QPoint(25, 50)});
    const int newPoints = pointCount(1);
    QVERIFY(keptPoints > 0 && newPoints > 0 && newPoints != keptPoints);
    QCOMPARE(pointCount(0), keptPoints);
    const int keptId = requireProject()->curves()[0]->id;
    const int newId = requireProject()->curves()[1]->id;
    auto idAt = [](int curve)
    {
        return requireProject()->curves()[curve]->id;
    };

    invokeSlot("undo"); //the new curve's drawing
    QCOMPARE(idAt(0), keptId);
    QCOMPARE(pointCount(0), keptPoints);
    QCOMPARE(idAt(1), newId);
    QCOMPARE(pointCount(1), 0);
    invokeSlot("undo"); //the add
    QCOMPARE(requireProject()->curveCount(), 1);
    QCOMPARE(idAt(0), keptId);
    QCOMPARE(pointCount(0), keptPoints);
    invokeSlot("undo"); //the delete: the kept curve is curve 1 again
    QCOMPARE(requireProject()->curveCount(), 2);
    QCOMPARE(idAt(1), keptId);
    QCOMPARE(pointCount(1), keptPoints);
    QVERIFY(pointCount(0) > 0);
    invokeSlot("undo"); //the drawing of curve 1
    QCOMPARE(pointCount(1), 0);
    QVERIFY(pointCount(0) > 0);
    for (int press = 0; press < 4; press++) invokeSlot("redo");
    QCOMPARE(requireProject()->curveCount(), 2);
    QCOMPARE(idAt(0), keptId);
    QCOMPARE(pointCount(0), keptPoints);
    QCOMPARE(idAt(1), newId);
    QCOMPARE(pointCount(1), newPoints);
    DialogResponder::instance()->reset();
}

namespace
{
/// The curves and output objects as the state dump has them (every saved field and every point)
QStringList curvesAndOutputObjects()
{
    QStringList lines;
    for (const QString &line : dumpProjectState(Harness::projectRoot()))
    {
        if (line.startsWith(QStringLiteral("Curves.count")) || line.startsWith(QStringLiteral("Curve["))
                || line.startsWith(QStringLiteral("OutputObjects.count")) || line.startsWith(QStringLiteral("OutputObject[")))
        {
            lines << line;
        }
    }
    return lines;
}

/// Deletes the curves in @p rows, answering the question with Ok
void deleteCurves(const QList<int> &rows)
{
    selectOnly(requireProject()->curves(), rows);
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || !box->text().startsWith(QStringLiteral("This will remove"))) return false;
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    invokeSlot("on_CurveDelete_pressed");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
}

/// A new output object of the curves in @p rows only
void newCurveOutputObject(const QList<int> &rows)
{
    Harness::window()->outputObjectsPanel->DirectCurves->setChecked(true);
    selectOnly(requireProject()->maskSettings(), {});
    selectOnly(requireProject()->segments(), {});
    selectOnly(requireProject()->outputObjects(), {});
    selectOnly(requireProject()->curves(), rows);
    invokeSlot("on_OutputObjectNew_clicked");
}
}

namespace
{
/// The bars the range histogram shows (visible rectangles above the grey ramp), sorted: range and strength,
/// and the colour if @p colour (the harness resets colours after each slot without redrawing the histogram)
QStringList rangeHistogramBars(bool colour = true)
{
    QStringList bars;
    for (QGraphicsItem *item : guiState().rangeScene()->items())
    {
        QGraphicsRectItem *bar = dynamic_cast<QGraphicsRectItem *>(item);
        if (bar == nullptr || !bar->isVisible() || bar->zValue() < 1) continue;
        const QColor brush = bar->brush().color();
        QString text = QStringLiteral("%1-%2 alpha %3").arg(bar->rect().left()).arg(bar->rect().right()).arg(brush.alpha());
        if (colour) text += QStringLiteral(" rgb(%1,%2,%3)").arg(brush.red()).arg(brush.green()).arg(brush.blue());
        bars.append(text);
    }
    bars.sort();
    return bars;
}

/// The bars the range histogram should show: one per activated segment, the current one stronger
QStringList expectedRangeHistogramBars(bool colour = true)
{
    QStringList bars;
    const QList<Segment *> segments = requireProject()->segments();
    for (int i = 0; i < segments.count(); i++)
    {
        const Segment *segment = segments[i];
        if (!segment->activated) continue;
        const int alpha = i == requireProject()->currentSegment() ? 170 : 70;
        QString text = QStringLiteral("%1-%2 alpha %3").arg(double(segment->rangeBase)).arg(double(segment->rangeTop)).arg(alpha);
        if (colour) text += QStringLiteral(" rgb(%1,%2,%3)").arg(segment->colour[0]).arg(segment->colour[1]).arg(segment->colour[2]);
        bars.append(text);
    }
    bars.sort();
    return bars;
}
}

/**
 *
 * The range histogram shows one bar for each activated segment, over its
 * range in its colour, the current segment's stronger; none for a
 * deactivated or deleted segment, and none left from the project before.
 * Activating or deactivating by the menu redraws it and marks every slice
 * changed, as the double-click does.
 *
 **/
void TestEditing::rangeHistogramShowsOneBarPerActivatedSegment()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_range_bars"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    window->generationPanel->tabWidget->setCurrentIndex(2);
    for (int i = 0; i < 3; i++) invokeSlot("on_SegmentAdd_pressed");
    const int ranges[4][2] = {{10, 60}, {70, 120}, {130, 200}, {210, 250}};
    requireProject()->withSegments([&ranges](QList<Segment *> &segments)
    {
        for (int i = 0; i < segments.count(); i++)
        {
            segments[i]->rangeBase = ranges[i][0];
            segments[i]->rangeTop = ranges[i][1];
        }
    });
    guiState().rangeScene()->Refresh();
    QCOMPARE(requireProject()->segmentCount(), 4);
    QCOMPARE(rangeHistogramBars().count(), 4);
    QCOMPARE(rangeHistogramBars(), expectedRangeHistogramBars());

    selectOnly(requireProject()->segments(), {1});
    // The menu commands redraw the histogram and mark every slice changed, as the double-click does
    requireProject()->clearAllDirtyFlags();
    invokeSlot("on_actionDeactivate_selected_segments_triggered");
    QCOMPARE(rangeHistogramBars().count(), 3);
    QCOMPARE(rangeHistogramBars(false), expectedRangeHistogramBars(false));
    QVERIFY(!requireProject()->filesDirty().contains(false));
    requireProject()->clearAllDirtyFlags();
    invokeSlot("on_actionActivate_selected_segments_triggered");
    QCOMPARE(rangeHistogramBars().count(), 4);
    QCOMPARE(rangeHistogramBars(false), expectedRangeHistogramBars(false));
    QVERIFY(!requireProject()->filesDirty().contains(false));
    invokeSlot("on_actionDeactivate_selected_segments_triggered");
    guiState().rangeScene()->Refresh(); //for the colours (the harness changed them after the slot)
    QCOMPARE(rangeHistogramBars(), expectedRangeHistogramBars());

    selectOnly(requireProject()->segments(), {2});
    invokeSlot("on_SegmentDelete_pressed");
    QCOMPARE(requireProject()->segmentCount(), 3);
    QCOMPARE(rangeHistogramBars(false), expectedRangeHistogramBars(false));
    guiState().rangeScene()->Refresh();
    QCOMPARE(rangeHistogramBars(), expectedRangeHistogramBars());

    invokeSlot("on_SegmentAdd_pressed");
    guiState().rangeScene()->Refresh();
    QCOMPARE(rangeHistogramBars(), expectedRangeHistogramBars());

    QVERIFY2(freshProject(QStringLiteral("editing_range_bars_next"), &error), qPrintable(error));
    window->generationPanel->tabWidget->setCurrentIndex(2);
    Harness::processEvents();
    QCOMPARE(rangeHistogramBars(false), expectedRangeHistogramBars(false));
    guiState().rangeScene()->Refresh();
    QCOMPARE(rangeHistogramBars(), expectedRangeHistogramBars());
}

/**
 *
 * A curve linked to a segment draws into that segment's slices, so removing
 * it (the Delete command, or Redo of that delete) marks the slices it has
 * points on as changed, for redrawing; an unlinked curve marks nothing.
 *
 **/
void TestEditing::removingASegmentCurveMarksItsSlices()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curve_remove_marks"), &error), qPrintable(error));
    const int nextKey = Harness::window()->outputObjectsPanel->NextKey->currentIndex();
    const auto restoreControls = qScopeGuard([nextKey]
    {
        Harness::window()->outputObjectsPanel->NextKey->setCurrentIndex(nextKey);
    });
    invokeSlot("on_Curve_Add_pressed");
    invokeSlot("on_Curve_Add_pressed");
    for (int slice : {2, 4})
    {
        Harness::gotoSlice(slice);
        drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60)});
    }
    Harness::gotoSlice(6);
    drawNodes(1, {QPoint(30, 30), QPoint(60, 32), QPoint(50, 60)});
    requireProject()->curves()[0]->segment = 1; //linked to segment 0
    requireProject()->curves()[0]->closed = true;
    Harness::gotoSlice(5);
    invokeSlot("undoTimer");
    auto dirtySlices = []()
    {
        QList<int> slices;
        for (int i = 0; i < requireProject()->slices().fileCount; i++) if (requireProject()->fileDirty(i)) slices.append(i);
        return slices;
    };

    requireProject()->clearAllDirtyFlags();
    deleteCurves({1}); //the unlinked one
    QCOMPARE(dirtySlices(), QList<int>());
    requireProject()->clearAllDirtyFlags();
    deleteCurves({0});
    QCOMPARE(requireProject()->curveCount(), 0);
    QCOMPARE(dirtySlices(), QList<int>({2, 4}));

    invokeSlot("undo"); //the linked curve back
    QCOMPARE(requireProject()->curveCount(), 1);
    requireProject()->clearAllDirtyFlags();
    invokeSlot("redo"); //and removed again
    QCOMPARE(requireProject()->curveCount(), 0);
    QCOMPARE(dirtySlices(), QList<int>({2, 4}));
}

/**
 *
 * Adding and deleting a curve are undo steps. Three curves (the middle one
 * renamed, recoloured and drawn on two slices), an output object of the
 * middle curve alone and one of the middle and last. Deleting the middle
 * curve also deletes the first object (left empty) and renumbers the second.
 * Undo must put back every curve and output object exactly (every saved
 * field and every point), Redo delete them again. Adding a curve is a step
 * too; undoing it while it is selected must leave a valid selection, so
 * drawing still works. An output object made after a delete is a step of
 * its own. Finally, output objects changed outside the history must be kept
 * when the delete is undone.
 *
 **/
void TestEditing::curveAddAndDeleteAreUndoSteps()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curve_add_delete"), &error), qPrintable(error));
    // Window controls outlive the project: put back the ones this test moves, so later tests see what they expect
    const int nextKey = Harness::window()->outputObjectsPanel->NextKey->currentIndex();
    const bool directCurves = Harness::window()->outputObjectsPanel->DirectCurves->isChecked();
    const auto restoreControls = qScopeGuard([nextKey, directCurves]
    {
        Harness::window()->outputObjectsPanel->NextKey->setCurrentIndex(nextKey);
        Harness::window()->outputObjectsPanel->DirectCurves->setChecked(directCurves);
    });
    for (int i = 0; i < 3; i++) invokeSlot("on_Curve_Add_pressed");
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60)});
    drawNodes(1, {QPoint(30, 30), QPoint(60, 32), QPoint(50, 60)});
    drawNodes(2, {QPoint(40, 40), QPoint(65, 45), QPoint(45, 66)});
    Harness::gotoSlice(3);
    drawNodes(1, {QPoint(35, 35), QPoint(65, 37), QPoint(55, 65)});
    Curve *middle = requireProject()->curves()[1];
    middle->name = QStringLiteral("Middle");
    middle->colour[0] = 11;
    middle->colour[1] = 22;
    middle->colour[2] = 33;
    middle->closed = true;
    const int objectsBefore = requireProject()->outputObjectsCount();
    newCurveOutputObject({1});
    newCurveOutputObject({1, 2});
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 2);
    invokeSlot("undoTimer");
    const QStringList before = curvesAndOutputObjects();

    deleteCurves({1});
    QCOMPARE(requireProject()->curveCount(), 2);
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 1);
    const QStringList deleted = curvesAndOutputObjects();

    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), before);
    QCOMPARE(requireProject()->curveCount(), 3);
    invokeSlot("redo");
    QCOMPARE(curvesAndOutputObjects(), deleted);
    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), before);

    // Adding a curve: undone while it is selected
    invokeSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 4);
    const QStringList added = curvesAndOutputObjects();
    requireProject()->setSelectedCurve(3);
    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), before);
    QCOMPARE(requireProject()->curveCount(), 3);
    QVERIFY(requireProject()->selectedCurve() < requireProject()->curveCount());
    invokeSlot("redo");
    QCOMPARE(curvesAndOutputObjects(), added);
    requireProject()->setSelectedCurve(3);
    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), before);
    // Drawing after undoing an add must not reach past the list
    requireProject()->setCurrentMode(EditMode::Curve);
    guiState().setLastMouseX(50);
    guiState().setLastMouseY(50);
    addNode(*requireProject()); //with no curve selected it adds nothing
    if (curvesAndOutputObjects() != before)
    {
        invokeSlot("undoTimer");
        invokeSlot("undo");
    }
    QCOMPARE(curvesAndOutputObjects(), before);

    // An output object made after a delete is a step of its own: Undo removes it, the next Undo the delete
    deleteCurves({1});
    newCurveOutputObject({0});
    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), deleted);
    invokeSlot("undo");
    QCOMPARE(curvesAndOutputObjects(), before);

    // Output objects changed outside the history are kept when the delete is undone
    deleteCurves({1});
    const int objectsAfterDelete = requireProject()->outputObjectsCount();
    requireProject()->outputObjects().last()->name = QStringLiteral("Changed outside the history");
    invokeSlot("undo");
    QCOMPARE(requireProject()->curveCount(), 3);
    QStringList curveLines = curvesAndOutputObjects().filter(QRegularExpression(QStringLiteral("^Curve")));
    QCOMPARE(curveLines, before.filter(QRegularExpression(QStringLiteral("^Curve"))));
    QCOMPARE(requireProject()->outputObjectsCount(), objectsAfterDelete);
    QCOMPARE(requireProject()->outputObjects().last()->name, QStringLiteral("Changed outside the history"));
    DialogResponder::instance()->reset();
}

namespace
{
/// The curves as the state dump has them (every saved field and every point)
QStringList curveLines()
{
    return dumpProjectState(Harness::projectRoot()).filter(QRegularExpression(QStringLiteral("^Curves?[\\[.]")));
}

/// Double-clicks curve @p curve's row in the Curves panel at @p column, past the program's 100 ms double-click guard
void doubleClickCurve(int curve, int column)
{
    Harness::processEvents(150);
    QTreeWidget *tree = Harness::window()->curvesPanel->CurvesTreeWidget;
    emit tree->itemDoubleClicked(Harness::window()->curvesPanel->item(curve), column);
    Harness::processEvents();
}
}

void TestEditing::curvePropertyChangesAreUndoSteps_data()
{
    QTest::addColumn<QString>("change");
    QTest::newRow("shape") << QStringLiteral("shape");
    QTest::newRow("name") << QStringLiteral("name");
    QTest::newRow("colour") << QStringLiteral("colour");
    QTest::newRow("segment") << QStringLiteral("segment");
    QTest::newRow("move up") << QStringLiteral("move up");
    QTest::newRow("move down") << QStringLiteral("move down");
}

/**
 *
 * Changing a curve's settings in the Curves panel is an undo step: its shape
 * (open, closed, filled), name, colour, linked segment, and its place in the
 * list. Undo must put back every curve as it was (every saved field) and the
 * panel must show it; Redo makes the change again.
 *
 **/
void TestEditing::curvePropertyChangesAreUndoSteps()
{
    QFETCH(QString, change);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curve_property_") + QString(change).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    invokeSlot("on_SegmentAdd_pressed");
    for (int i = 0; i < 3; i++) invokeSlot("on_Curve_Add_pressed");
    drawNodes(1, {QPoint(30, 30), QPoint(60, 32), QPoint(50, 60)});
    invokeSlot("undoTimer");
    const QStringList before = curveLines();

    if (change == QStringLiteral("shape"))
    {
        doubleClickCurve(1, 2);
    }
    else if (change == QStringLiteral("name"))
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setTextValue(QStringLiteral("Renamed"));
            dialog->accept();
            return true;
        });
        doubleClickCurve(1, 0);
    }
    else if (change == QStringLiteral("colour"))
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QColorDialog *dialog = qobject_cast<QColorDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setCurrentColor(QColor(10, 20, 30));
            dialog->accept();
            return true;
        });
        doubleClickCurve(1, 1);
    }
    else if (change == QStringLiteral("segment"))
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            SelectSegmentDialog *dialog = qobject_cast<SelectSegmentDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->comboBox->setCurrentIndex(dialog->comboBox->count() - 1);
            dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
            return true;
        });
        doubleClickCurve(1, 3);
    }
    else
    {
        selectOnly(requireProject()->curves(), {1});
        invokeSlot(change == QStringLiteral("move up") ? "on_CurveMoveUp_pressed" : "on_CurveMoveDown_pressed");
    }
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    const QStringList after = curveLines();
    QVERIFY2(after != before, "the change changed no curve");
    // invokeSlot() would reset the curve colours to the test's fixed ones: press Undo and Redo directly
    auto press = [](const char *slot)
    {
        Harness::invokeWindowSlot(slot);
        Harness::processEvents();
    };
    press("undo");
    QCOMPARE(curveLines(), before);
    for (const Curve *curve : requireProject()->curves()) QCOMPARE(Harness::window()->curvesPanel->itemFor(curve)->text(0), curve->name); //the panel shows it
    press("redo");
    QCOMPARE(curveLines(), after);
    press("undo");
    QCOMPARE(curveLines(), before);
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

namespace
{
/// The output objects as the state dump has them (every saved field)
QStringList outputObjectLines()
{
    return dumpProjectState(Harness::projectRoot()).filter(QRegularExpression(QStringLiteral("^OutputObjects?[\\[.]")));
}

/// Double-clicks output object @p object's row in the Output panel at @p column, past the program's 100 ms double-click guard
void doubleClickOutputObject(int object, int column)
{
    Harness::processEvents(150);
    QTreeWidget *tree = Harness::window()->outputObjectsPanel->OutputObjectsTreeWidget;
    emit tree->itemDoubleClicked(Harness::window()->outputObjectsPanel->item(object), column);
    Harness::processEvents();
}

/// Answers the next input dialog with @p text (a text or a list item) or, if @p number is not negative, with that number
void answerInputDialog(const QString &text, int number = -1)
{
    DialogResponder::instance()->pushHandler([text, number](QWidget *widget) -> bool
    {
        QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
        if (dialog == nullptr) return false;
        if (number >= 0) dialog->setIntValue(number);
        else dialog->setTextValue(text);
        dialog->accept();
        return true;
    });
}
}

void TestEditing::outputObjectCommandsAreUndoSteps_data()
{
    QTest::addColumn<QString>("command");
    for (const char *command : {"new", "group", "delete", "move up", "move down", "ungroup", "move to group",
                                "rename", "recolour", "key", "resample", "show", "merge"
                               })
    {
        QTest::newRow(command) << QString::fromLatin1(command);
    }
}

/**
 *
 * Every command of the Output panel is an undo step: new object, new group,
 * delete, move up and down, ungroup, move to a group, and the settings set by
 * double-clicking a row (name, colour, key, resample, show, merge). Undo must
 * put back every output object as it was (every saved field), Redo make the
 * change again. Objects: A (mask 1) and B (mask 2) in group G, C (mask 0,
 * segment 1) on its own.
 *
 **/
void TestEditing::outputObjectCommandsAreUndoSteps()
{
    QFETCH(QString, command);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_output_undo_") + QString(command).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    const int nextKey = Harness::window()->outputObjectsPanel->NextKey->currentIndex();
    const auto restoreControls = qScopeGuard([nextKey]
    {
        Harness::window()->outputObjectsPanel->NextKey->setCurrentIndex(nextKey);
    });
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    const int first = requireProject()->outputObjectsCount();
    auto newObject = [](const QList<int> &masks, const QList<int> &segments)
    {
        selectOnly(requireProject()->curves(), {});
        selectOnly(requireProject()->maskSettings(), masks);
        selectOnly(requireProject()->segments(), segments);
        selectOnly(requireProject()->outputObjects(), {});
        invokeSlot("on_OutputObjectNew_clicked");
    };
    newObject({1}, {0});
    newObject({2}, {0});
    newObject({0}, {1});
    const int objectA = first;
    const int objectB = first + 1;
    const int objectC = first + 2;
    selectOnly(requireProject()->outputObjects(), {objectA, objectB});
    invokeSlot("on_OutputObjectGroup_clicked");
    const int groupG = first + 3;
    QCOMPARE(requireProject()->outputObjectsCount(), first + 4);
    QVERIFY(requireProject()->outputObjects()[groupG]->isGroup);
    QCOMPARE(requireProject()->outputObjects()[objectA]->parent, groupG);
    invokeSlot("undoTimer");
    const QStringList before = outputObjectLines();

    if (command == QStringLiteral("new")) newObject({2}, {1});
    else if (command == QStringLiteral("group"))
    {
        selectOnly(requireProject()->outputObjects(), {objectC});
        invokeSlot("on_OutputObjectGroup_clicked");
    }
    else if (command == QStringLiteral("delete"))
    {
        selectOnly(requireProject()->outputObjects(), {objectC});
        invokeSlot("on_OutputObjectDelete_clicked");
    }
    else if (command == QStringLiteral("move up"))
    {
        selectOnly(requireProject()->outputObjects(), {objectB});
        invokeSlot("on_OutputObjectUp_clicked");
    }
    else if (command == QStringLiteral("move down"))
    {
        selectOnly(requireProject()->outputObjects(), {objectA});
        invokeSlot("on_OutputObjectDown_clicked");
    }
    else if (command == QStringLiteral("ungroup"))
    {
        selectOnly(requireProject()->outputObjects(), {objectA});
        invokeSlot("on_actionUngroup_triggered");
    }
    else if (command == QStringLiteral("move to group"))
    {
        selectOnly(requireProject()->outputObjects(), {objectC});
        invokeSlot("on_actionMove_item_to_Group_triggered");
        selectOnly(requireProject()->outputObjects(), {groupG}); //the group to move it to
    }
    else if (command == QStringLiteral("rename"))
    {
        answerInputDialog(QStringLiteral("Renamed"));
        doubleClickOutputObject(objectC, 0);
    }
    else if (command == QStringLiteral("recolour"))
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QColorDialog *dialog = qobject_cast<QColorDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setCurrentColor(QColor(10, 20, 30));
            dialog->accept();
            return true;
        });
        doubleClickOutputObject(objectC, 1);
    }
    else if (command == QStringLiteral("key"))
    {
        answerInputDialog(QStringLiteral("Z"));
        doubleClickOutputObject(objectC, 2);
    }
    else if (command == QStringLiteral("resample"))
    {
        answerInputDialog(QString(), 50);
        doubleClickOutputObject(objectC, 3);
    }
    else if (command == QStringLiteral("show")) doubleClickOutputObject(objectC, 4);
    else if (command == QStringLiteral("merge")) doubleClickOutputObject(groupG, 5);
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    const QStringList after = outputObjectLines();
    QVERIFY2(after != before, "the command changed no output object");

    invokeSlot("undo");
    QCOMPARE(outputObjectLines(), before);
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++) //the panel shows it
    {
        QCOMPARE(Harness::window()->outputObjectsPanel->item(i)->text(0), requireProject()->outputObjects()[i]->name);
    }
    invokeSlot("redo");
    QCOMPARE(outputObjectLines(), after);
    invokeSlot("undo");
    QCOMPARE(outputObjectLines(), before);
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

namespace
{
/// The output settings as the state dump has them
QStringList outputSettingLines()
{
    return dumpProjectState(Harness::projectRoot()).filter(QRegularExpression(
                QStringLiteral("^(PixPerMM|SlicePerMM|SkewDown|SkewLeft|FirstOutputFile|LastOutputFile|OutputMirroring|PixSens|XYDownsample|ZDownsample) ")));
}

/// The values the Output panel's settings controls show
QStringList outputSettingControls()
{
    MainWindow *window = Harness::window();
    QStringList values;
    for (const QDoubleSpinBox *box : {window->outputSettingsPanel->Slices_Per_MM, window->outputSettingsPanel->Pixels_Per_MM, window->outputSettingsPanel->Edge_Down_MM, window->outputSettingsPanel->Edge_Left_MM}) values << QString::number(box->value());
    for (const QSpinBox *box : {window->outputSettingsPanel->FirstFile, window->outputSettingsPanel->LastFile, window->outputSettingsPanel->DownsampleXY, window->outputSettingsPanel->DownsampleZ, window->outputSettingsPanel->PixelSensitivity}) values << QString::number(box->value());
    values << QString::number(window->outputSettingsPanel->CheckMirror->isChecked());
    return values;
}

/// Undo steps stored so far
int undoStepCount()
{
    return static_cast<int>(requireProject()->undoHistory().undoSteps().count());
}
}

namespace
{
/// Every generation setting the undo history keeps (not machine learning's), as text
QStringList generationSettingLines()
{
    QStringList lines;
    const QList<Segment *> segments = requireProject()->segments();
    for (int i = 0; i < segments.count(); i++)
    {
        const Segment *segment = segments.at(i);
        lines << QStringLiteral("Segment[%1] linear %2 %3 %4 global %5 invert %6 range %7-%8").arg(i).arg(segment->linPercent[0]).arg(segment->linPercent[1])
              .arg(segment->linPercent[2]).arg(segment->linGlobal).arg(segment->linInvert).arg(segment->rangeBase).arg(segment->rangeTop);
    }
    const ProjectGenerationSettings generation = requireProject()->generationSettings();
    lines << QStringLiteral("LCE %1 %2 %3").arg(generation.lceBoost).arg(generation.lceRadius).arg(generation.lceAdjust);
    lines << QStringLiteral("Range hard fill %1 selected only %2 hidden masks locked %3").arg(generation.rangeHardFill).arg(generation.rangeSelectedOnly)
          .arg(generation.hiddenMasksLocked);
    lines << QStringLiteral("Gradient %1 %2 %3 %4 %5").arg(generation.gradientDensity).arg(generation.gradientMinDist).arg(generation.gradientMaxDist)
          .arg(generation.gradientMinDistValue).arg(generation.gradientMaxDistValue);
    lines << QStringLiteral("Radial %1 %2 %3 %4").arg(generation.radialCentreX).arg(generation.radialCentreY).arg(generation.radialRadius)
          .arg(generation.radialAdjust);
    return lines;
}

/// The values the generation controls show
QStringList generationSettingControls()
{
    MainWindow *window = Harness::window();
    QStringList values;
    for (const QSpinBox *box : {window->generationPanel->LinearRedSpinBox, window->generationPanel->LinearGreenSpinBox, window->generationPanel->LinearBlueSpinBox, window->generationPanel->LinearGlobalSpinBox,
                                window->generationPanel->SpinBoxRangeBase, window->generationPanel->SpinBoxRangeTop, window->generationPanel->BoostSpinBox, window->generationPanel->BoostRadiusSpinBox, window->generationPanel->BoostAdjustSpinBox,
                                window->generationPanel->spinGradientsPointDensity, window->generationPanel->spinGradientsDistMin, window->generationPanel->spinGradientsDistMax, window->generationPanel->spinGradientsDistMinEffect,
                                window->generationPanel->spinGradientsDistMaxEffect, window->generationPanel->CentreX, window->generationPanel->CentreY,
                                window->generationPanel->HardeningRadiusSpinBox, window->generationPanel->AdjustRadialSpinBox
                               })
    {
        values << QString::number(box->value());
    }
    values << QString::number(window->generationPanel->GenInvert->isChecked()) << QString::number(window->generationPanel->CheckBoxRangeHardFill->isChecked())
           << QString::number(window->generationPanel->CheckBoxRangeSelectedOnly->isChecked()) << QString::number(window->actionHidden_masks_locked_for_generation->isChecked());
    return values;
}

/// Sets @p box to three values in a row (a held arrow), away from the end of its range
void runSpinBox(QSpinBox *box)
{
    const int direction = box->value() + 3 <= box->maximum() ? 1 : -1;
    const int start = box->value();
    for (int i = 1; i <= 3; i++)
    {
        box->setValue(start + direction * i);
        Harness::processEvents();
    }
}

/// Selects only the current slice in the slice list, so generation changes that slice alone
void selectOnlyCurrentSlice()
{
    QListWidget *list = Harness::window()->SliceSelectorList;
    list->clearSelection();
    list->item(requireProject()->currentFile())->setSelected(true);
}
}

void TestEditing::generationSettingsAreUndoSteps_data()
{
    QTest::addColumn<QString>("setting");
    for (const char *setting : {"linear red", "linear green", "linear blue", "linear global", "invert", "range base", "range top", "lce boost", "lce radius",
                                "lce adjust", "range hard fill", "range selected only", "hidden masks locked", "gradient density", "gradient min distance",
                                "gradient max distance", "gradient min value", "gradient max value", "radial centre x", "radial centre y", "radial radius",
                                "radial adjust", "radial set centre"
                               })
    {
        QTest::newRow(setting) << QString::fromLatin1(setting);
    }
}

/**
 *
 * Changing a generation setting (not machine learning's) is an undo step, and
 * a run of changes to one setting is one step. Undo puts back the setting and
 * its control, Redo the last value. Generate auto is off: no pixels change.
 *
 **/
void TestEditing::generationSettingsAreUndoSteps()
{
    QFETCH(QString, setting);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generation_undo_") + QString(setting).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    invokeSlot("undoTimer");
    const QStringList before = generationSettingLines();
    const QStringList controlsBefore = generationSettingControls();
    const QString pixelsBefore = Harness::currentSliceFingerprint();
    const int stepsBefore = undoStepCount();
    auto toggle = [](QAbstractButton *box)
    {
        box->setChecked(!box->isChecked());
        Harness::processEvents();
    };

    if (setting == QStringLiteral("linear red")) runSpinBox(window->generationPanel->LinearRedSpinBox);
    else if (setting == QStringLiteral("linear green")) runSpinBox(window->generationPanel->LinearGreenSpinBox);
    else if (setting == QStringLiteral("linear blue")) runSpinBox(window->generationPanel->LinearBlueSpinBox);
    else if (setting == QStringLiteral("linear global")) runSpinBox(window->generationPanel->LinearGlobalSpinBox);
    else if (setting == QStringLiteral("invert")) toggle(window->generationPanel->GenInvert);
    else if (setting == QStringLiteral("range base")) runSpinBox(window->generationPanel->SpinBoxRangeBase);
    else if (setting == QStringLiteral("range top"))
    {
        const int start = window->generationPanel->SpinBoxRangeTop->value();
        for (int i = 1; i <= 3; i++) window->generationPanel->SpinBoxRangeTop->setValue(start - i);
        Harness::processEvents();
    }
    else if (setting == QStringLiteral("lce boost")) runSpinBox(window->generationPanel->BoostSpinBox);
    else if (setting == QStringLiteral("lce radius")) runSpinBox(window->generationPanel->BoostRadiusSpinBox);
    else if (setting == QStringLiteral("lce adjust")) runSpinBox(window->generationPanel->BoostAdjustSpinBox);
    else if (setting == QStringLiteral("range hard fill")) toggle(window->generationPanel->CheckBoxRangeHardFill);
    else if (setting == QStringLiteral("range selected only")) toggle(window->generationPanel->CheckBoxRangeSelectedOnly);
    else if (setting == QStringLiteral("hidden masks locked"))
    {
        window->actionHidden_masks_locked_for_generation->trigger();
        Harness::processEvents();
    }
    else if (setting == QStringLiteral("gradient density")) runSpinBox(window->generationPanel->spinGradientsPointDensity);
    else if (setting == QStringLiteral("gradient min distance")) runSpinBox(window->generationPanel->spinGradientsDistMin);
    else if (setting == QStringLiteral("gradient max distance")) runSpinBox(window->generationPanel->spinGradientsDistMax);
    else if (setting == QStringLiteral("gradient min value")) runSpinBox(window->generationPanel->spinGradientsDistMinEffect);
    else if (setting == QStringLiteral("gradient max value")) runSpinBox(window->generationPanel->spinGradientsDistMaxEffect);
    else if (setting == QStringLiteral("radial centre x")) runSpinBox(window->generationPanel->CentreX);
    else if (setting == QStringLiteral("radial centre y")) runSpinBox(window->generationPanel->CentreY);
    else if (setting == QStringLiteral("radial radius")) runSpinBox(window->generationPanel->HardeningRadiusSpinBox);
    else if (setting == QStringLiteral("radial adjust")) runSpinBox(window->generationPanel->AdjustRadialSpinBox);
    else if (setting == QStringLiteral("radial set centre")) invokeSlot("on_SetCentre_clicked"); //sets x and y: one step
    invokeSlot("undoTimer");
    const QStringList after = generationSettingLines();
    const QStringList controlsAfter = generationSettingControls();
    QVERIFY2(after != before, "the change changed no setting");
    QCOMPARE(undoStepCount(), stepsBefore + 1);
    QCOMPARE(Harness::currentSliceFingerprint(), pixelsBefore);

    invokeSlot("undo");
    QCOMPARE(generationSettingLines(), before);
    QCOMPARE(generationSettingControls(), controlsBefore);
    QCOMPARE(undoStepCount(), stepsBefore); //putting the controls back stored no step
    invokeSlot("redo");
    QCOMPARE(generationSettingLines(), after);
    QCOMPARE(generationSettingControls(), controlsAfter);
    invokeSlot("undo");
    QCOMPARE(generationSettingLines(), before);
    QCOMPARE(Harness::currentSliceFingerprint(), pixelsBefore);
}

void TestEditing::generationSlidersFollowTheirSpinBoxes_data()
{
    QTest::addColumn<QString>("slider");
    QTest::addColumn<QString>("spinBox");
    const char *pairs[][2] = {{"LinearGlobalSlider", "LinearGlobalSpinBox"}, {"SliderBoost", "BoostSpinBox"}, {"SliderBoostRadius", "BoostRadiusSpinBox"},
        {"SliderBoostAdjust", "BoostAdjustSpinBox"}, {"SliderHardeningRadius", "HardeningRadiusSpinBox"}, {"SliderBoostAdjust_2", "AdjustRadialSpinBox"},
        {"SliderBoost_4", "spinGradientsDistMinEffect"}, {"SliderBoost_5", "spinGradientsDistMaxEffect"}, {"SliderBoost_6", "spinGradientsDistMin"},
        {"SliderBoost_7", "spinGradientsDistMax"}, {"SliderBoost_8", "spinGradientsPointDensity"}
    };
    for (const auto &pair : pairs)
    {
        QTest::newRow(pair[0]) << QString::fromLatin1(pair[0]) << QString::fromLatin1(pair[1]);
    }
}

/**
 *
 * Each slider of the Generate panel and its spin box show one value: dragging
 * the slider sets the spin box, and typing in the spin box moves the slider.
 * The forms connect them (generationpanel.ui).
 *
 **/
void TestEditing::generationSlidersFollowTheirSpinBoxes()
{
    QFETCH(QString, slider);
    QFETCH(QString, spinBox);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generation_sliders_") + slider, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    QSlider *sliderWidget = window->generationPanel->findChild<QSlider *>(slider);
    QSpinBox *spinBoxWidget = window->generationPanel->findChild<QSpinBox *>(spinBox);
    QVERIFY(sliderWidget);
    QVERIFY(spinBoxWidget);
    const int lowest = qMax(sliderWidget->minimum(), spinBoxWidget->minimum());
    const int highest = qMin(sliderWidget->maximum(), spinBoxWidget->maximum());
    QVERIFY(highest - lowest >= 2);

    int dragged = lowest + (highest - lowest) / 3;
    while (dragged == spinBoxWidget->value() || dragged == sliderWidget->value()) //a drag to where the slider is moves nothing
    {
        dragged++;
    }
    sliderWidget->setSliderDown(true); //a drag: sliderMoved as well as valueChanged
    sliderWidget->setSliderPosition(dragged);
    sliderWidget->setSliderDown(false);
    Harness::processEvents();
    QCOMPARE(spinBoxWidget->value(), dragged);

    int typed = lowest + 2 * (highest - lowest) / 3;
    if (typed == dragged)
    {
        typed++;
    }
    spinBoxWidget->setValue(typed);
    Harness::processEvents();
    QCOMPARE(sliderWidget->value(), typed);
}

void TestEditing::generationSlidersFollowUndoAndRedo_data()
{
    generationSlidersFollowTheirSpinBoxes_data();
}

/**
 *
 * Undo and Redo of a generation setting set its spin box with signals blocked
 * (they must not make a step or generate); its slider shows the value too.
 *
 **/
void TestEditing::generationSlidersFollowUndoAndRedo()
{
    QFETCH(QString, slider);
    QFETCH(QString, spinBox);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generation_sliders_undo_") + slider, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    QSlider *sliderWidget = window->generationPanel->findChild<QSlider *>(slider);
    QSpinBox *spinBoxWidget = window->generationPanel->findChild<QSpinBox *>(spinBox);
    QVERIFY(sliderWidget);
    QVERIFY(spinBoxWidget);
    invokeSlot("undoTimer");
    const int before = spinBoxWidget->value();
    const int changed = before + 2 <= qMin(sliderWidget->maximum(), spinBoxWidget->maximum()) ? before + 2 : before - 2;
    spinBoxWidget->setValue(changed);
    Harness::processEvents();
    QCOMPARE(sliderWidget->value(), changed);
    invokeSlot("undoTimer");

    invokeSlot("undo");
    QCOMPARE(spinBoxWidget->value(), before);
    QCOMPARE(sliderWidget->value(), before);
    invokeSlot("redo");
    QCOMPARE(spinBoxWidget->value(), changed);
    QCOMPARE(sliderWidget->value(), changed);
}

/**
 *
 * With Generate auto on, a linear setting change regenerates the current
 * slice. The step keeps the setting and the slice's grey change together, and
 * a run of changes is still one step: Undo puts back the setting and the grey
 * as they were before the run, Redo as after it. Choosing another segment
 * (which fills in the controls) makes no step.
 *
 **/
void TestEditing::generationSettingsAutoGenerateKeepsTheSliceInTheStep()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generation_undo_auto"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    invokeSlot("on_SegmentAdd_pressed");
    requireProject()->segments()[1]->linPercent[0] = 20; //differs from segment 0, so choosing it changes the controls
    window->generationPanel->tabWidget->setCurrentIndex(0);
    selectOnlyCurrentSlice();
    window->generationPanel->GenerateAuto->setChecked(true);
    auto cleanup = qScopeGuard([window]()
    {
        window->generationPanel->GenerateAuto->setChecked(false);
    });
    Harness::processEvents();
    invokeSlot("undoTimer");
    const QStringList before = generationSettingLines();
    const QString pixelsBefore = Harness::currentSliceFingerprint();
    const int stepsBefore = undoStepCount();

    runSpinBox(window->generationPanel->LinearRedSpinBox);
    invokeSlot("undoTimer");
    const QStringList after = generationSettingLines();
    const QString pixelsAfter = Harness::currentSliceFingerprint();
    QVERIFY2(pixelsAfter != pixelsBefore, "Generate auto changed nothing");
    QCOMPARE(undoStepCount(), stepsBefore + 1);

    invokeSlot("undo");
    QCOMPARE(generationSettingLines(), before);
    QCOMPARE(Harness::currentSliceFingerprint(), pixelsBefore);
    invokeSlot("redo");
    QCOMPARE(generationSettingLines(), after);
    QCOMPARE(Harness::currentSliceFingerprint(), pixelsAfter);

    // Choosing segment 1 sets the controls to its values: no step
    const int stepsBeforeChoosing = undoStepCount();
    window->generationPanel->GenerateAuto->setChecked(false);
    requireProject()->setCurrentSegment(1);
    window->setUpGenerationToolbox(1);
    Harness::processEvents();
    invokeSlot("undoTimer");
    QCOMPARE(window->generationPanel->LinearRedSpinBox->value(), 20);
    QCOMPARE(undoStepCount(), stepsBeforeChoosing);
    QCOMPARE(generationSettingLines(), after);
}

/**
 *
 * Dragging a range line in the range histogram is one step, however many
 * moves it takes; so is Distribute over range, which sets several segments.
 *
 **/
void TestEditing::generationSettingsRangeDragAndDistributeAreOneStep()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generation_undo_range"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    invokeSlot("on_SegmentAdd_pressed");
    window->generationPanel->tabWidget->setCurrentIndex(2);
    Harness::processEvents();
    invokeSlot("undoTimer");
    const QStringList before = generationSettingLines();
    const int stepsBefore = undoStepCount();
    const Segment *segment = requireProject()->segments()[requireProject()->currentSegment()];
    const int top = segment->rangeTop;

    QGraphicsScene *scene = guiState().rangeScene();
    auto send = [scene](QEvent::Type type, int x, Qt::MouseButton button)
    {
        QGraphicsSceneMouseEvent event(type);
        event.setScenePos(QPointF(x, 100));
        event.setButton(type == QEvent::GraphicsSceneMouseMove ? Qt::NoButton : button);
        event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(button));
        QApplication::sendEvent(scene, &event);
        Harness::processEvents();
    };
    send(QEvent::GraphicsSceneMousePress, top, Qt::LeftButton);
    for (int x = top - 5; x >= top - 30; x -= 5) send(QEvent::GraphicsSceneMouseMove, x, Qt::LeftButton);
    send(QEvent::GraphicsSceneMouseRelease, top - 30, Qt::LeftButton);
    invokeSlot("undoTimer");
    const QStringList afterDrag = generationSettingLines();
    QVERIFY2(afterDrag != before, "the drag moved no range line");
    QCOMPARE(undoStepCount(), stepsBefore + 1);

    // Distribute over range on both segments
    for (int i = 0; i < requireProject()->segmentCount(); i++) Harness::window()->segmentsPanel->item(i)->setSelected(true);
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QDialog *dialog = qobject_cast<QDialog *>(widget);
        if (dialog == nullptr || !widget->inherits("DistributeSegmentsDialog")) return false;
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        return true;
    });
    invokeSlot("on_actionDistribute_over_range_triggered");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    invokeSlot("undoTimer");
    const QStringList afterDistribute = generationSettingLines();
    QVERIFY2(afterDistribute != afterDrag, "Distribute changed nothing");
    QCOMPARE(undoStepCount(), stepsBefore + 2);

    invokeSlot("undo");
    QCOMPARE(generationSettingLines(), afterDrag);
    invokeSlot("undo");
    QCOMPARE(generationSettingLines(), before);
    invokeSlot("redo");
    invokeSlot("redo");
    QCOMPARE(generationSettingLines(), afterDistribute);
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

void TestEditing::outputSettingsAreUndoSteps_data()
{
    QTest::addColumn<QString>("setting");
    for (const char *setting : {"slices per mm", "pixels per mm", "edge down", "edge left", "mirror", "first slice", "last slice",
                                "first past last", "xy downsample", "z downsample", "pixel sensitivity"
                               })
    {
        QTest::newRow(setting) << QString::fromLatin1(setting);
    }
}

/**
 *
 * Changing an output setting is an undo step, and a run of changes to the
 * same setting (a drag, a held arrow: here three values) is one step. Undo
 * puts back the values and the controls, Redo the last value. Moving the
 * first output slice past the last moves the last too: still one step.
 *
 **/
void TestEditing::outputSettingsAreUndoSteps()
{
    QFETCH(QString, setting);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_settings_undo_") + QString(setting).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    invokeSlot("undoTimer");
    const QStringList before = outputSettingLines();
    const QStringList controlsBefore = outputSettingControls();
    const int stepsBefore = undoStepCount();

    auto run = [](auto *box, const QList<double> &values)
    {
        for (double value : values)
        {
            box->setValue(value);
            Harness::processEvents();
        }
    };
    if (setting == QStringLiteral("slices per mm")) run(window->outputSettingsPanel->Slices_Per_MM, {2, 3, 4});
    else if (setting == QStringLiteral("pixels per mm")) run(window->outputSettingsPanel->Pixels_Per_MM, {2, 3, 4});
    else if (setting == QStringLiteral("edge down")) run(window->outputSettingsPanel->Edge_Down_MM, {1, 2, 3});
    else if (setting == QStringLiteral("edge left")) run(window->outputSettingsPanel->Edge_Left_MM, {1, 2, 3});
    else if (setting == QStringLiteral("mirror"))
    {
        window->outputSettingsPanel->CheckMirror->setChecked(!window->outputSettingsPanel->CheckMirror->isChecked());
        Harness::processEvents();
    }
    else if (setting == QStringLiteral("first slice")) run(window->outputSettingsPanel->FirstFile, {2, 3, 4});
    else if (setting == QStringLiteral("last slice")) run(window->outputSettingsPanel->LastFile, {9, 8, 7});
    else if (setting == QStringLiteral("first past last"))
    {
        run(window->outputSettingsPanel->LastFile, {5});
        invokeSlot("undoTimer");
        const int stepsAfterLast = undoStepCount();
        run(window->outputSettingsPanel->FirstFile, {8}); //moves the last slice to 8 too
        QCOMPARE(window->outputSettingsPanel->LastFile->value(), 8);
        QCOMPARE(undoStepCount(), stepsAfterLast + 1);
        invokeSlot("undo");
        QCOMPARE(window->outputSettingsPanel->FirstFile->value(), 1);
        QCOMPARE(window->outputSettingsPanel->LastFile->value(), 5);
        invokeSlot("undo");
        QCOMPARE(outputSettingLines(), before);
        QCOMPARE(outputSettingControls(), controlsBefore);
        return;
    }
    else if (setting == QStringLiteral("xy downsample")) run(window->outputSettingsPanel->DownsampleXY, {2, 3, 4});
    else if (setting == QStringLiteral("z downsample")) run(window->outputSettingsPanel->DownsampleZ, {2, 3, 4});
    else if (setting == QStringLiteral("pixel sensitivity")) run(window->outputSettingsPanel->PixelSensitivity, {2, 3, 4});
    invokeSlot("undoTimer");
    const QStringList after = outputSettingLines();
    const QStringList controlsAfter = outputSettingControls();
    QVERIFY2(after != before, "the change changed no setting");
    QCOMPARE(undoStepCount(), stepsBefore + 1);

    invokeSlot("undo");
    QCOMPARE(outputSettingLines(), before);
    QCOMPARE(outputSettingControls(), controlsBefore);
    QCOMPARE(undoStepCount(), stepsBefore); //putting the controls back stored no step
    invokeSlot("redo");
    QCOMPARE(outputSettingLines(), after);
    QCOMPARE(outputSettingControls(), controlsAfter);
    invokeSlot("undo");
    QCOMPARE(outputSettingLines(), before);
}

/**
 *
 * Only a run of changes to one setting merges: changing another setting, or
 * any other edit in between, starts a new step; so does a change after Undo,
 * or after Undo and Redo.
 *
 **/
void TestEditing::outputSettingsStepsMergeOnlyRunsOfOneSetting()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_settings_runs"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    invokeSlot("undoTimer");
    const int stepsBefore = undoStepCount();
    const double slicesBefore = window->outputSettingsPanel->Slices_Per_MM->value();
    const double pixelsBefore = window->outputSettingsPanel->Pixels_Per_MM->value();
    window->outputSettingsPanel->Slices_Per_MM->setValue(2);
    window->outputSettingsPanel->Slices_Per_MM->setValue(3); //merges with the change to 2
    window->outputSettingsPanel->Pixels_Per_MM->setValue(5);
    window->outputSettingsPanel->Slices_Per_MM->setValue(4); //another setting came between: a new step
    QCOMPARE(undoStepCount(), stepsBefore + 3);
    invokeSlot("on_Curve_Add_pressed"); //a step
    window->outputSettingsPanel->Slices_Per_MM->setValue(6); //another edit came between: a new step
    QCOMPARE(undoStepCount(), stepsBefore + 5);
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 4.0);
    window->outputSettingsPanel->Slices_Per_MM->setValue(7); //after Undo: a new step, and the redo steps go
    QCOMPARE(undoStepCount(), stepsBefore + 5);
    QCOMPARE(requireProject()->undoHistory().redoSteps().count(), 0);
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 4.0);
    invokeSlot("undo"); //the curve
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 3.0);
    QCOMPARE(window->outputSettingsPanel->Pixels_Per_MM->value(), 5.0);
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Pixels_Per_MM->value(), pixelsBefore);
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 3.0);
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), slicesBefore);
    QCOMPARE(undoStepCount(), stepsBefore);

    // Undo and Redo end a run: a change after them is a step of its own
    window->outputSettingsPanel->Slices_Per_MM->setValue(9);
    QCOMPARE(undoStepCount(), stepsBefore + 1);
    invokeSlot("undo");
    invokeSlot("redo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 9.0);
    window->outputSettingsPanel->Slices_Per_MM->setValue(10);
    QCOMPARE(undoStepCount(), stepsBefore + 2);
    invokeSlot("undo");
    QCOMPARE(window->outputSettingsPanel->Slices_Per_MM->value(), 9.0);
}

/**
 *
 * "Move item to group" waits for the user to pick a group. Undo, Redo and a
 * new project end that wait: a group picked afterwards (or any selection in
 * the new project) must move nothing and ask nothing. Output objects start
 * with TempSelected false (the flag the wait reads).
 *
 **/
void TestEditing::moveToGroupModeEndsOnUndoAndNewProject()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_regroup_mode_undo"), &error), qPrintable(error));
    const int nextKey = Harness::window()->outputObjectsPanel->NextKey->currentIndex();
    const auto restoreControls = qScopeGuard([nextKey]
    {
        Harness::window()->outputObjectsPanel->NextKey->setCurrentIndex(nextKey); //window controls outlive the project: later tests expect it
    });
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    auto newObject = [](const QList<int> &masks)
    {
        selectOnly(requireProject()->curves(), {});
        selectOnly(requireProject()->maskSettings(), masks);
        selectOnly(requireProject()->segments(), {0});
        selectOnly(requireProject()->outputObjects(), {});
        invokeSlot("on_OutputObjectNew_clicked");
    };
    const int first = requireProject()->outputObjectsCount();
    newObject({1});
    newObject({2});
    newObject({0});
    for (const OutputObject *object : requireProject()->outputObjects()) QVERIFY(!object->tempSelected);
    selectOnly(requireProject()->outputObjects(), {first, first + 1});
    invokeSlot("on_OutputObjectGroup_clicked");
    const int objectC = first + 2;
    const int groupG = first + 3;
    QVERIFY(requireProject()->outputObjects()[groupG]->isGroup);
    invokeSlot("undoTimer");

    // Undo ends the wait
    selectOnly(requireProject()->outputObjects(), {objectC});
    invokeSlot("on_actionMove_item_to_Group_triggered");
    invokeSlot("on_Curve_Add_pressed"); //a step to undo
    invokeSlot("undo");
    selectOnly(requireProject()->outputObjects(), {groupG});
    QCOMPARE(requireProject()->outputObjects()[objectC]->parent, -1);

    // Redo ends it too
    selectOnly(requireProject()->outputObjects(), {objectC});
    invokeSlot("on_actionMove_item_to_Group_triggered");
    invokeSlot("redo");
    selectOnly(requireProject()->outputObjects(), {groupG});
    QCOMPARE(requireProject()->outputObjects()[objectC]->parent, -1);

    // A new project ends it
    selectOnly(requireProject()->outputObjects(), {objectC});
    invokeSlot("on_actionMove_item_to_Group_triggered");
    const int messagesBefore = DialogResponder::instance()->messages().count();
    QVERIFY2(freshProject(QStringLiteral("editing_regroup_mode_new"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    newObject({1});
    selectOnly(requireProject()->outputObjects(), {requireProject()->outputObjectsCount() - 1});
    const QStringList messages = DialogResponder::instance()->messages().mid(messagesBefore);
    QVERIFY2(messages.filter(QStringLiteral("Select a group to move")).isEmpty(), qPrintable(messages.join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

void TestEditing::maskAndSegmentChangesAreUndoSteps_data()
{
    QTest::addColumn<QString>("command");
    for (const char *command : {"mask show", "mask lock", "mask rename", "mask colour", "mask contrast", "mask lock selected", "mask unlock selected",
                                "mask hide selected", "mask show selected", "mask write off selected", "mask write on selected", "mask move up", "mask move down",
                                "segment lock", "segment activate", "segment rename", "segment colour", "segment lock selected", "segment unlock selected",
                                "segment deactivate selected", "segment activate selected", "segment move up", "segment move down"
                               })
    {
        QTest::newRow(command) << QString::fromLatin1(command);
    }
}

/**
 *
 * Changing a mask's or a segment's settings in their panels is an undo step:
 * show, lock, write, name, colour, contrast (masks), locked, activated, name,
 * colour (segments), by double-click or by the menu commands on the
 * selection, and moving one up or down the list. Undo must put back every
 * mask and segment field and the panel must show it; Redo makes the change
 * again.
 *
 **/
void TestEditing::maskAndSegmentChangesAreUndoSteps()
{
    QFETCH(QString, command);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_mask_segment_undo_") + QString(command).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    MainWindow *window = Harness::window();
    auto state = []()
    {
        return dumpProjectState(Harness::projectRoot()).filter(QRegularExpression(QStringLiteral("^(Mask|Segment)\\[")));
    };
    auto doubleClick = [](QTreeWidget *tree, QTreeWidgetItem *item, int column)
    {
        Harness::processEvents(150);
        emit tree->itemDoubleClicked(item, column);
        Harness::processEvents();
    };
    auto answerText = [](const QString &text)
    {
        DialogResponder::instance()->pushHandler([text](QWidget *widget) -> bool
        {
            QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setTextValue(text);
            dialog->accept();
            return true;
        });
    };
    auto answerColour = []()
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QColorDialog *dialog = qobject_cast<QColorDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setCurrentColor(QColor(10, 20, 30));
            dialog->accept();
            return true;
        });
    };
    // invokeSlot() would reset the colours to the test's fixed ones: commands and Undo/Redo are invoked directly
    auto press = [window](const char *slot)
    {
        Harness::invokeWindowSlot(slot);
        Harness::processEvents();
    };
    QTreeWidgetItem *mask = window->masksPanel->item(1);
    QTreeWidgetItem *segment = window->segmentsPanel->item(1);
    selectOnly(requireProject()->maskSettings(), {1});
    selectOnly(requireProject()->segments(), {1});
    // Rows that turn a flag on start with it off, and the reverse
    if (command == QStringLiteral("mask unlock selected")) requireProject()->maskSettings()[1]->lock = true;
    if (command == QStringLiteral("mask show selected")) requireProject()->maskSettings()[1]->show = false;
    if (command == QStringLiteral("mask write on selected")) requireProject()->maskSettings()[1]->write = false;
    if (command == QStringLiteral("segment unlock selected")) requireProject()->segments()[1]->locked = true;
    if (command == QStringLiteral("segment activate selected")) requireProject()->segments()[1]->activated = false;
    if (command == QStringLiteral("segment move down")) selectOnly(requireProject()->segments(), {0});
    invokeSlot("undoTimer");
    const QStringList before = state();

    if (command == QStringLiteral("mask show")) doubleClick(window->masksPanel->MasksTreeWidget, mask, 4);
    else if (command == QStringLiteral("mask lock")) doubleClick(window->masksPanel->MasksTreeWidget, mask, 5);
    else if (command == QStringLiteral("mask rename"))
    {
        answerText(QStringLiteral("Renamed"));
        doubleClick(window->masksPanel->MasksTreeWidget, mask, 1);
    }
    else if (command == QStringLiteral("mask colour"))
    {
        answerColour();
        doubleClick(window->masksPanel->MasksTreeWidget, mask, 3);
    }
    else if (command == QStringLiteral("mask contrast"))
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            ContrastDialog *dialog = qobject_cast<ContrastDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->ContrastSlider->setValue(dialog->ContrastSlider->value() == 1 ? 3 : 1);
            dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
            return true;
        });
        doubleClick(window->masksPanel->MasksTreeWidget, mask, 2);
    }
    else if (command == QStringLiteral("mask lock selected")) press("on_actionLock_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask unlock selected")) press("on_actionUnlock_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask hide selected")) press("on_actionUnShow_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask show selected")) press("on_actionShow_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask write off selected")) press("on_actionUnWrite_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask write on selected")) press("on_actionWrite_Selected_Masks_triggered");
    else if (command == QStringLiteral("mask move up")) press("on_MaskMoveUp_pressed");
    else if (command == QStringLiteral("mask move down")) press("on_MaskMoveDown_pressed");
    else if (command == QStringLiteral("segment lock")) doubleClick(window->segmentsPanel->SegmentsTreeWidget, segment, 4);
    else if (command == QStringLiteral("segment activate")) doubleClick(window->segmentsPanel->SegmentsTreeWidget, segment, 3);
    else if (command == QStringLiteral("segment rename"))
    {
        answerText(QStringLiteral("Renamed"));
        doubleClick(window->segmentsPanel->SegmentsTreeWidget, segment, 1);
    }
    else if (command == QStringLiteral("segment colour"))
    {
        answerColour();
        doubleClick(window->segmentsPanel->SegmentsTreeWidget, segment, 2);
    }
    else if (command == QStringLiteral("segment lock selected")) press("on_actionLock_selected_segments_triggered");
    else if (command == QStringLiteral("segment unlock selected")) press("on_actionUnlock_selected_segments_triggered");
    else if (command == QStringLiteral("segment deactivate selected")) press("on_actionDeactivate_selected_segments_triggered");
    else if (command == QStringLiteral("segment activate selected")) press("on_actionActivate_selected_segments_triggered");
    else if (command == QStringLiteral("segment move up")) press("on_SegmentMoveUp_pressed");
    else if (command == QStringLiteral("segment move down")) press("on_SegmentMoveDown_pressed");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    const QStringList after = state();
    QVERIFY2(after != before, "the command changed nothing");

    press("undo");
    QCOMPARE(state(), before);
    for (int i = 0; i < requireProject()->maskSettings().count(); i++) //the panels show it
    {
        if (window->masksPanel->item(i)) QCOMPARE(window->masksPanel->item(i)->text(1), requireProject()->maskSettings()[i]->name);
    }
    for (int i = 0; i < requireProject()->segmentCount(); i++)
    {
        if (window->segmentsPanel->item(i)) QCOMPARE(window->segmentsPanel->item(i)->text(1), requireProject()->segments()[i]->name);
    }
    press("redo");
    QCOMPARE(state(), after);
    press("undo");
    QCOMPARE(state(), before);
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * A new project must start with a zeroed stroke buffer. Leave a stroke
 * unfinished so the buffer holds marks, then start a project of the same size:
 * resizing alone would keep the old marks and spoil the first stroke.
 *
 **/
/**
 *
 * Main window interaction state. Rebuilding the mask and segment boxes keeps
 * the current choices (their change handlers are held off while the boxes
 * are refilled). Selecting one output object selects its parts in the other
 * lists without changing the working mask. Move to Group waits for a group
 * to be selected, then moves the object into it. Two presses on the same
 * curve column within half a second count as a double click.
 *
 **/
void TestEditing::listUpDownKeepsRepainting_data()
{
    QTest::addColumn<bool>("segmentsList");
    QTest::addColumn<bool>("up");
    QTest::addColumn<QList<int>>("selected");
    QTest::addColumn<bool>("moves");

    QTest::newRow("segments up, two selected") << true << true << QList<int> {1, 2} << false;
    QTest::newRow("segments up, top row") << true << true << QList<int> {0} << false;
    QTest::newRow("segments down, bottom row") << true << false << QList<int> {2} << false;
    QTest::newRow("segments up, moves") << true << true << QList<int> {1} << true;
    QTest::newRow("segments down, moves") << true << false << QList<int> {1} << true;
    QTest::newRow("masks up, two selected") << false << true << QList<int> {1, 2} << false;
    QTest::newRow("masks up, top row") << false << true << QList<int> {0} << false;
    QTest::newRow("masks down, bottom row") << false << false << QList<int> {2} << false;
    QTest::newRow("masks up, moves") << false << true << QList<int> {1} << true;
}

/**
 *
 * The Up and Down buttons of the Masks and Segments panels leave their list
 * repainting, whether the row moves or not (two rows selected, or the top
 * row moved up). Segments used to switch repainting off for good when
 * nothing moved, so the list no longer showed changes.
 *
 **/
void TestEditing::listUpDownKeepsRepainting()
{
    QFETCH(bool, segmentsList);
    QFETCH(bool, up);
    QFETCH(QList<int>, selected);
    QFETCH(bool, moves);

    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_updown_%1").arg(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('_'))
                          .remove(QLatin1Char(',')), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    invokeSlot(segmentsList ? "on_SegmentAdd_pressed" : "on_MaskAdd_pressed");
    invokeSlot(segmentsList ? "on_SegmentAdd_pressed" : "on_MaskAdd_pressed");

    QTreeWidget *tree = segmentsList ? static_cast<QTreeWidget *>(window->segmentsPanel->SegmentsTreeWidget)
                        : static_cast<QTreeWidget *>(window->masksPanel->MasksTreeWidget);
    QCOMPARE(tree->topLevelItemCount(), 3);
    if (segmentsList) selectOnly(requireProject()->segments(), selected);
    else selectOnly(requireProject()->maskSettings(), selected);
    QVERIFY(tree->updatesEnabled());

    auto listOrders = [segmentsList]()
    {
        QList<int> orders;
        if (segmentsList) for (const Segment *segment : requireProject()->segments()) orders << segment->listOrder;
        else for (int i = 0; i <= requireProject()->maxUsedMask(); i++) orders << requireProject()->maskSettings()[i]->listOrder;
        return orders;
    };
    const QList<int> before = listOrders();
    if (segmentsList) invokeSlot(up ? "on_SegmentMoveUp_pressed" : "on_SegmentMoveDown_pressed");
    else invokeSlot(up ? "on_MaskMoveUp_pressed" : "on_MaskMoveDown_pressed");

    QCOMPARE(listOrders() != before, moves);
    QVERIFY2(tree->updatesEnabled(), "the list no longer repaints");
}

/**
 *
 * The Main Toolbox: each brightness slider and its spin box follow each
 * other and set the brush setting; the contrast scroll bars push each other
 * (minimum above maximum raises the maximum, and the other way round) and set
 * the display settings; the transparency slider sets the transparency, and
 * the transparency toggle shows full and back; the mask and segment boxes
 * list the project's masks and segments (the right segment box first offers
 * "[Delete All]") and choosing in them sets the masks and segments in use.
 * Baseline before the Main Toolbox moves into a panel of its own.
 *
 **/
void TestEditing::mainToolboxControlsFollowEachOtherAndTheProject()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_main_toolbox"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");

    QStringList lines;
    auto boxItems = [](const QComboBox *box)
    {
        QStringList items;
        for (int i = 0; i < box->count(); i++)
        {
            items << QStringLiteral("%1=%2").arg(box->itemText(i)).arg(box->itemData(i).toInt());
        }
        return items.join(QStringLiteral(", "));
    };
    auto record = [&](const QString &label)
    {
        const ProjectBrushSettings brush = requireProject()->brushSettings();
        const ProjectDisplaySettings display = requireProject()->displaySettings();
        lines << QStringLiteral("%1: up %2/%3 -> %4, down %5/%6 -> %7, soft %8/%9 -> %10, contrast %11-%12 -> %13-%14, transparency %15 -> %16")
                 .arg(label)
                 .arg(window->mainToolboxPanel->verticalSlider->value()).arg(window->mainToolboxPanel->SpinUp->value()).arg(brush.brightenUp)
                 .arg(window->mainToolboxPanel->verticalSlider_2->value()).arg(window->mainToolboxPanel->SpinDown->value()).arg(brush.brightenDown)
                 .arg(window->mainToolboxPanel->verticalSlider_3->value()).arg(window->mainToolboxPanel->SpinSoft->value()).arg(brush.brightenSoft)
                 .arg(window->mainToolboxPanel->MinSlider->value()).arg(window->mainToolboxPanel->MaxSlider->value()).arg(display.contrastMin).arg(display.contrastMax)
                 .arg(window->mainToolboxPanel->TransSlider->value()).arg(display.transparency);
    };
    record(QStringLiteral("new project"));
    lines << QStringLiteral("mask boxes: ") + boxItems(window->mainToolboxPanel->MaskBoxLeft) + QStringLiteral(" | ") + boxItems(window->mainToolboxPanel->MaskBoxRight);
    lines << QStringLiteral("segment boxes: ") + boxItems(window->mainToolboxPanel->SegBoxLeft) + QStringLiteral(" | ") + boxItems(window->mainToolboxPanel->SegBoxRight);

    window->mainToolboxPanel->verticalSlider->setValue(33);
    window->mainToolboxPanel->SpinDown->setValue(21);
    window->mainToolboxPanel->verticalSlider_3->setValue(3);
    record(QStringLiteral("brightness set"));

    window->mainToolboxPanel->MaxSlider->setValue(50);
    window->mainToolboxPanel->MinSlider->setValue(100);
    record(QStringLiteral("minimum above maximum"));
    window->mainToolboxPanel->MaxSlider->setValue(40);
    record(QStringLiteral("maximum below minimum"));

    window->mainToolboxPanel->TransSlider->setValue(9);
    record(QStringLiteral("transparency 9"));
    invokeSlot("transToggled");
    record(QStringLiteral("toggled"));
    invokeSlot("transToggled");
    record(QStringLiteral("toggled back"));

    requireProject()->segments()[1]->linPercent[0] = 77; // to see the generation controls follow the left segment box
    window->mainToolboxPanel->MaskBoxRight->setCurrentIndex(window->mainToolboxPanel->MaskBoxRight->findData(1));
    window->mainToolboxPanel->SegBoxLeft->setCurrentIndex(window->mainToolboxPanel->SegBoxLeft->findData(1));
    window->mainToolboxPanel->SegBoxRight->setCurrentIndex(window->mainToolboxPanel->SegBoxRight->findData(-2));
    lines << QStringLiteral("boxes chosen: masks %1/%2, segments %3/%4, linear red shown %5")
             .arg(requireProject()->selectedMask()).arg(requireProject()->selectedRightMask())
             .arg(requireProject()->currentSegment()).arg(requireProject()->currentRightSegment())
             .arg(window->generationPanel->LinearRedSpinBox->value());

    VERIFY_GOLDEN(QStringLiteral("editing_main_toolbox"), lines);
}

void TestEditing::mainWindowInteractionState()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_interaction"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    // New output objects advance the key box, which File > New does not reset
    const int keyIndex = window->outputObjectsPanel->NextKey->currentIndex();
    auto restoreKey = qScopeGuard([window, keyIndex]
    {
        window->outputObjectsPanel->NextKey->setCurrentIndex(keyIndex);
    });
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");

    QStringList lines;
    auto record = [&](const QString &label)
    {
        lines << QStringLiteral("%1: masks %2/%3 (boxes %4/%5), segments %6/%7 (boxes %8/%9)")
                 .arg(label).arg(requireProject()->selectedMask()).arg(requireProject()->selectedRightMask())
                 .arg(window->mainToolboxPanel->MaskBoxLeft->currentData().toInt()).arg(window->mainToolboxPanel->MaskBoxRight->currentData().toInt())
                 .arg(requireProject()->currentSegment()).arg(requireProject()->currentRightSegment())
                 .arg(window->mainToolboxPanel->SegBoxLeft->currentData().toInt()).arg(window->mainToolboxPanel->SegBoxRight->currentData().toInt());
    };
    record(QStringLiteral("after adding"));

    requireProject()->setSelectedMask(2);
    requireProject()->setSelectedRightMask(1);
    requireProject()->setCurrentSegment(1);
    requireProject()->setCurrentRightSegment(2);
    window->setUpGUIFromSettings();
    Harness::stopBackgroundTimers();
    record(QStringLiteral("boxes rebuilt"));

    window->mainToolboxPanel->MaskBoxLeft->setCurrentIndex(window->mainToolboxPanel->MaskBoxLeft->findData(1));
    window->mainToolboxPanel->SegBoxRight->setCurrentIndex(window->mainToolboxPanel->SegBoxRight->findData(0));
    record(QStringLiteral("boxes changed"));

    // Output objects: A (mask 1, segment 0), then B (mask 2, segment 1) and
    // C (mask 1, segment 2) grouped
    const int objectsBefore = requireProject()->outputObjectsCount();
    const int parts[][2] = {{1, 0}, {2, 1}, {1, 2}};
    for (const auto &part : parts)
    {
        selectOnly(requireProject()->outputObjects(), {});
        selectOnly(requireProject()->maskSettings(), {part[0]});
        selectOnly(requireProject()->segments(), {part[1]});
        invokeSlot("on_OutputObjectNew_clicked");
    }
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 3);
    selectOnly(requireProject()->outputObjects(), {objectsBefore + 1, objectsBefore + 2});
    invokeSlot("on_OutputObjectGroup_clicked");
    const int group = requireProject()->outputObjectsCount() - 1;
    QVERIFY(requireProject()->outputObjects()[group]->isGroup);
    auto recordObjects = [&](const QString &label)
    {
        QStringList parents;
        for (int i = objectsBefore; i < requireProject()->outputObjectsCount(); i++)
        {
            parents << QString::number(requireProject()->outputObjects()[i]->parent);
        }
        QStringList selectedMasks;
        for (int i = 0; i <= requireProject()->maxUsedMask(); i++)
        {
            if (Harness::window()->masksPanel->item(i)->isSelected())
            {
                selectedMasks << QString::number(i);
            }
        }
        lines << QStringLiteral("%1: parents %2, selected masks %3, working mask %4, cursor %5")
                 .arg(label, parents.join(QLatin1Char(' ')), selectedMasks.join(QLatin1Char(' ')))
                 .arg(requireProject()->selectedMask()).arg(window->outputObjectsPanel->OutputObjectsTreeWidget->cursor().shape());
    };
    auto selectObject = [&](int index)
    {
        // One selection change, as a click gives
        window->outputObjectsPanel->OutputObjectsTreeWidget->setCurrentItem(Harness::window()->outputObjectsPanel->item(index), 0,
                                             QItemSelectionModel::ClearAndSelect);
        Harness::processEvents();
    };

    requireProject()->setSelectedMask(2);
    selectObject(objectsBefore);
    recordObjects(QStringLiteral("object A selected"));

    invokeSlot("on_actionMove_item_to_Group_triggered");
    recordObjects(QStringLiteral("move to group"));
    selectObject(group);
    recordObjects(QStringLiteral("group selected"));

    // Presses on the curve list's closed/filled column
    invokeSlot("on_Curve_Add_pressed");
    Curve *curve = requireProject()->curves()[0];
    QTreeWidgetItem *curveItem = Harness::window()->curvesPanel->itemFor(curve);
    QVERIFY(curveItem != nullptr);
    auto press = [&](int column, int waitMilliseconds, const QString &label)
    {
        QTest::qWait(waitMilliseconds);
        emit window->curvesPanel->CurvesTreeWidget->itemPressed(curveItem, column);
        lines << QStringLiteral("%1: closed %2, filled %3").arg(label).arg(curve->closed).arg(curve->filled);
    };
    press(2, 150, QStringLiteral("first press"));
    press(2, 150, QStringLiteral("second press"));
    press(1, 150, QStringLiteral("other column"));
    press(2, 150, QStringLiteral("back to the column"));
    press(2, 700, QStringLiteral("late press"));
    press(2, 150, QStringLiteral("quick press"));

    VERIFY_GOLDEN(QStringLiteral("editing_interaction"), lines);
}

void TestEditing::newProjectClearsStrokeBuffer()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_stroke_buffer"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    guiState().brush().brighten(20, 20, 0, 40); // stroke left open: the buffer now has marks
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        QVERIFY(requireProject()->dirtyPixels().count('\0') < requireProject()->dirtyPixels().size());
    }

    // A different name: File > New saves the open project first, so reusing its
    // name would recreate its .spe and the new project would be refused.
    QVERIFY2(freshProject(QStringLiteral("editing_stroke_buffer_next"), &error), qPrintable(error));
    PixelBuffersLocker pixelsLocker(*requireProject());
    QCOMPARE(requireProject()->dirtyPixels().size(), requireProject()->geometry().fwidth * requireProject()->geometry().fheight);
    QCOMPARE(requireProject()->dirtyPixels().count('\0'), requireProject()->dirtyPixels().size());
}

void TestEditing::addMaskAndSegment()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_add"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    QCOMPARE(requireProject()->maskSettings().count(), 3);
    QCOMPARE(requireProject()->segmentCount(), 3);

    VERIFY_GOLDEN(QStringLiteral("editing_add_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("editing_add_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * requireProject()->curves() built with the editor's own node insertion (addNode, as a click in
 * curve mode does) on several slices: their points must survive save/reopen,
 * and Create mask from curve must fill the same pixels every time.
 *
 **/
void TestEditing::curvesRoundTripAndMaskFromCurve()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_curves"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    requireProject()->setSelectedCurve(0);
    requireProject()->setCurrentMode(EditMode::Curve);

    const int slices[] = {0, 3, 6};
    for (int slice : slices)
    {
        Harness::gotoSlice(slice);
        const int points[][2] = {{20, 20}, {70, 22}, {72, 60}, {45, 66}, {18, 55}};
        for (const auto &point : points)
        {
            guiState().setLastMouseX(point[0] + slice);
            guiState().setLastMouseY(point[1]);
            addNode(*requireProject());
        }
    }
    requireProject()->curves()[0]->closed = true;
    requireProject()->curves()[0]->filled = true;
    requireProject()->setCurvesDirty(true);

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    const QStringList saved = dumpPersistentSettings(Harness::projectRoot());
    VERIFY_GOLDEN(QStringLiteral("editing_curves_state"), dumpProjectState(Harness::projectRoot()));

    DatasetSpec other;
    other.name = QStringLiteral("editing_curves_other");
    other.slices = 3;
    other.seed = 7;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    const QStringList reopened = dumpPersistentSettings(Harness::projectRoot());
    QCOMPARE(reopened.count(), saved.count());
    for (int i = 0; i < saved.count(); i++)
    {
        QCOMPARE(reopened.at(i), saved.at(i));
    }

    // Create mask from curve over every slice, into mask 1.
    requireProject()->setSelectedMask(1);
    Harness::selectAllSlices();
    QVERIFY(Harness::window()->curvesPanel->item(0) != nullptr);
    Harness::window()->curvesPanel->item(0)->setSelected(true);
    Harness::invokeWindowSlot("on_actionCreate_mask_from_curve_triggered");
    Harness::processEvents();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    VERIFY_GOLDEN(QStringLiteral("editing_curves_mask_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Deleting masks, segments and curves shrinks each list and renumbers what
 * is left: the mask bytes in every slice file, the segment files, the curve
 * list, and any output object that loses its segment (cleanseOutputObjects() removes it).
 *
 **/
void TestEditing::deleteMaskSegmentAndCurve()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_delete"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_Curve_Add_pressed");
    invokeSlot("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->maxUsedMask(), 2);
    QCOMPARE(requireProject()->segmentCount(), 3);
    QCOMPARE(requireProject()->curveCount(), 2);

    // Paint masks 1 and 2 so the remapping of mask bytes shows in the files.
    requireProject()->setCurrentMode(EditMode::Mask);
    guiState().brush().resize(7, PaintBrush::Shape::Square, 0);
    guiState().brush().mask(30, 30, 1);
    guiState().brush().mask(60, 50, 2);
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());

    // An output object built from mask 2 and segment 2: deleting segment 2
    // leaves it without a segment, so it must go.
    selectOnly(requireProject()->maskSettings(), {2});
    selectOnly(requireProject()->segments(), {2});
    selectOnly(requireProject()->curves(), {});
    const int objectsBefore = requireProject()->outputObjectsCount();
    invokeSlot("on_OutputObjectNew_clicked");
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 1);

    // Delete mask 1, merging its pixels into mask 2 (the second target listed).
    selectOnly(requireProject()->maskSettings(), {1});
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        DeleteMaskDialog *dialog = qobject_cast<DeleteMaskDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->ListTargetMasks->setCurrentRow(1);
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });
    invokeSlot("on_MaskDelete_pressed");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(requireProject()->maxUsedMask(), 1);
    QCOMPARE(requireProject()->maskSettings().count(), 2);

    selectOnly(requireProject()->segments(), {2});
    invokeSlot("on_SegmentDelete_pressed");
    QCOMPARE(requireProject()->segmentCount(), 2);
    QCOMPARE(requireProject()->segments().count(), 2);
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore);

    selectOnly(requireProject()->curves(), {0});
    invokeSlot("on_CurveDelete_pressed");
    QCOMPARE(requireProject()->curveCount(), 1);
    QCOMPARE(requireProject()->curves().count(), 1);

    VERIFY_GOLDEN(QStringLiteral("editing_delete_state"), dumpProjectState(Harness::projectRoot()));
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    VERIFY_GOLDEN(QStringLiteral("editing_delete_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Output objects: New from the selected masks and segments, Group the
 * selection, then Delete one object. The count and the list must agree at
 * every step, and the result must survive save and reopen.
 *
 **/
void TestEditing::outputObjectsNewGroupDelete()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_outputobjects"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    invokeSlot("on_SegmentAdd_pressed");
    const int objectsBefore = requireProject()->outputObjectsCount();

    selectOnly(requireProject()->maskSettings(), {1});
    selectOnly(requireProject()->segments(), {0, 1});
    selectOnly(requireProject()->outputObjects(), {});
    invokeSlot("on_OutputObjectNew_clicked");
    selectOnly(requireProject()->maskSettings(), {2});
    selectOnly(requireProject()->segments(), {1});
    selectOnly(requireProject()->outputObjects(), {});
    invokeSlot("on_OutputObjectNew_clicked");
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 2);
    QCOMPARE(requireProject()->outputObjects().count(), requireProject()->outputObjectsCount());

    selectOnly(requireProject()->outputObjects(), {objectsBefore, objectsBefore + 1});
    invokeSlot("on_OutputObjectGroup_clicked");
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 3);
    QCOMPARE(requireProject()->outputObjects().count(), requireProject()->outputObjectsCount());

    selectOnly(requireProject()->outputObjects(), {objectsBefore});
    invokeSlot("on_OutputObjectDelete_clicked");
    QCOMPARE(requireProject()->outputObjectsCount(), objectsBefore + 2);
    QCOMPARE(requireProject()->outputObjects().count(), requireProject()->outputObjectsCount());

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    const QStringList saved = dumpPersistentSettings(Harness::projectRoot());
    VERIFY_GOLDEN(QStringLiteral("editing_outputobjects_state"), dumpProjectState(Harness::projectRoot()));

    DatasetSpec other;
    other.name = QStringLiteral("editing_outputobjects_other");
    other.slices = 3;
    other.seed = 7;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    QCOMPARE(dumpPersistentSettings(Harness::projectRoot()), saved);
}

/**
 *
 * Painting on the current slice that has not been saved yet (no slice change
 * since) must survive operations that reload the slice from the cache: adding
 * a segment, and generating another segment over every slice. Checked on the
 * painted segment's grey data, then again after leaving the slice and coming
 * back.
 *
 **/
void TestEditing::unsavedPaintingSurvivesReloads()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_unsaved_reload"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::gotoSlice(4);

    PixelBuffersLocker pixelsLocker(*requireProject());
    const QString before = hashImageRows(requireProject()->greyArrays().at(0), requireProject()->geometry().fwidth,
                                         requireProject()->geometry().fheight);
    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->setCurrentSegment(0);
    guiState().brush().resize(6, PaintBrush::Shape::Square, 0);
    Harness::endStroke();
    guiState().brush().brighten(20, 20, 0, 40);
    Harness::endStroke();
    guiState().brush().brighten(40, 30, 0, -30);
    Harness::endStroke();
    const QString painted = hashImageRows(requireProject()->greyArrays().at(0), requireProject()->geometry().fwidth,
                                          requireProject()->geometry().fheight);
    QVERIFY(painted != before);

    const auto paintedSegment = []()
    {
        return hashImageRows(requireProject()->greyArrays().at(0), requireProject()->geometry().fwidth,
                             requireProject()->geometry().fheight);
    };

    invokeSlot("on_SegmentAdd_pressed");
    QCOMPARE(requireProject()->segmentCount(), 2);
    QCOMPARE(paintedSegment(), painted);

    requireProject()->setCurrentSegment(1);
    Harness::pressGenerate(0);
    QCOMPARE(paintedSegment(), painted);

    Harness::gotoSlice(5);
    Harness::gotoSlice(4);
    QCOMPARE(paintedSegment(), painted);
}

void TestEditing::threeDBrushDepthFollowsCalibration_data()
{
    QTest::addColumn<double>("pixelsPerMM");
    QTest::addColumn<double>("slicesPerMM");
    QTest::addColumn<int>("firstPainted");
    QTest::addColumn<int>("lastPainted");
    QTest::addColumn<int>("startSlice");

    // A size 3 brush on slice 5 is a ball of radius 3 pixels. It reaches the
    // slices less than that distance away: 3 pixels at 1/mm or 10/mm is 3
    // slices at the same density (offsets 0-2), 1.5 slices at half the density.
    QTest::newRow("uncalibrated") << 1.0 << 1.0 << 3 << 7 << 5;
    QTest::newRow("cubic voxels, 10/mm") << 10.0 << 10.0 << 3 << 7 << 5;
    QTest::newRow("slices twice as far apart") << 10.0 << 5.0 << 4 << 6 << 5;
    // At either end of the stack (a stroke from the first slice used to turn
    // back to slice -1 and crash), and from the first slice through the whole
    // stack (slices ten times closer: 30 slices deep)
    QTest::newRow("first slice") << 1.0 << 1.0 << 0 << 2 << 0;
    QTest::newRow("last slice") << 1.0 << 1.0 << 7 << 9 << 9;
    QTest::newRow("whole stack from the first slice") << 1.0 << 10.0 << 0 << 9 << 0;
}

/**
 *
 * The 3D brush is a ball whose radius is the brush size in pixels, converted
 * to slices through the calibration. It used to multiply by pixels per mm
 * where it should divide, so on a calibrated project it reached through the
 * whole stack (pixPerMM squared times too deep).
 *
 **/
void TestEditing::threeDBrushDepthFollowsCalibration()
{
    QFETCH(double, pixelsPerMM);
    QFETCH(double, slicesPerMM);
    QFETCH(int, firstPainted);
    QFETCH(int, lastPainted);
    QFETCH(int, startSlice);

    QString error;
    // One project per row: File > New refuses the name of the project it is replacing
    const QString name = QStringLiteral("editing_3d_brush_depth_%1").arg(QString::fromLatin1(QTest::currentDataTag()).section(QLatin1Char(','), 0, 0).replace(QLatin1Char(' '), QLatin1Char('_')));
    QVERIFY2(freshProject(name, &error), qPrintable(error));
    requireProject()->setPixPerMM(pixelsPerMM);
    requireProject()->setSlicePerMM(slicesPerMM);
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    const int count = requireProject()->slices().fileCount;

    QStringList before;
    for (int slice = 0; slice < count; slice++)
    {
        Harness::gotoSlice(slice);
        before.append(Harness::currentSliceFingerprint());
    }

    Harness::gotoSlice(startSlice);
    requireProject()->setCurrentMode(EditMode::Mask);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = true;
    });
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 3;
    });
    guiState().setLastMouseX(40);
    guiState().setLastMouseY(30);
    {
        ProgressDialog brush3D;
        ThreeDStrokePainter::replay(brush3D, {QPoint(guiState().lastMouseX(), guiState().lastMouseY())}, StrokeButton::Left, nullptr);
    }
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::Shape::Round, 0);

    for (int slice = 0; slice < count; slice++)
    {
        Harness::gotoSlice(slice);
        const bool painted = Harness::currentSliceFingerprint() != before.at(slice);
        const bool expected = slice >= firstPainted && slice <= lastPainted;
        QVERIFY2(painted == expected, qPrintable(QStringLiteral("slice %1 %2").arg(slice).arg(painted ? QStringLiteral("was painted") : QStringLiteral("was not painted"))));
    }
}

namespace
{


/**
 *
 * A 3D stroke as a click with the 3D brush does (SliceScene::DoAction).
 *
 **/
void applyThreeDStroke(EditMode mode, int x, int y, StrokeButton button = StrokeButton::Left)
{
    requireProject()->setCurrentMode(mode);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = true;
    });
    guiState().setLastMouseX(x);
    guiState().setLastMouseY(y);
    {
        ProgressDialog brush3D;
        ThreeDStrokePainter::replay(brush3D, {QPoint(guiState().lastMouseX(), guiState().lastMouseY())}, button, nullptr);
    }
    Harness::endStroke();
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
}

}

/**
 *
 * A 3D stroke in every brush mode (brighten, mask, lock, segment, recalc) on
 * a project with two segments and a second mask. The working files after all
 * of them are pinned to the golden file, recorded before the 3D brush loaded
 * only the buffers each mode needs.
 *
 **/
void TestEditing::threeDBrushEveryModeMatchesGolden()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_3d_brush_modes"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    invokeSlot("on_SegmentAdd_pressed");
    invokeSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setCurrentSegment(1);
    requireProject()->segments()[1]->rangeBase = 0;
    requireProject()->segments()[1]->rangeTop = 90;
    Harness::pressGenerate(2);
    Harness::window()->generationPanel->tabWidget->setCurrentIndex(0);
    requireProject()->setCurrentSegment(0);
    requireProject()->setSelectedMask(1);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 4;
    });
    Harness::endStroke();

    const EditMode modes[] = {EditMode::Brighten, EditMode::Mask, EditMode::Lock, EditMode::Segment, EditMode::Recalc};
    int column = 0;
    for (EditMode mode : modes)
    {
        Harness::gotoSlice(4 + column % 3);
        applyThreeDStroke(mode, 20 + column * 14, 30);
        column++;
    }
    // The right button too (darken, other mask, unlock, unsegment)
    for (EditMode mode : {EditMode::Brighten, EditMode::Lock, EditMode::Segment})
    {
        Harness::gotoSlice(5);
        applyThreeDStroke(mode, 20 + column * 14, 30, StrokeButton::Right);
        column++;
    }

    // Overlapping balls centred on different slices, so each slice has its own
    // cross-section of the locks, the locked mask and the locked segment that
    // the later strokes must respect
    invokeSlot("on_MaskAdd_pressed");
    Harness::fixRandomColours();
    Harness::gotoSlice(4);
    applyThreeDStroke(EditMode::Mask, 60, 55);                        // mask 1
    requireProject()->maskSettings()[1]->lock = true;
    requireProject()->setSelectedMask(2);
    Harness::gotoSlice(6);
    applyThreeDStroke(EditMode::Mask, 64, 52);                        // mask 2 everywhere but the locked mask 1
    Harness::gotoSlice(3);
    applyThreeDStroke(EditMode::Lock, 58, 50);                        // locks
    requireProject()->setCurrentSegment(1);
    Harness::gotoSlice(7);
    applyThreeDStroke(EditMode::Segment, 62, 54);                        // segment 1
    requireProject()->segments()[1]->locked = true;
    requireProject()->setCurrentSegment(0);
    Harness::gotoSlice(5);
    applyThreeDStroke(EditMode::Brighten, 60, 50);                        // brighten, except where segment 1 wins
    Harness::gotoSlice(4);
    applyThreeDStroke(EditMode::Segment, 66, 56);                        // segment 0, except where segment 1 wins
    requireProject()->segments()[1]->locked = false;
    requireProject()->maskSettings()[1]->lock = false;
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::Shape::Round, 0);
    Harness::saveProject();

    VERIFY_GOLDEN(QStringLiteral("editing_3d_brush_modes_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * The undo timer firing while a 3D stroke works through its slices (it
 * processes events after each one) must not store an undo step from the
 * buffers, which hold another slice at that point. Undo afterwards must give
 * back exactly the slice as it was before the stroke.
 *
 **/
/**
 *
 * While the timers are paused (3D brush, resample), the undo timer stores no
 * step, the screen update tick leaves its flags set, and autosave writes no
 * settings file. Unpaused, each does its work.
 *
 **/
void TestEditing::pausedTimersDoNothing()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_paused_timers"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    Harness::saveProject();
    invokeSlot("undoTimer");
    const QString speFile = requireProject()->fullSettingsFileName();

    QStringList lines;
    auto runTimers = [&](const QString &label)
    {
        guiState().brush().resize(3, PaintBrush::Shape::Round, 0);
        guiState().brush().mask(30, 30, 1);
        Harness::endStroke();
        const int undoBefore = requireProject()->undoHistory().undoSteps().count();
        invokeSlot("undoTimer");
        const int undoAfter = requireProject()->undoHistory().undoSteps().count();

        guiState().setMouseMoved(true);
        guiState().setRedrawNeeded(true);
        guiState().setLastMouseX(30);
        guiState().setLastMouseY(30);
        invokeSlot("screenUpdate");
        const bool moveLeft = guiState().mouseMoved();
        const bool changeLeft = guiState().redrawNeeded();
        guiState().setMouseMoved(false);
        guiState().setRedrawNeeded(false);

        QFile::remove(speFile);
        QVERIFY(!QFile::exists(speFile));
        invokeSlot("autosave");
        lines << QStringLiteral("%1: undo steps %2 -> %3, screen update flags left %4/%5, autosave wrote %6")
                 .arg(label).arg(undoBefore).arg(undoAfter).arg(moveLeft).arg(changeLeft).arg(QFile::exists(speFile));
    };

    guiState().setTimersPaused(true);
    runTimers(QStringLiteral("paused"));
    guiState().setTimersPaused(false);
    runTimers(QStringLiteral("running"));
    Harness::saveProject();

    VERIFY_GOLDEN(QStringLiteral("editing_paused_timers"), lines);
}

/**
 *
 * Mouse events sent to the main view's scene, as a user's hover, press, drag
 * and release would. A Ctrl+click in mask mode flood-fills once, at the press
 * (each fill stores an undo step): dragging on must not fill again. A middle-button drag
 * pans the zoomed view by the distance moved. Records the slice after the
 * press and after the drag, and the scroll bars before and after the pan.
 *
 **/
void TestEditing::sceneMouseFloodFillAndPan()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_scene_mouse"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->setCurrentMode(EditMode::Mask);

    auto send = [](QEvent::Type type, int x, int y, Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
    {
        QGraphicsSceneMouseEvent event(type);
        event.setScenePos(QPointF(x, y));
        event.setButton(button);
        event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(button));
        event.setModifiers(modifiers);
        QCoreApplication::sendEvent(guiState().scene(), &event);
    };

    QStringList lines;
    send(QEvent::GraphicsSceneMouseMove, 20, 20, Qt::NoButton, Qt::NoModifier);
    const auto undoSteps = []()
    {
        return requireProject()->undoHistory().undoSteps().count();
    };
    const int undoBefore = undoSteps();
    // A fill stores an undo step only if something is marked changed: mark it before each part
    requireProject()->setMasksUndoDirty(true);
    send(QEvent::GraphicsSceneMousePress, 20, 20, Qt::LeftButton, Qt::ControlModifier);
    lines << QStringLiteral("after Ctrl+press: undo steps +%1, ").arg(undoSteps() - undoBefore) + Harness::currentSliceFingerprint();
    requireProject()->setMasksUndoDirty(true);
    send(QEvent::GraphicsSceneMouseMove, 70, 60, Qt::LeftButton, Qt::ControlModifier);
    requireProject()->setMasksUndoDirty(true);
    send(QEvent::GraphicsSceneMouseMove, 85, 15, Qt::LeftButton, Qt::ControlModifier);
    lines << QStringLiteral("after drag: undo steps +%1, ").arg(undoSteps() - undoBefore) + Harness::currentSliceFingerprint();
    send(QEvent::GraphicsSceneMouseRelease, 85, 15, Qt::LeftButton, Qt::ControlModifier);

    requireProject()->setCurrentMode(EditMode::Brighten);
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.zoom = 40.0;
    });
    showImage(Harness::window()->graphicsView);
    Harness::processEvents();
    QScrollBar *horizontal = Harness::window()->graphicsView->horizontalScrollBar();
    QScrollBar *vertical = Harness::window()->graphicsView->verticalScrollBar();
    horizontal->setValue(200);
    vertical->setValue(200);
    // The scroll range follows the view's size (the window and the panels open beside it), so it is
    // checked rather than recorded: the view must be able to scroll well past the pan
    QVERIFY2(horizontal->maximum() > 1000 && vertical->maximum() > 1000,
             qPrintable(QStringLiteral("scroll range %1, %2").arg(horizontal->maximum()).arg(vertical->maximum())));
    lines << QStringLiteral("scroll before pan: %1, %2").arg(horizontal->value()).arg(vertical->value());
    send(QEvent::GraphicsSceneMouseMove, 40, 40, Qt::NoButton, Qt::NoModifier);
    send(QEvent::GraphicsSceneMousePress, 40, 40, Qt::MiddleButton, Qt::NoModifier);
    send(QEvent::GraphicsSceneMouseMove, 35, 37, Qt::MiddleButton, Qt::NoModifier);
    send(QEvent::GraphicsSceneMouseMove, 30, 32, Qt::MiddleButton, Qt::NoModifier);
    send(QEvent::GraphicsSceneMouseRelease, 30, 32, Qt::MiddleButton, Qt::NoModifier);
    lines << QStringLiteral("scroll after pan: %1, %2").arg(horizontal->value()).arg(vertical->value());

    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.zoom = 1.0;
    });
    showImage(Harness::window()->graphicsView);
    Harness::processEvents();

    VERIFY_GOLDEN(QStringLiteral("editing_scene_mouse"), lines);
}

void TestEditing::undoTimerDuringThreeDBrush()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_3d_brush_undo"), &error), qPrintable(error));
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 4;
    });
    Harness::gotoSlice(5);
    invokeSlot("undoTimer");
    const QString before = Harness::currentSliceFingerprint();

    // Fire the undo timer as often as possible during the stroke
    int fired = 0;
    QTimer undoTimer;
    QObject::connect(&undoTimer, &QTimer::timeout, Harness::window(), [&fired]
    {
        fired++;
        Harness::invokeWindowSlot("undoTimer");
    });
    undoTimer.start(0);
    applyThreeDStroke(EditMode::Mask, 40, 30);
    undoTimer.stop();
    QVERIFY2(fired > 0, "the undo timer never fired during the stroke");
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::Shape::Round, 0);
    QVERIFY(Harness::currentSliceFingerprint() != before);

    invokeSlot("undoTimer");
    invokeSlot("undo");
    QCOMPARE(requireProject()->currentFile(), 5);
    QCOMPARE(Harness::currentSliceFingerprint(), before);
}

void TestEditing::progressDialogStopsOnEscapeOrClose_data()
{
    QTest::addColumn<int>("work");
    QTest::addColumn<bool>("closeButton");
    // work: 0 a 3D click, 1 a 3D drag, 2 generation
    QTest::newRow("3D brush, Escape") << 0 << false;
    QTest::newRow("3D brush, close button") << 0 << true;
    QTest::newRow("3D drag, Escape") << 1 << false;
    QTest::newRow("generation, Escape") << 2 << false;
    QTest::newRow("generation, close button") << 2 << true;
}

/**
 *
 * Escape, or the progress dialog's close button, stops a 3D brush stroke or
 * a generation over many slices at the end of the slice in hand, and the
 * dialog is gone. A stopped generation keeps the slices it did (some, not
 * all); a stopped 3D stroke is removed from every slice, the current one
 * included. Without it the work carried on to the end (the loops held back
 * key presses, and the close button only hid the dialog).
 *
 **/
void TestEditing::progressDialogStopsOnEscapeOrClose()
{
    QFETCH(int, work);
    QFETCH(bool, closeButton);
    const bool generation = work == 2;
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("editing_progress_stop_%1_%2").arg(work).arg(closeButton);
    spec.width = 800;
    spec.height = 600;
    spec.slices = 60;
    spec.seed = 107;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const int count = requireProject()->slices().fileCount;
    QStringList before;
    for (int slice = 0; slice < count; slice++)
    {
        Harness::gotoSlice(slice);
        before.append(Harness::currentSliceFingerprint());
    }
    Harness::gotoSlice(count / 2);

    ProgressInterrupter interrupter(closeButton);
    if (generation)
    {
        Harness::window()->generationPanel->LinearRedSpinBox->setValue(70);
        Harness::pressGenerate(0);
    }
    else
    {
        invokeSlot("on_MaskAdd_pressed");
        requireProject()->setSelectedMask(1);
        requireProject()->setCurrentMode(EditMode::Mask);
        requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
        {
            brushSettings.threeD = true;
            brushSettings.size = 200;
        });
        if (work == 1)
        {
            auto send = [](QEvent::Type type, int x)
            {
                QGraphicsSceneMouseEvent event(type);
                event.setScenePos(QPointF(x, 300));
                event.setButton(Qt::LeftButton);
                event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(Qt::LeftButton));
                QCoreApplication::sendEvent(guiState().scene(), &event);
            };
            send(QEvent::GraphicsSceneMouseMove, 380);
            send(QEvent::GraphicsSceneMousePress, 380);
            send(QEvent::GraphicsSceneMouseMove, 400);
            send(QEvent::GraphicsSceneMouseMove, 420);
            send(QEvent::GraphicsSceneMouseRelease, 420);
        }
        else
        {
            guiState().setLastMouseX(400);
            guiState().setLastMouseY(300);
            {
                ProgressDialog brush3D;
                ThreeDStrokePainter::replay(brush3D, {QPoint(guiState().lastMouseX(), guiState().lastMouseY())}, StrokeButton::Left, nullptr);
            }
            Harness::endStroke();
        }
        requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
        {
            brushSettings.threeD = false;
        });
    }
    QVERIFY2(interrupter.sent(), "the progress dialog was never seen running");
    QVERIFY(QApplication::activeModalWidget() == nullptr || !QApplication::activeModalWidget()->inherits("ProgressDialog"));

    int changed = 0;
    for (int slice = 0; slice < count; slice++)
    {
        Harness::gotoSlice(slice);
        if (Harness::currentSliceFingerprint() != before.at(slice))
        {
            changed++;
        }
    }
    if (generation)
    {
        QVERIFY2(changed > 0 && changed < count, qPrintable(QStringLiteral("%1 of %2 slices changed").arg(changed).arg(count)));
    }
    else
    {
        QVERIFY2(changed == 0, qPrintable(QStringLiteral("%1 of %2 slices still changed").arg(changed).arg(count)));
    }
}

/**
 *
 * A 3D brighten or darken stroke reaches the same slices as a 3D mask
 * stroke of the same size. It used to change only the slice it started on:
 * the stroke's record of how much each pixel was already brightened was
 * shared by all slices, so every other slice got nothing more.
 *
 **/
void TestEditing::threeDBrightenReachesTheSameSlices()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_3d_brighten_reach"), &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::window()->generationPanel->tabWidget->setCurrentIndex(0);
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 3;
        brushSettings.brightenUp = 40;
        brushSettings.brightenDown = 40;
    });
    Harness::endStroke();
    const int count = requireProject()->slices().fileCount;
    auto fingerprints = [count]()
    {
        QStringList result;
        for (int slice = 0; slice < count; slice++)
        {
            Harness::gotoSlice(slice);
            result.append(Harness::currentSliceFingerprint());
        }
        return result;
    };
    auto changedSlices = [count](const QStringList &before, const QStringList &after)
    {
        QList<int> changed;
        for (int slice = 0; slice < count; slice++)
        {
            if (before.at(slice) != after.at(slice))
            {
                changed.append(slice);
            }
        }
        return changed;
    };

    const QStringList start = fingerprints();
    Harness::gotoSlice(5);
    applyThreeDStroke(EditMode::Brighten, 40, 30, StrokeButton::Right); // darken
    const QStringList darkened = fingerprints();
    Harness::gotoSlice(5);
    applyThreeDStroke(EditMode::Mask, 40, 30); // mask, on top
    const QStringList masked = fingerprints();

    const QList<int> maskReach = changedSlices(darkened, masked);
    QVERIFY(maskReach.count() > 1);
    QCOMPARE(changedSlices(start, darkened), maskReach);
}

namespace
{

/**
 *
 * Sends a mouse event to the slice view's scene, as the view does.
 *
 **/
void sendSceneMouse(QEvent::Type type, int x, int y, Qt::MouseButton button)
{
    QGraphicsSceneMouseEvent event(type);
    event.setScenePos(QPointF(x, y));
    event.setButton(button);
    event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(button));
    QCoreApplication::sendEvent(guiState().scene(), &event);
}

/**
 *
 * A fresh project with a second mask selected and a size 3 brush, on slice 5.
 *
 **/
bool threeDDragProject(const QString &name, QString *error)
{
    if (!freshProject(name, error))
    {
        return false;
    }
    invokeSlot("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(1);
    requireProject()->setCurrentMode(EditMode::Mask);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 3;
    });
    Harness::endStroke();
    Harness::gotoSlice(5);
    return true;
}

/**
 *
 * The working files of every slice, with the current slice's buffers saved
 * first (comparing files does not move between slices, which would add undo
 * steps).
 *
 **/
QStringList sliceFiles()
{
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    requireProject()->sliceWriter().flush();
    return dumpWorkingFiles(Harness::projectRoot());
}

/// Writes every slice's files, so that none appears part-way through a test (Undo writes the buffers it restores)
void writeEverySlice(int currentSlice)
{
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        requireProject()->setMasksDirty(true);
        requireProject()->setLocksDirty(true);
        saveChangedSliceData(*requireProject(), slice);
    }
    Harness::gotoSlice(currentSlice);
}

/// A stroke along @p path with the left button, 3D or not, then the undo timer (unless @p storeStep is false)
void dragStroke(const QList<QPoint> &path, bool threeD, bool storeStep = true)
{
    requireProject()->updateBrushSettings([threeD](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = threeD;
    });
    sendSceneMouse(QEvent::GraphicsSceneMouseMove, path.first().x(), path.first().y(), Qt::NoButton);
    sendSceneMouse(QEvent::GraphicsSceneMousePress, path.first().x(), path.first().y(), Qt::LeftButton);
    for (int i = 1; i < path.count(); i++)
    {
        sendSceneMouse(QEvent::GraphicsSceneMouseMove, path.at(i).x(), path.at(i).y(), Qt::LeftButton);
    }
    sendSceneMouse(QEvent::GraphicsSceneMouseRelease, path.last().x(), path.last().y(), Qt::LeftButton);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    if (storeStep) invokeSlot("undoTimer");
}

QStringList allSliceFingerprints()
{
    QStringList result;
    const int current = requireProject()->currentFile();
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        result.append(Harness::currentSliceFingerprint());
    }
    Harness::gotoSlice(current);
    return result;
}

}

/**
 *
 * A 3D brush drag paints the current slice as the mouse moves and leaves the
 * other slices alone; on release the whole traced path is applied to every
 * slice the brush reaches. Each press and move used to run a whole 3D stroke
 * through the stack. In mask mode the result is the same as one 3D click at
 * each point of the path.
 *
 **/
void TestEditing::threeDDragPaintsTheSliceThenTheRestOnRelease()
{
    const QList<QPoint> path = {QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)};
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_3d_drag"), &error), qPrintable(error));
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = true;
    });
    const QString sliceBefore = Harness::currentSliceFingerprint();
    requireProject()->sliceWriter().flush();
    const QStringList filesBefore = dumpWorkingFiles(Harness::projectRoot());

    sendSceneMouse(QEvent::GraphicsSceneMouseMove, path.first().x(), path.first().y(), Qt::NoButton);
    sendSceneMouse(QEvent::GraphicsSceneMousePress, path.first().x(), path.first().y(), Qt::LeftButton);
    for (int i = 1; i < path.count(); i++)
    {
        sendSceneMouse(QEvent::GraphicsSceneMouseMove, path.at(i).x(), path.at(i).y(), Qt::LeftButton);
    }
    QVERIFY2(Harness::currentSliceFingerprint() != sliceBefore, "the current slice was not painted during the drag");
    requireProject()->sliceWriter().flush();
    QVERIFY2(dumpWorkingFiles(Harness::projectRoot()) == filesBefore, "slice files changed during the drag");
    sendSceneMouse(QEvent::GraphicsSceneMouseRelease, path.last().x(), path.last().y(), Qt::LeftButton);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.threeD = false;
    });
    const QStringList dragged = allSliceFingerprints();

    QVERIFY2(threeDDragProject(QStringLiteral("editing_3d_drag_clicks"), &error), qPrintable(error));
    for (const QPoint &point : path)
    {
        applyThreeDStroke(EditMode::Mask, point.x(), point.y());
    }
    const QStringList clicked = allSliceFingerprints();
    int changed = 0;
    for (int slice = 0; slice < dragged.count(); slice++)
    {
        QVERIFY2(dragged.at(slice) == clicked.at(slice), qPrintable(QStringLiteral("slice %1 differs").arg(slice)));
    }
    QStringList untouched;
    {
        QVERIFY2(threeDDragProject(QStringLiteral("editing_3d_drag_untouched"), &error), qPrintable(error));
        untouched = allSliceFingerprints();
    }
    for (int slice = 0; slice < dragged.count(); slice++)
    {
        if (dragged.at(slice) != untouched.at(slice))
        {
            changed++;
        }
    }
    QVERIFY2(changed > 1, qPrintable(QStringLiteral("%1 slices painted").arg(changed)));
}

void TestEditing::segmentStrokeRecordsWhatItPaints_data()
{
    QTest::addColumn<bool>("applies");
    QTest::newRow("segment only") << false;
    QTest::newRow("applies masks and locks") << true;
}

/**
 *
 * A 3D segment stroke records, and its Undo and Redo load and write, the masks
 * and locks of the other slices only when the segment brush applies them
 * ("Segment brush applies masks/locks"). It used to record both whatever the
 * settings, which cost time and memory on large datasets. Undo and Redo must
 * still put every slice back and paint it again, with a second segment the
 * stroke changes only where the first was full. When the brush does not
 * apply them, no slice's masks or locks may change (the release then does not
 * load them, so the editor's buffers hold another slice's masks and locks
 * meanwhile: they must not be written).
 *
 **/
void TestEditing::segmentStrokeRecordsWhatItPaints()
{
    QFETCH(bool, applies);
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_segment_stroke_%1").arg(applies ? 1 : 0), &error), qPrintable(error));
    invokeSlot("on_SegmentAdd_pressed");
    requireProject()->setCurrentSegment(0);
    requireProject()->setCurrentMode(EditMode::Segment);
    requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = applies;
        brushSettings.segmentAppliesLocks = applies;
    });
    writeEverySlice(5);
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();
    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    const QStringList afterStroke = sliceFiles();
    QVERIFY(afterStroke != before);
    auto masksAndLocks = [](const QStringList &files)
    {
        return files.filter(QRegularExpression(QStringLiteral("\\.(Masks|Locks) = ")));
    };
    QVERIFY(!masksAndLocks(before).isEmpty());
    if (applies)
    {
        QVERIFY2(masksAndLocks(afterStroke) != masksAndLocks(before), "the stroke applied no masks or locks");
    }
    else
    {
        QVERIFY2(masksAndLocks(afterStroke) == masksAndLocks(before), "masks or locks changed, though the brush does not apply them");
    }
    const QList<ThreeDStrokeSlice> records = requireProject()->undoHistory().undoSteps()[0]->otherSlices;
    QVERIFY(!records.isEmpty());
    for (const ThreeDStrokeSlice &record : records)
    {
        QCOMPARE(record.masks, applies);
        QCOMPARE(record.locks, applies);
        QCOMPARE(record.segments.count(), requireProject()->segmentCount());
    }
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = false;
        brushSettings.segmentAppliesLocks = false;
    });

    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo of the 3D segment stroke");
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterStroke, "Redo of the 3D segment stroke");
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "second Undo of the 3D segment stroke");
}

void TestEditing::threeDDragIsOneUndoStep_data()
{
    // Masks (1 byte a pixel), locks (2) and grey data (brighten) are each stored their own way
    QTest::addColumn<EditMode>("mode");
    QTest::newRow("mask") << EditMode::Mask;
    QTest::newRow("lock") << EditMode::Lock;
    QTest::newRow("brighten") << EditMode::Brighten;
}

/**
 *
 * A 3D drag is one undo step for every slice it reached: Undo puts all of
 * them back, Redo paints them all again, also with a 2D stroke after it in
 * the history. Undo used to restore only the slice the stroke was drawn on.
 * The slices are compared through their files (moving between slices would
 * add undo steps), with the current slice's buffers saved first.
 *
 **/
void TestEditing::threeDDragIsOneUndoStep()
{
    QFETCH(EditMode, mode);
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_3d_drag_undo_%1").arg(static_cast<int>(mode)), &error), qPrintable(error));
    requireProject()->setCurrentMode(mode);
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = 40;
    });
    auto steps = []()
    {
        return requireProject()->undoHistory().undoSteps().count();
    };

    writeEverySlice(5);
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();
    const int stepsBefore = steps();
    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    const QStringList afterStroke = sliceFiles();
    QVERIFY(afterStroke != before);
    QCOMPARE(steps(), stepsBefore + 1);
    {
        // Only the changed pixels are kept, compressed: well under the raw rectangles before and after
        qint64 stored = 0;
        qint64 raw = 0;
        for (const ThreeDStrokeSlice &slice : requireProject()->undoHistory().undoSteps()[0]->otherSlices)
        {
            stored += ThreeDStroke::storedSize(slice);
            const int bytesPerPixel = (slice.masks ? 1 : 0) + (slice.locks ? 2 : 0) + static_cast<int>(slice.segments.count());
            raw += 2 * static_cast<qint64>(slice.area.width()) * slice.area.height() * bytesPerPixel;
        }
        QVERIFY(raw > 0);
        QCOMPARE(requireProject()->undoHistory().undoSteps()[0]->otherSlices.count(), ThreeDStrokePainter::otherSlicesReached());
        QVERIFY2(stored * 2 < raw, qPrintable(QStringLiteral("%1 bytes stored for %2 raw").arg(stored).arg(raw)));
        qInfo("3D stroke undo data: %lld bytes stored for %lld raw", stored, raw);
    }
    dragStroke({QPoint(70, 50), QPoint(80, 55)}, false);
    const QStringList afterEdit = sliceFiles();
    QVERIFY(afterEdit != afterStroke);

    invokeSlot("undo");
    QVERIFY2(sliceFiles() == afterStroke, "Undo of the 2D stroke");
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo of the 3D stroke left slices painted");
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterStroke, "Redo of the 3D stroke");
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterEdit, "Redo of the 2D stroke");
}

/**
 *
 * One mask click with each brush shape, set through the toolbar actions as
 * the user does: 2D square, 2D round, 3D square and 3D round, at sizes 4, 3
 * and 2 (the 2D round brush has hand-drawn shapes at 2 and 3). The
 * golden file records each slice's painted pixels (count and bounds about
 * the click) and a picture of the clicked slice. A 2D square fills the
 * whole (2 x size - 1) square; a 2D round brush is a symmetric disc without
 * the square's corners. A 3D brush is centred on the clicked pixel and paints
 * a pixel when half of it or more lies inside the slice's section of the
 * shape: on the clicked slice it paints what the 2D brush of the same shape
 * does; on every slice its footprint is symmetric about the clicked pixel; it
 * paints the slices within its reach and none beyond. The 3D square brush is a
 * cube (the same square on every slice it reaches, as deep as it is wide),
 * the round one a ball (each slice no more than the clicked one). (The 3D
 * square brush used to paint a ball, and the ball was a pixel short on the
 * right and bottom of every slice but the clicked one.)
 *
 **/
void TestEditing::brushShapesPaintTheirFootprint()
{
    QStringList lines;
    for (int size : {4, 3, 2})
    {
        QMap<bool, QSet<QPair<int, int>>> twoD; // square or not: the 2D brush's footprint
        for (bool threeD : {false, true})
        {
            for (bool square : {true, false})
            {
                const QString name = QStringLiteral("%1 %2").arg(threeD ? QStringLiteral("3D") : QStringLiteral("2D"), square ? QStringLiteral("square") : QStringLiteral("round"));
                QString error;
                QVERIFY2(threeDDragProject(QStringLiteral("editing_brush_shape_%1_%2_%3").arg(size).arg(threeD ? 3 : 2).arg(square ? QStringLiteral("square") : QStringLiteral("round")), &error), qPrintable(error));
                MainWindow *window = Harness::window();
                if (window->actionSquare->isChecked() != square) window->actionSquare->trigger();
                if (window->action3D_Brush->isChecked() != threeD) window->action3D_Brush->trigger();
                QMetaObject::invokeMethod(window, "brushChanged", Qt::DirectConnection, Q_ARG(int, size));
                Harness::processEvents();
                QCOMPARE(requireProject()->brushSettings().square, square);
                QCOMPARE(requireProject()->brushSettings().threeD, threeD);

                const ProjectGeometry geometry = requireProject()->geometry();
                const int scale = qMax(1, geometry.colMonoScale);
                const QPoint centre(geometry.fwidth / 2, geometry.fheight / 2);
                const int clicked = requireProject()->currentFile();
                sendSceneMouse(QEvent::GraphicsSceneMouseMove, centre.x() * scale, centre.y() * scale, Qt::NoButton);
                sendSceneMouse(QEvent::GraphicsSceneMousePress, centre.x() * scale, centre.y() * scale, Qt::LeftButton);
                sendSceneMouse(QEvent::GraphicsSceneMouseRelease, centre.x() * scale, centre.y() * scale, Qt::LeftButton);
                Harness::processEvents();
                if (window->action3D_Brush->isChecked()) window->action3D_Brush->trigger();

                // The painted pixels of the slice in the editor, about the click
                auto painted = [&geometry, &centre]()
                {
                    PixelBuffersLocker pixelsLocker(*requireProject());
                    QSet<QPair<int, int>> result;
                    const QByteArray &masks = requireProject()->masks();
                    for (int y = 0; y < geometry.fheight; y++)
                    {
                        for (int x = 0; x < geometry.fwidth; x++)
                        {
                            if (masks[(geometry.fheight - 1 - y) * geometry.fwidth + x] == 1) result.insert(qMakePair(x - centre.x(), y - centre.y()));
                        }
                    }
                    return result;
                };
                auto describe = [](const QSet<QPair<int, int>> &pixels)
                {
                    if (pixels.isEmpty()) return QStringLiteral("nothing");
                    int left = INT_MAX, right = INT_MIN, top = INT_MAX, bottom = INT_MIN;
                    for (const QPair<int, int> &pixel : pixels)
                    {
                        left = qMin(left, pixel.first);
                        right = qMax(right, pixel.first);
                        top = qMin(top, pixel.second);
                        bottom = qMax(bottom, pixel.second);
                    }
                    return QStringLiteral("%1 pixels, x %2..%3, y %4..%5").arg(pixels.count()).arg(left).arg(right).arg(top).arg(bottom);
                };

                const QSet<QPair<int, int>> clickedPixels = painted();
                lines << QStringLiteral("%1, size %2:").arg(name).arg(size);
                for (int y = -size - 1; y <= size + 1; y++)
                {
                    QString row = QStringLiteral("  ");
                    for (int x = -size - 1; x <= size + 1; x++)
                    {
                        row += (x == 0 && y == 0) ? (clickedPixels.contains(qMakePair(x, y)) ? QLatin1Char('@') : QLatin1Char('+'))
                               : (clickedPixels.contains(qMakePair(x, y)) ? QLatin1Char('#') : QLatin1Char('.'));
                    }
                    lines << row;
                }
                QVERIFY2(clickedPixels.contains(qMakePair(0, 0)), qPrintable(name + QStringLiteral(": the click's own pixel was not painted")));
                if (!threeD && square)
                {
                    QCOMPARE(clickedPixels.count(), (2 * size - 1) * (2 * size - 1));
                    QCOMPARE(describe(clickedPixels), QStringLiteral("%1 pixels, x %2..%3, y %2..%3").arg((2 * size - 1) * (2 * size - 1)).arg(1 - size).arg(size - 1));
                }
                if (!threeD) twoD.insert(square, clickedPixels);
                else QVERIFY2(clickedPixels == twoD.value(square), qPrintable(name + QStringLiteral(": the clicked slice differs from the 2D brush")));
                if (!threeD && !square)
                {
                    for (const QPair<int, int> &pixel : clickedPixels)
                    {
                        QVERIFY2(clickedPixels.contains(qMakePair(-pixel.first, pixel.second)) && clickedPixels.contains(qMakePair(pixel.first, -pixel.second)),
                                 qPrintable(name + QStringLiteral(": not symmetric")));
                    }
                    QVERIFY2(!clickedPixels.contains(qMakePair(size - 1, size - 1)), qPrintable(name + QStringLiteral(": the corner is painted")));
                }

                for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
                {
                    Harness::gotoSlice(slice);
                    const QSet<QPair<int, int>> pixels = painted();
                    lines << QStringLiteral("  slice %1 (%2): %3").arg(slice).arg(slice - clicked).arg(describe(pixels));
                    if (!threeD && slice != clicked) QVERIFY2(pixels.isEmpty(), qPrintable(name + QStringLiteral(": a 2D brush painted another slice")));
                    if (threeD)
                    {
                        QVERIFY2(pixels.isEmpty() == !guiState().brush().threeDBrushReaches(qAbs(requireProject()->slices().stretches[slice]
                                                                                                      - requireProject()->slices().stretches[clicked]),
                                                                                                 PaintBrush::shapeFor(square, true)),
                                 qPrintable(name + QStringLiteral(": slice %1 painted outside the reach, or not inside it").arg(slice)));
                        for (const QPair<int, int> &pixel : pixels)
                        {
                            QVERIFY2(clickedPixels.contains(pixel), qPrintable(name + QStringLiteral(": another slice painted beyond the clicked one")));
                            QVERIFY2(pixels.contains(qMakePair(-pixel.first, pixel.second)) && pixels.contains(qMakePair(pixel.first, -pixel.second)),
                                     qPrintable(name + QStringLiteral(": slice %1 is not centred on the click").arg(slice)));
                        }
                        if (square && !pixels.isEmpty()) QVERIFY2(pixels == clickedPixels, qPrintable(name + QStringLiteral(": slice %1 is not the cube's square").arg(slice)));
                        // As deep as it is wide: the cube reaches size - 1 slices each way (uncalibrated: a slice is a pixel)
                        if (square) QCOMPARE(pixels.isEmpty(), qAbs(slice - clicked) > size - 1);
                    }
                }
            }
        }
    }
    VERIFY_GOLDEN(QStringLiteral("editing_brush_shapes"), lines);
}

/**
 *
 * Undo and Redo of a 3D stroke, and the Undo History panel's Restore, show a
 * progress dialog once they have run longer than a second (slices not in the
 * cache are read from disk). A quick one shows nothing; the threshold is
 * lowered to 0 here so the small test dataset shows it. A Restore shows one
 * dialog, not one more for each stroke it undoes. Keys pressed while it
 * shows wait until the work is done: Escape used to close the dialog (and
 * let input reach the window while another slice was in the editor).
 *
 **/
void TestEditing::slowUndoShowsProgress()
{
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_slow_undo_progress"), &error), qPrintable(error));
    auto resetThreshold = qScopeGuard([]()
    {
        guiState().setSlowWorkShowAfterMs(GuiState::SLOW_WORK_SHOW_AFTER_MS);
    });
    // Record each progress dialog seen while the work runs (the dialog processes events to be painted)
    QStringList labels;
    QList<QPointer<QProgressDialog>> dialogs; // QPointer: a new dialog may get a deleted one's address
    bool pressEscape = false;
    bool hiddenDuringWork = false;
    QTimer watcher;
    watcher.setInterval(0);
    QObject::connect(&watcher, &QTimer::timeout, [&labels, &dialogs, &pressEscape, &hiddenDuringWork]()
    {
        // The dialog exists only while the work runs: hidden then means something closed it early
        QProgressDialog *dialog = g_mainWindow->findChild<QProgressDialog *>(QStringLiteral("slowWorkProgress"));
        if (!dialog) return;
        if (!dialog->isVisible())
        {
            if (dialogs.contains(dialog)) hiddenDuringWork = true;
            return;
        }
        if (!dialogs.contains(dialog))
        {
            dialogs.append(dialog);
            labels.append(dialog->labelText());
            if (pressEscape && dialog->windowHandle())
            {
                // Queued as the system would deliver a key press while the work runs
                QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(dialog->windowHandle(), QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(dialog->windowHandle(), QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
            }
        }
    });
    watcher.start();

    writeEverySlice(5);
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();
    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    const QStringList afterStroke = sliceFiles();
    const int others = static_cast<int>(requireProject()->undoHistory().undoSteps()[0]->otherSlices.count());
    QVERIFY(others > 0);
    dragStroke({QPoint(70, 50), QPoint(80, 55)}, false);
    const QStringList afterEdit = sliceFiles();

    // Quick: no dialog
    invokeSlot("undo");
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo of both strokes");
    QCOMPARE(labels, QStringList());

    guiState().setSlowWorkShowAfterMs(0);
    pressEscape = true;
    invokeSlot("redo");
    pressEscape = false;
    QVERIFY2(sliceFiles() == afterStroke, "Redo of the 3D stroke");
    QCOMPARE(labels, QStringList({QStringLiteral("Redoing the 3D stroke on %1 other slices...").arg(others)}));
    QVERIFY2(!hiddenDuringWork, "Escape closed the progress dialog while the work ran");
    QCOMPARE(requireProject()->undoHistory().redoSteps().count(), 1);
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo of the 3D stroke");
    QCOMPARE(labels.last(), QStringLiteral("Undoing the 3D stroke on %1 other slices...").arg(others));
    QVERIFY2(!g_mainWindow->findChild<QProgressDialog *>(QStringLiteral("slowWorkProgress")), "the dialog goes when the work is done");
    QVERIFY(!QApplication::overrideCursor());

    // Restore of both strokes: one dialog for the whole restore
    labels.clear();
    const ProjectUndoHistory &history = requireProject()->undoHistory();
    QVERIFY(history.redoSteps().count() >= 2);
    QVERIFY(g_mainWindow->restoreUndoHistoryTo(history.redoSteps().last().data()));
    QVERIFY2(sliceFiles() == afterEdit, "Restore redoes both strokes");
    QCOMPARE(labels, QStringList({QStringLiteral("Restoring the undo history...")}));
    QVERIFY(!QApplication::overrideCursor());
    QVERIFY(!guiState().timersPaused());
}

void TestEditing::threeDStrokeAsksBeforeLargeUndo_data()
{
    QTest::addColumn<bool>("keep");
    QTest::addColumn<bool>("dontAskAgain");
    QTest::addColumn<bool>("escape");
    QTest::newRow("keep undo") << true << false << false;
    QTest::newRow("no undo") << false << false << false;
    QTest::newRow("keep undo, don't ask again") << true << true << false;
    QTest::newRow("no undo, don't ask again") << false << true << false;
    QTest::newRow("escape keeps undo") << true << false << true;
}

/**
 *
 * Before a 3D stroke is applied to the other slices, the memory its undo
 * data may need is estimated; above the threshold (1 GB, lowered here) the
 * user is asked. Keep undo: the stroke is one undo step as usual. No undo:
 * nothing is recorded, the stroke stays, and the undo history is cleared
 * (undoing past the stroke would restore only the slice it was drawn on).
 * "Don't ask again" keeps the answer for the session.
 *
 **/
void TestEditing::threeDStrokeAsksBeforeLargeUndo()
{
    QFETCH(bool, keep);
    QFETCH(bool, dontAskAgain);
    QFETCH(bool, escape);
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_3d_undo_ask_%1_%2_%3").arg(keep).arg(dontAskAgain).arg(escape), &error), qPrintable(error));
    guiState().setThreeDUndoAskBytes(1);
    guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
    auto restore = qScopeGuard([]()
    {
        guiState().setThreeDUndoAskBytes(GuiState::THREE_D_UNDO_ASK_BYTES);
        guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
    });
    writeEverySlice(5);
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();

    int asked = 0;
    QString question;
    DialogResponder::instance()->pushHandler([&asked, &question, keep, dontAskAgain, escape](QWidget *widget)
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (!box) return false;
        asked++;
        question = box->text();
        if (dontAskAgain && box->checkBox()) box->checkBox()->setChecked(true);
        if (escape)
        {
            QTest::keyClick(box, Qt::Key_Escape);
            return true;
        }
        for (QAbstractButton *button : box->buttons())
        {
            if (box->buttonRole(button) == (keep ? QMessageBox::AcceptRole : QMessageBox::RejectRole))
            {
                button->click();
                return true;
            }
        }
        return false;
    });
    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    QCOMPARE(asked, 1);
    QVERIFY2(question.contains(QStringLiteral("undo"), Qt::CaseInsensitive), qPrintable(question));
    const QStringList afterStroke = sliceFiles();
    QVERIFY(afterStroke != before);

    if (keep)
    {
        invokeSlot("undo");
        QVERIFY2(sliceFiles() == before, "Undo of the kept stroke");
        invokeSlot("redo");
        QVERIFY2(sliceFiles() == afterStroke, "Redo of the kept stroke");
    }
    else
    {
        QCOMPARE(requireProject()->undoHistory().undoSteps().count(), 1);
        invokeSlot("undo");
        QVERIFY2(sliceFiles() == afterStroke, "the stroke without undo was undone");
        // Later edits undo back to the slices as the stroke left them
        dragStroke({QPoint(70, 50), QPoint(80, 55)}, false);
        QVERIFY(sliceFiles() != afterStroke);
        invokeSlot("undo");
        QVERIFY2(sliceFiles() == afterStroke, "Undo of an edit after the stroke without undo");
    }

    if (dontAskAgain)
    {
        const QStringList beforeSecond = sliceFiles();
        dragStroke({QPoint(60, 50), QPoint(70, 52)}, true);
        QCOMPARE(asked, 1);
        const QStringList afterSecond = sliceFiles();
        QVERIFY(afterSecond != beforeSecond);
        invokeSlot("undo");
        if (keep)
        {
            QVERIFY2(sliceFiles() == beforeSecond, "the remembered answer kept undo");
        }
        else
        {
            QCOMPARE(requireProject()->undoHistory().undoSteps().count(), 1);
            QVERIFY2(sliceFiles() == afterSecond, "the remembered answer kept no undo");
        }
    }
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
}

namespace
{
/// A curve drawn on slices 4 and 5, selected, closed and filled, for gradient generation
void drawGradientCurve()
{
    Harness::invokeWindowSlot("on_Curve_Add_pressed");
    requireProject()->setSelectedCurve(requireProject()->curveCount() - 1);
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
    Curve *curve = requireProject()->curves().last();
    curve->closed = true;
    curve->filled = true;
    Harness::window()->curvesPanel->itemFor(curve)->setSelected(true);
    requireProject()->setCurrentMode(EditMode::Brighten);
}
}

void TestEditing::generateOverSlicesIsOneUndoStep_data()
{
    QTest::addColumn<QString>("method");
    for (const char *method : {"linear", "range", "lce", "radial", "gradient", "linear auto"})
    {
        QTest::newRow(method) << QString::fromLatin1(method);
    }
}

/**
 *
 * Generate over all the slices (each method but machine learning) is one
 * undo step that holds every slice it changed: Undo puts back every slice's
 * files as they were, Redo as Generate left them. "linear auto": a setting
 * change with Generate auto on and all slices selected, one step with the
 * setting and every slice. The slices are compared through their files, so
 * nothing moves between slices.
 *
 **/
void TestEditing::generateOverSlicesIsOneUndoStep()
{
    QFETCH(QString, method);
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generate_undo_") + QString(method).replace(QLatin1Char(' '), QLatin1Char('_')), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    // The radial controls are the window's, not the project's: put them back for the tests that follow
    const int radialCentreX = window->generationPanel->CentreX->value();
    const int radialCentreY = window->generationPanel->CentreY->value();
    const int radialRadius = window->generationPanel->HardeningRadiusSpinBox->value();
    const int radialAdjust = window->generationPanel->AdjustRadialSpinBox->value();
    auto restoreRadial = qScopeGuard([=]()
    {
        window->generationPanel->CentreX->setValue(radialCentreX);
        window->generationPanel->CentreY->setValue(radialCentreY);
        window->generationPanel->HardeningRadiusSpinBox->setValue(radialRadius);
        window->generationPanel->AdjustRadialSpinBox->setValue(radialAdjust);
    });
    invokeSlot("on_SegmentAdd_pressed");
    Harness::pressGenerate(0); //grey to work on, for the methods that change what is there
    if (method == QStringLiteral("gradient")) drawGradientCurve();
    writeEverySlice(5);
    requireProject()->setCurrentSegment(0);
    if (method == QStringLiteral("radial"))
    {
        // Radial measures the pixels painted with the lock brush: the left half of every slice
        const ProjectGeometry geometry = requireProject()->geometry();
        for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
        {
            Harness::gotoSlice(slice);
            {
                PixelBuffersLocker pixelsLocker(*requireProject());
                QByteArray &locks = requireProject()->locks();
                for (int y = 0; y < geometry.fheight; y++) for (int x = 0; x < geometry.fwidth / 2; x++) locks[(y * geometry.fwidth + x) * 2] = char(255);
            }
            requireProject()->setLocksDirty(true);
            saveChangedSliceData(*requireProject(), slice);
        }
        Harness::gotoSlice(5);
        window->generationPanel->tabWidget->setCurrentIndex(4);
        Harness::selectAllSlices();
        window->generationPanel->HardeningRadiusSpinBox->setValue(20);
        invokeSlot("on_SetCentre_clicked");
        invokeSlot("on_Measure_clicked");
        window->generationPanel->AdjustRadialSpinBox->setValue(50);
    }
    if (method == QStringLiteral("linear")) requireProject()->segments()[0]->linPercent[0] += 40; //so Generate changes something
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();
    const QStringList settingsBefore = generationSettingLines();
    const int stepsBefore = undoStepCount();

    if (method == QStringLiteral("linear auto"))
    {
        window->generationPanel->tabWidget->setCurrentIndex(0);
        Harness::selectAllSlices();
        window->generationPanel->GenerateAuto->setChecked(true);
        window->generationPanel->LinearRedSpinBox->setValue(window->generationPanel->LinearRedSpinBox->value() + 40);
        window->generationPanel->GenerateAuto->setChecked(false);
        Harness::processEvents();
    }
    else if (method == QStringLiteral("linear")) Harness::pressGenerate(0);
    else if (method == QStringLiteral("range")) Harness::pressGenerate(2);
    else if (method == QStringLiteral("lce")) Harness::pressGenerate(3);
    else if (method == QStringLiteral("radial")) Harness::pressGenerate(4);
    else if (method == QStringLiteral("gradient")) Harness::pressGenerate(5);
    invokeSlot("undoTimer");
    const QStringList after = sliceFiles();
    const QStringList settingsAfter = generationSettingLines();
    int slicesChanged = 0;
    for (int i = 0; i < before.count() && i < after.count(); i++) if (before.at(i) != after.at(i)) slicesChanged++;
    QVERIFY2(slicesChanged > 1, qPrintable(QStringLiteral("Generate changed %1 file lines").arg(slicesChanged)));
    QCOMPARE(undoStepCount(), stepsBefore + 1);
    if (method == QStringLiteral("linear"))
    {
        Harness::pressGenerate(0); //the same settings again change nothing: no step
        invokeSlot("undoTimer");
        QCOMPARE(undoStepCount(), stepsBefore + 1);
        QVERIFY(sliceFiles() == after);
    }

    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo put back every slice");
    QCOMPARE(generationSettingLines(), settingsBefore);
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == after, "Redo made the change again on every slice");
    QCOMPARE(generationSettingLines(), settingsAfter);
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo again");
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
}

/**
 *
 * Above the undo memory threshold (1 GB, lowered here) Generate asks first,
 * as the 3D brush does. No undo: nothing is recorded, the slices stay
 * generated, and the undo history is cleared.
 *
 **/
void TestEditing::generateAsksBeforeLargeUndo()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generate_undo_ask"), &error), qPrintable(error));
    Harness::window()->generationPanel->GenerateAuto->setChecked(false);
    guiState().setThreeDUndoAskBytes(1);
    guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
    auto restore = qScopeGuard([]()
    {
        guiState().setThreeDUndoAskBytes(GuiState::THREE_D_UNDO_ASK_BYTES);
        guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
    });
    writeEverySlice(5);
    invokeSlot("undoTimer");
    int asked = 0;
    DialogResponder::instance()->pushHandler([&asked](QWidget *widget)
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (!box) return false;
        asked++;
        for (QAbstractButton *button : box->buttons())
        {
            if (box->buttonRole(button) == QMessageBox::RejectRole)
            {
                button->click();
                return true;
            }
        }
        return false;
    });
    requireProject()->segments()[0]->linPercent[0] += 40;
    Harness::pressGenerate(0);
    QCOMPARE(asked, 1);
    const QStringList after = sliceFiles();
    QCOMPARE(undoStepCount(), 1);
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == after, "Generate without undo was undone");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
}

namespace
{
/// Lowers the large undo threshold so Generate over the slices asks; the responder answers with the default button, Keep undo
struct LargeUndoKeeper
{
    LargeUndoKeeper()
    {
        guiState().setThreeDUndoAskBytes(1);
        guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
        DialogResponder::instance()->reset();
    }
    ~LargeUndoKeeper()
    {
        guiState().setThreeDUndoAskBytes(GuiState::THREE_D_UNDO_ASK_BYTES);
        guiState().setThreeDUndoChoice(GuiState::ThreeDUndoChoice::Ask);
        DialogResponder::instance()->reset();
    }
    /// The large undo questions asked so far
    int asked() const
    {
        return static_cast<int>(DialogResponder::instance()->messages().filter(QStringLiteral("undoable")).count());
    }
};
}

/**
 *
 * With Generate auto on and every slice selected, a run of changes to one
 * setting (a held arrow) is one step holding every slice, and the large undo
 * question is asked once for the run, not for each change. Undo puts back
 * the setting and every slice as before the run, Redo as after it.
 *
 **/
void TestEditing::generateAutoRunOverSlicesIsOneStep()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generate_undo_auto_run"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    window->generationPanel->tabWidget->setCurrentIndex(0);
    writeEverySlice(5);
    Harness::selectAllSlices(); //after moving through the slices, which selects the current one only
    invokeSlot("undoTimer");
    const QStringList before = sliceFiles();
    const QStringList settingsBefore = generationSettingLines();
    const int stepsBefore = undoStepCount();

    LargeUndoKeeper keeper;
    window->generationPanel->GenerateAuto->setChecked(true);
    auto autoOff = qScopeGuard([window]()
    {
        window->generationPanel->GenerateAuto->setChecked(false);
    });
    const int start = window->generationPanel->LinearRedSpinBox->value();
    for (int i = 1; i <= 3; i++)
    {
        window->generationPanel->LinearRedSpinBox->setValue(start + 20 * i);
        Harness::processEvents();
    }
    window->generationPanel->GenerateAuto->setChecked(false);
    invokeSlot("undoTimer");
    const QStringList after = sliceFiles();
    const QStringList settingsAfter = generationSettingLines();
    QVERIFY(after != before);
    QCOMPARE(keeper.asked(), 1);
    QCOMPARE(undoStepCount(), stepsBefore + 1);

    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo put back every slice as before the run");
    QCOMPARE(generationSettingLines(), settingsBefore);
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == after, "Redo made the whole run again");
    QCOMPARE(generationSettingLines(), settingsAfter);
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == before, "Undo again");
}

/**
 *
 * A range histogram drag with Generate auto on over every slice asks the
 * large undo question once. If the mouse button was let go while the
 * question was open (here it always is: the test's events hold no real
 * button), the drag ends: later moves without a button do not move the
 * range line.
 *
 **/
void TestEditing::rangeDragAsksOnceAndEndsIfReleasedDuringTheQuestion()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_generate_undo_drag"), &error), qPrintable(error));
    MainWindow *window = Harness::window();
    window->generationPanel->GenerateAuto->setChecked(false);
    window->generationPanel->tabWidget->setCurrentIndex(2);
    Harness::selectAllSlices();
    invokeSlot("undoTimer");
    LargeUndoKeeper keeper;
    window->generationPanel->GenerateAuto->setChecked(true);
    auto autoOff = qScopeGuard([window]()
    {
        window->generationPanel->GenerateAuto->setChecked(false);
    });
    const int top = requireProject()->segments()[requireProject()->currentSegment()]->rangeTop;
    QGraphicsScene *scene = guiState().rangeScene();
    auto send = [scene](QEvent::Type type, int x, Qt::MouseButton button)
    {
        QGraphicsSceneMouseEvent event(type);
        event.setScenePos(QPointF(x, 100));
        event.setButton(type == QEvent::GraphicsSceneMouseMove ? Qt::NoButton : button);
        event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(button));
        QApplication::sendEvent(scene, &event);
        Harness::processEvents();
    };
    send(QEvent::GraphicsSceneMousePress, top - 3, Qt::LeftButton);
    const int afterPress = requireProject()->segments()[requireProject()->currentSegment()]->rangeTop;
    QCOMPARE(keeper.asked(), 1);
    // The button is not held (no real mouse): moves without a button must not drag the line
    QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
    for (int x = top - 10; x >= top - 40; x -= 10)
    {
        move.setScenePos(QPointF(x, 100));
        move.setButtons(Qt::NoButton);
        QApplication::sendEvent(scene, &move);
        Harness::processEvents();
    }
    QCOMPARE(requireProject()->segments()[requireProject()->currentSegment()]->rangeTop, afterPress);
    QCOMPARE(keeper.asked(), 1);
    send(QEvent::GraphicsSceneMouseRelease, top - 40, Qt::LeftButton);
}

/**
 *
 * Each undo step records what made it, the slice and the time, for the undo
 * history panel.
 *
 **/
void TestEditing::undoStepsAreLabelled()
{
    const QDateTime started = QDateTime::currentDateTime().addSecs(-1);
    QString error;
    QVERIFY2(threeDDragProject(QStringLiteral("editing_undo_labels"), &error), qPrintable(error));
    auto newest = []()
    {
        return requireProject()->undoHistory().undoSteps().first();
    };
    QCOMPARE(requireProject()->undoHistory().undoSteps().last()->description, QStringLiteral("Start"));

    writeEverySlice(5);
    invokeSlot("undoTimer");
    dragStroke({QPoint(70, 50), QPoint(80, 55)}, false);
    QCOMPARE(newest()->description, QStringLiteral("Edited masks"));
    QCOMPARE(newest()->slice, 5);
    QVERIFY(newest()->created >= started && newest()->created <= QDateTime::currentDateTime());

    Harness::gotoSlice(6);
    QCOMPARE(newest()->description, QStringLiteral("Go to slice 7"));
    QCOMPARE(newest()->slice, 6);
    QVERIFY(requireProject()->undoHistory().undoSteps()[1]->fileNumber >= 0); // the move, folded into the row

    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    QVERIFY2(newest()->description.startsWith(QStringLiteral("3D stroke (")), qPrintable(newest()->description));
    QVERIFY2(newest()->description.contains(QString::number(newest()->otherSlices.count())), qPrintable(newest()->description));

    // A curve command is one step, named after it; a command that changes nothing stores none
    invokeSlot("on_Curve_Add_pressed");
    drawNodes(requireProject()->curveCount() - 1, {QPoint(20, 20), QPoint(60, 22), QPoint(40, 60)});
    selectOnly(requireProject()->curves(), {requireProject()->curveCount() - 1});
    selectSlices({1, 2});
    invokeSlot("on_actionCopy_from_current_slice_to_selected_triggered");
    QCOMPARE(newest()->description, QStringLiteral("Copy curves to selected slices"));
    QVERIFY(!newest()->curveChanges.isEmpty());
    const int steps = requireProject()->undoHistory().undoSteps().count();
    invokeSlot("on_actionCopy_from_current_slice_to_selected_triggered");
    QCOMPARE(requireProject()->undoHistory().undoSteps().count(), steps);

    g_mainWindow->resetUndo();
    QCOMPARE(requireProject()->undoHistory().undoSteps().count(), 1);
    QCOMPARE(newest()->description, QStringLiteral("Start"));
}

namespace
{
/// The labels of the undo history panel's rows, top to bottom; the current row is marked with a *
QStringList panelLabels()
{
    UndoHistoryPanel *panel = g_mainWindow->undoHistoryPanel();
    panel->refresh();
    QStringList labels;
    for (const UndoHistoryPanel::Row &row : UndoHistoryPanel::rows(requireProject()->undoHistory()))
    {
        const QString kind = row.kind == UndoHistoryPanel::Row::Kind::Redo ? QStringLiteral("redo ") : QString();
        labels << kind + row.label + (row.current ? QStringLiteral(" *") : QString());
    }
    return labels;
}

/// Selects row @p index of the panel's list and clicks Restore
void clickRestore(int index)
{
    UndoHistoryPanel *panel = g_mainWindow->undoHistoryPanel();
    panel->list()->setCurrentRow(index);
    QVERIFY(panel->restoreButton()->isEnabled());
    QTest::mouseClick(panel->restoreButton(), Qt::LeftButton);
}

/// A project on slice 5 whose undo history starts now
bool undoPanelProject(const QString &name, QString *error)
{
    if (!threeDDragProject(name, error)) return false;
    writeEverySlice(5);
    invokeSlot("undoTimer");
    g_mainWindow->resetUndo();
    return true;
}
}

/**
 *
 * The undo history panel lists one row per Undo press (a slice change shares
 * the row of the step it starts) and restores any of them: an undo row is
 * undone with every later change, a redo row redone with every earlier one.
 * The slices then hold what as many Undo or Redo presses would give.
 *
 **/
void TestEditing::undoHistoryPanelRestoresSteps()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_panel"), &error), qPrintable(error));
    const QStringList start = sliceFiles();
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    const QStringList afterA = sliceFiles();
    dragStroke({QPoint(60, 60), QPoint(70, 62)}, false);
    const QStringList afterB = sliceFiles();
    Harness::gotoSlice(6);
    dragStroke({QPoint(40, 70), QPoint(50, 72)}, false);
    const QStringList afterC = sliceFiles();
    dragStroke({QPoint(20, 30), QPoint(32, 34), QPoint(44, 30)}, true);
    const QStringList afterD = sliceFiles();
    QVERIFY(afterD != afterC && afterC != afterB && afterB != afterA && afterA != start);

    QStringList labels = panelLabels();
    QCOMPARE(labels.count(), 6);
    QCOMPARE(labels.mid(0, 5), QStringList({QStringLiteral("Start"), QStringLiteral("Edited masks"), QStringLiteral("Edited masks"),
                                            QStringLiteral("Go to slice 7"), QStringLiteral("Edited masks")}));
    QVERIFY2(labels[5].startsWith(QStringLiteral("3D stroke (")) && labels[5].endsWith(QStringLiteral(" *")), qPrintable(labels[5]));
    QCOMPARE(g_mainWindow->undoHistoryPanel()->list()->count(), 6);
    QVERIFY(g_mainWindow->undoHistoryPanel()->summaryText().contains(QStringLiteral("Undo steps: 5\nRedo steps: 0")));
    QVERIFY(g_mainWindow->undoHistoryPanel()->summaryText().contains(
                QStringLiteral("Memory used: ") + QLocale().formattedDataSize(requireProject()->undoHistory().totalSize())));

    // The start cannot be restored
    g_mainWindow->undoHistoryPanel()->list()->setCurrentRow(0);
    QVERIFY(!g_mainWindow->undoHistoryPanel()->restoreButton()->isEnabled());

    // Restore B: B, the slice change, C and D are undone
    clickRestore(2);
    QVERIFY2(sliceFiles() == afterA, "restoring B gives the files after A");
    QCOMPARE(requireProject()->currentFile(), 5);
    labels = panelLabels();
    QCOMPARE(labels.mid(0, 2), QStringList({QStringLiteral("Start"), QStringLiteral("Edited masks *")}));
    QCOMPARE(labels.count(), 6);
    QCOMPARE(labels[2], QStringLiteral("redo Edited masks"));
    QVERIFY(g_mainWindow->undoHistoryPanel()->summaryText().contains(QStringLiteral("Undo steps: 1\nRedo steps: 4")));

    // Redo up to and including C
    clickRestore(4);
    QVERIFY2(sliceFiles() == afterC, "restoring the redo row of C");
    QCOMPARE(requireProject()->currentFile(), 6);
    // And D, the last
    clickRestore(5);
    QVERIFY2(sliceFiles() == afterD, "restoring the redo row of D");
    QVERIFY(panelLabels().last().endsWith(QStringLiteral(" *")));

    // Back to the start: restore A
    clickRestore(1);
    QVERIFY2(sliceFiles() == start, "restoring A gives the start");
    QCOMPARE(panelLabels().first(), QStringLiteral("Start *"));
    // Double-clicking a redo row restores it too
    QListWidget *list = g_mainWindow->undoHistoryPanel()->list();
    list->scrollToItem(list->item(list->count() - 1));
    const QRect lastRow = list->visualItemRect(list->item(list->count() - 1));
    QVERIFY(list->viewport()->rect().contains(lastRow.center()));
    // A real double-click presses first: the view reports a double-click only on the row pressed
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, lastRow.center());
    QTest::mouseDClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, lastRow.center());
    QVERIFY2(sliceFiles() == afterD, "double-clicking the last redo row");
}

/**
 *
 * Curve commands are steps like any other in the panel, named after the
 * command. Restoring past them asks nothing and puts back the curves on every
 * slice; restoring the last redo row brings the commands back.
 *
 **/
void TestEditing::undoHistoryPanelRestoresCurveCommands()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_panel_curves"), &error), qPrintable(error));
    invokeSlot("on_Curve_Add_pressed");
    drawNodes(0, {QPoint(20, 20), QPoint(70, 22), QPoint(72, 60)});
    const QStringList drawn = curveState();
    selectOnly(requireProject()->curves(), {0});
    selectSlices({1, 2, 3});
    invokeSlot("on_actionCopy_from_current_slice_to_selected_triggered");
    selectSlices({2});
    invokeSlot("on_actionRemove_selected_curves_from_selected_slices_triggered");
    const QStringList end = curveState();
    QVERIFY(end != drawn);
    QStringList labels = panelLabels();
    QCOMPARE(labels.mid(labels.count() - 2), QStringList({QStringLiteral("Copy curves to selected slices"),
                                                          QStringLiteral("Remove curves from selected slices *")}));
    const int messages = DialogResponder::instance()->messages().count();

    clickRestore(static_cast<int>(labels.indexOf(QStringLiteral("Copy curves to selected slices"))));
    QCOMPARE(curveState(), drawn);
    labels = panelLabels();
    QCOMPARE(labels.last(), QStringLiteral("redo Remove curves from selected slices"));
    clickRestore(static_cast<int>(labels.count() - 1));
    QCOMPARE(curveState(), end);
    QCOMPARE(DialogResponder::instance()->messages().count(), messages); //nothing asked
    QVERIFY(DialogResponder::instance()->unexpectedDialogs().isEmpty());
}

void TestEditing::undoHistoryPanelClearsHistory_data()
{
    QTest::addColumn<bool>("accept");
    QTest::newRow("accept") << true;
    QTest::newRow("cancel") << false;
}

/// Clear History asks first, then leaves only the current state as the start
void TestEditing::undoHistoryPanelClearsHistory()
{
    QFETCH(bool, accept);
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_panel_clear_%1").arg(accept), &error), qPrintable(error));
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    dragStroke({QPoint(60, 60), QPoint(70, 62)}, false);
    invokeSlot("undo");
    const QStringList files = sliceFiles();
    const QStringList labelsBefore = panelLabels();
    QCOMPARE(labelsBefore.count(), 3);

    int asked = 0;
    DialogResponder::instance()->pushHandler([&asked, accept](QWidget *widget)
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (!box) return false;
        asked++;
        box->button(accept ? QMessageBox::Yes : QMessageBox::No)->click();
        return true;
    });
    QTest::mouseClick(g_mainWindow->undoHistoryPanel()->clearButton(), Qt::LeftButton);
    QCOMPARE(asked, 1);
    QVERIFY2(sliceFiles() == files, "clearing the history changes no slice");
    if (accept)
    {
        QCOMPARE(panelLabels(), QStringList({QStringLiteral("Start *")}));
        QVERIFY(g_mainWindow->undoHistoryPanel()->summaryText().contains(QStringLiteral("Undo steps: 0\nRedo steps: 0")));
        QVERIFY(!g_mainWindow->actionUndo->isEnabled());
        QVERIFY(!g_mainWindow->actionRedo->isEnabled());
    }
    else
    {
        QCOMPARE(panelLabels(), labelsBefore);
    }
}

/**
 *
 * A history whose oldest step is a slice change on its own (trimming no
 * longer leaves one, see trimNeverLeavesASliceChangeOldest, so the test
 * deletes steps directly): the panel starts at the slice it went to, with
 * every other row restorable.
 *
 **/
void TestEditing::undoHistoryPanelStartsAtATrimmedSliceChange()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_panel_trimmed"), &error), qPrintable(error));
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    Harness::gotoSlice(6);
    dragStroke({QPoint(40, 70), QPoint(50, 72)}, false);
    ProjectUndoHistory &history = requireProject()->undoHistory();
    while (history.undoSteps().last()->fileNumber < 0) history.deleteOldestUndo();
    QCOMPARE(history.undoSteps().count(), 3); // the edit on slice 7, its start, the slice change

    QCOMPARE(panelLabels(), QStringList({QStringLiteral("Go to slice 7"), QStringLiteral("Edited masks *")}));
    for (const UndoHistoryPanel::Row &row : UndoHistoryPanel::rows(history))
    {
        QVERIFY2(row.kind == UndoHistoryPanel::Row::Kind::Start || row.target, qPrintable(row.label));
    }
    QVERIFY(g_mainWindow->undoHistoryPanel()->summaryText().contains(QStringLiteral("Undo steps: 1\nRedo steps: 0")));
}

/**
 *
 * Trimming to the undo memory limit never leaves a slice change as the
 * oldest step. Undo takes a slice change and the start step after it as one
 * press, so undoing through such an oldest step emptied the undo list (on
 * the slice before), and the next edit could not be undone. Here the limit
 * is set to exactly what the three newest steps hold (the edit, the start
 * step on the new slice, the slice change), as an older, larger step can
 * leave it: the slice change goes too, and Undo stays on the new slice.
 *
 **/
void TestEditing::trimNeverLeavesASliceChangeOldest()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_trim_slice_change"), &error), qPrintable(error));
    ProjectUndoHistory &history = requireProject()->undoHistory();
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    const qint64 beforeMove = history.totalSize();
    Harness::gotoSlice(6);
    const QStringList loaded = sliceFiles();
    dragStroke({QPoint(40, 70), QPoint(50, 72)}, false);
    const QStringList edited = sliceFiles();
    QVERIFY(edited != loaded);
    QCOMPARE(history.undoSteps().at(2)->fileNumber, 5); // the slice change from slice 6 (index 5)
    history.trimToMemoryLimit(history.totalSize() - beforeMove);
    QVERIFY2(history.undoSteps().last()->fileNumber < 0, "the oldest step left is not a slice change");

    invokeSlot("undo");
    QCOMPARE(requireProject()->currentFile(), 6);
    QCOMPARE(sliceFiles(), loaded);
    QVERIFY2(!history.undoSteps().isEmpty(), "the undo list is not emptied");
    invokeSlot("undo"); // nothing older is kept: stays on slice 7 (index 6) as loaded
    QCOMPARE(requireProject()->currentFile(), 6);
    QCOMPARE(sliceFiles(), loaded);
    QVERIFY(!history.undoSteps().isEmpty());

    invokeSlot("redo");
    QCOMPARE(sliceFiles(), edited);
    dragStroke({QPoint(60, 30), QPoint(70, 32)}, false);
    QVERIFY(sliceFiles() != edited);
    invokeSlot("undo"); // the edit after them can be undone
    QCOMPARE(sliceFiles(), edited);
}

/**
 *
 * A grey image's rows are padded to a multiple of four bytes, and the padding
 * is never written: a copy from the compressed slice cache or a file gets
 * other bytes there. A command step compares pixels only, so Generate repeated
 * with the same settings stores no step when only the padding differs. It
 * used to compare the padding too, and with cache compression on
 * generateOverSlicesIsOneUndoStep failed about half the time.
 *
 **/
void TestEditing::greyRowPaddingIsNotAChange()
{
    QString error;
    QVERIFY2(freshProject(QStringLiteral("editing_grey_padding"), &error), qPrintable(error));
    const ProjectGeometry geometry = requireProject()->geometry();
    QVERIFY2(geometry.fwidth4 > geometry.fwidth, "the test slices need padded rows");
    requireProject()->segments()[0]->linPercent[0] += 40; //so the first Generate changes something
    Harness::pressGenerate(0);
    invokeSlot("undoTimer");
    const QStringList files = sliceFiles();
    const int stepsBefore = undoStepCount();

    // Other padding in the current slice's grey image, saved to the cache as an edit would be
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        QImage *grey = requireProject()->greyArrays()[requireProject()->currentSegment()];
        for (int y = 0; y < grey->height(); y++)
        {
            uchar *row = grey->scanLine(y);
            for (int x = geometry.fwidth; x < grey->bytesPerLine(); x++) row[x] = uchar(row[x] + 77);
        }
    }
    requireProject()->segments()[requireProject()->currentSegment()]->dirty = true;
    Harness::pressGenerate(0); //the same settings: the pixels come out the same
    invokeSlot("undoTimer");
    QCOMPARE(undoStepCount(), stepsBefore);
    QCOMPARE(sliceFiles(), files);
}

/**
 *
 * Restore stores edits not yet in a step first: restoring an undo row undoes
 * them too (and they can be redone); after an Undo, new edits clear the redo
 * steps, so restoring a redo row then does nothing and keeps the edits.
 *
 **/
void TestEditing::undoHistoryPanelRestoreStoresEditsFirst()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_panel_unstored"), &error), qPrintable(error));
    UndoHistoryPanel *panel = g_mainWindow->undoHistoryPanel();
    const QStringList start = sliceFiles();
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    const QStringList afterA = sliceFiles();
    panel->refresh();
    dragStroke({QPoint(60, 60), QPoint(70, 62)}, false, false); // not stored yet
    const QStringList afterE = sliceFiles();
    QVERIFY(afterE != afterA);

    QVERIFY(panel->restoreRow(1)); // A, from rows drawn before the unstored edit
    QVERIFY2(sliceFiles() == start, "the unstored edit is undone with A");
    QCOMPARE(panelLabels(), QStringList({QStringLiteral("Start *"), QStringLiteral("redo Edited masks"), QStringLiteral("redo Edited masks")}));
    QVERIFY(panel->restoreRow(2));
    QVERIFY2(sliceFiles() == afterE, "redoing the stored edit");

    // Undo, edit without storing, then try to redo: the edit wins
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == afterA, "Undo");
    panel->refresh();
    QCOMPARE(panel->list()->count(), 3);
    dragStroke({QPoint(40, 70), QPoint(50, 72)}, false, false);
    const QStringList afterF = sliceFiles();
    QVERIFY(!panel->restoreRow(2));
    QVERIFY2(sliceFiles() == afterF, "the new edit stays");
    QCOMPARE(panelLabels(), QStringList({QStringLiteral("Start"), QStringLiteral("Edited masks"), QStringLiteral("Edited masks *")}));

    // Rows drawn before the history changed are not used: Restore redraws and does nothing.
    // The step is stored without running the event loop, so the panel's own refresh cannot redraw first
    dragStroke({QPoint(80, 20), QPoint(90, 22)}, false, false);
    panel->refresh();
    g_mainWindow->makeUndo(QString());
    const QStringList afterG = sliceFiles();
    QVERIFY(!panel->restoreRow(1));
    QVERIFY2(sliceFiles() == afterG, "a stale row restores nothing");
    QCOMPARE(panel->list()->count(), 4);
}

/**
 *
 * What Undo and Redo do with edits not yet stored as a step:
 * - Undo stores them as a step and undoes that step. Like any edit, they
 *   end the redo steps there were: Redo then puts back only the edits.
 *   (Undo used to keep the old redo steps, and a second Redo put back the
 *   older step as it was stored, silently dropping the edits.)
 * - Redo does the same: it stores them as a step, which ends the redo
 *   steps, so there is nothing left to redo and the edits stay. (Redo used
 *   to drop them: the slice became the step redone.)
 *
 **/
void TestEditing::undoAndRedoWithUnstoredEdits()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_unstored"), &error), qPrintable(error));
    const QStringList start = sliceFiles();
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    const QStringList afterE1 = sliceFiles();

    // Undo with unstored edits
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == start, "Undo of E1");
    dragStroke({QPoint(60, 60), QPoint(70, 62)}, false, false);
    const QStringList afterP = sliceFiles();
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == start, "Undo stores the unstored edit and undoes it");
    QCOMPARE(requireProject()->undoHistory().redoSteps().count(), 1);
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterP, "Redo: the edit");
    QVERIFY(!g_mainWindow->actionRedo->isEnabled());
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterP, "nothing more to redo: E1 was dropped by the edit");
    QVERIFY(afterP != afterE1);

    // Redo with unstored edits
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == start, "back to the start");
    dragStroke({QPoint(40, 70), QPoint(50, 72)}, false, false);
    const QStringList afterQ = sliceFiles();
    QVERIFY(afterQ != start);
    invokeSlot("redo");
    QVERIFY2(sliceFiles() == afterQ, "Redo stores the unstored edit and keeps it");
    QCOMPARE(requireProject()->undoHistory().redoSteps().count(), 0);
    QVERIFY(!g_mainWindow->actionRedo->isEnabled());
    QVERIFY(g_mainWindow->actionUndo->isEnabled());
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == start, "Undo takes the stored edit back");
}

/**
 *
 * Redo when the next step is a slice change and there are edits not yet
 * stored: Redo stores the edits, which ends the redo steps, and stays on the
 * slice. (Redo used to move slice, whose undo timer stored the edits and
 * emptied the redo list, then took a step from the empty list.)
 *
 **/
void TestEditing::redoAcrossASliceChangeWithUnstoredEdits()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_redo_unstored_move"), &error), qPrintable(error));
    const QStringList start = sliceFiles();
    Harness::gotoSlice(6);
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    invokeSlot("undo");
    invokeSlot("undo");
    QCOMPARE(requireProject()->currentFile(), 5);
    QVERIFY(requireProject()->undoHistory().redoSteps().count() >= 2);
    QVERIFY(requireProject()->undoHistory().redoSteps().first()->fileNumber >= 0); // the slice change is next
    dragStroke({QPoint(60, 60), QPoint(70, 62)}, false, false); // not stored yet
    const QStringList painted = sliceFiles();
    invokeSlot("redo");
    QCOMPARE(requireProject()->currentFile(), 5);
    QCOMPARE(requireProject()->undoHistory().redoSteps().count(), 0);
    QVERIFY2(sliceFiles() == painted, "the edit is kept");
    QVERIFY(!g_mainWindow->actionRedo->isEnabled());
    invokeSlot("undo");
    QCOMPARE(requireProject()->currentFile(), 5);
    QVERIFY2(sliceFiles() == start, "Undo takes the stored edit back");
}

/**
 *
 * An undo step keeps only what changed since the step before, not a copy of
 * the slice: the start of the history and a slice change cost next to
 * nothing, a small brush stroke a small part of a slice. (Each step used to
 * copy the masks, locks and every segment's grey data: 14.6 MiB a step on a
 * large dataset, whatever it held.)
 *
 **/
void TestEditing::undoStepsStoreOnlyChanges()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_changes_only"), &error), qPrintable(error));
    qint64 sliceBytes = 0;
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        sliceBytes = requireProject()->masks().size() + requireProject()->locks().size();
        for (const QImage *grey : requireProject()->greyArrays()) sliceBytes += grey->sizeInBytes();
    }
    const QList<ProjectUndoHistory::Step> &steps = requireProject()->undoHistory().undoSteps();
    auto report = [sliceBytes](const QString &what, qint64 bytes)
    {
        qInfo("%s: %lld bytes (a slice is %lld)", qPrintable(what), bytes, sliceBytes);
        return bytes * 10 < sliceBytes;
    };
    QVERIFY(report(QStringLiteral("start"), steps.first()->dataSize()));

    dragStroke({QPoint(20, 20), QPoint(24, 22)}, false);
    QCOMPARE(steps.first()->description, QStringLiteral("Edited masks"));
    QVERIFY(report(QStringLiteral("small stroke"), steps.first()->dataSize()));

    Harness::gotoSlice(6);
    QVERIFY(report(QStringLiteral("arriving on slice 7"), steps[0]->dataSize()));
    QVERIFY(report(QStringLiteral("the slice change"), steps[1]->dataSize()));

    // And Undo still goes all the way back
    const QStringList files = sliceFiles();
    QVERIFY(!files.isEmpty());
    invokeSlot("undo");
    invokeSlot("undo");
    QCOMPARE(requireProject()->currentFile(), 5);
    QCOMPARE(requireProject()->undoHistory().undoSteps().count(), 1);
}

/**
 *
 * A step's pixel change is applied only to the state it was made from: if
 * the undo history's pixel baseline is not of the current slice (a path that
 * changed the slice without recording it), Undo leaves the pixels alone and
 * warns, rather than turning the slice into garbage that would be saved.
 *
 **/
void TestEditing::undoSkipsChangesWithoutAPixelBaseline()
{
    QString error;
    QVERIFY2(undoPanelProject(QStringLiteral("editing_undo_no_baseline"), &error), qPrintable(error));
    dragStroke({QPoint(20, 20), QPoint(30, 22)}, false);
    const QStringList afterA = sliceFiles();
    requireProject()->undoHistory().pixelBaseline().slice = 3;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Undo: no pixel baseline for slice")));
    invokeSlot("undo");
    QVERIFY2(sliceFiles() == afterA, "the pixels are left as they were");
}

namespace
{
/// WCAG relative luminance of a colour
double relativeLuminance(QColor colour)
{
    auto channel = [](double value)
    {
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(colour.redF()) + 0.7152 * channel(colour.greenF()) + 0.0722 * channel(colour.blueF());
}

/// WCAG contrast ratio of two colours (1 to 21)
double contrastRatio(QColor first, QColor second)
{
    const double firstLuminance = relativeLuminance(first);
    const double secondLuminance = relativeLuminance(second);
    return (qMax(firstLuminance, secondLuminance) + 0.05) / (qMin(firstLuminance, secondLuminance) + 0.05);
}

/**
 *
 * The lowest contrast between the outline of an icon and any of the backgrounds.
 * The outline is every pixel at least half opaque that touches a pixel less than
 * half opaque, or the edge: what shows the icon's shape against what is behind it.
 * Colours inside the icon only need to differ from their neighbours.
 *
 **/
double lowestOutlineContrast(const QImage &icon, const QList<QColor> &backgrounds, QString *worst)
{
    const QImage image = icon.convertToFormat(QImage::Format_ARGB32);
    auto clear = [&image](int x, int y)
    {
        return x < 0 || y < 0 || x >= image.width() || y >= image.height() || qAlpha(image.pixel(x, y)) < 128;
    };
    double lowest = 21.0;
    for (int y = 0; y < image.height(); y++)
    {
        for (int x = 0; x < image.width(); x++)
        {
            if (clear(x, y) || !(clear(x - 1, y) || clear(x + 1, y) || clear(x, y - 1) || clear(x, y + 1)))
            {
                continue;
            }
            const QColor colour = QColor::fromRgb(image.pixel(x, y));
            for (const QColor &background : backgrounds)
            {
                const double ratio = contrastRatio(colour, background);
                if (ratio < lowest)
                {
                    lowest = ratio;
                    *worst = QStringLiteral("%1 on %2 at (%3, %4)").arg(colour.name(), background.name()).arg(x).arg(y);
                }
            }
        }
    }
    return lowest;
}
}

/**
 *
 * The icons of the editing modes, Undo and Redo (menus and toolbar) stand out from
 * every background they can sit on, in both themes: at least 4.5:1 (WCAG AA) where
 * an icon meets its background. The backgrounds are the menu, menu bar and toolbar,
 * the hovered toolbar button and the highlighted menu item or checked button
 * (stylesheet_light.qss, stylesheet_dark.qss, CustomStyleTheme's palettes).
 * The icons must follow a live theme switch.
 *
 **/
void TestEditing::actionIconsContrastWithTheme()
{
    MainWindow *window = Harness::window();
    QSettings themeSettings(QStringLiteral("Palaeoware"), QStringLiteral("SPIERS"));
    const QVariant savedTheme = themeSettings.value(QStringLiteral("Theme"));
    const ThemeMode startMode = CustomStyleTheme::currentApplicationMode();
    auto restore = qScopeGuard([&]()
    {
        CustomStyleTheme::applyToApplication(startMode);
        QSettings settings(QStringLiteral("Palaeoware"), QStringLiteral("SPIERS"));
        if (savedTheme.isValid())
        {
            settings.setValue(QStringLiteral("Theme"), savedTheme);
        }
        else
        {
            settings.remove(QStringLiteral("Theme"));
        }
    });

    const QList<QPair<QString, QAction *>> actions =
    {
        {QStringLiteral("Brighten"), window->actionBright},
        {QStringLiteral("Segment"), window->actionSegment},
        {QStringLiteral("Recalc"), window->actionRecalc},
        {QStringLiteral("Curve"), window->actionCurve},
        {QStringLiteral("Lock"), window->actionLock},
        {QStringLiteral("Mask"), window->actionMask},
        {QStringLiteral("Undo"), window->actionUndo},
        {QStringLiteral("Redo"), window->actionRedo}
    };
    const QList<QPair<ThemeMode, QList<QColor>>> themes =
    {
        // Menu, menu bar and toolbar, hovered button, highlighted item or checked button
        {ThemeMode::Light, {QColor(0xFA, 0xFA, 0xFA), QColor(0xF0, 0xF0, 0xF0), QColor(0xE0, 0xE0, 0xE0), QColor(0xD6, 0xE6, 0xF7)}},
        {ThemeMode::Dark, {QColor(0x2E, 0x2E, 0x2E), QColor(0x28, 0x28, 0x28), QColor(0x38, 0x38, 0x38), QColor(0x1F, 0x47, 0x88)}}
    };
    QStringList failures;
    for (const auto &theme : themes)
    {
        CustomStyleTheme::applyToApplication(theme.first);
        QCoreApplication::processEvents();
        const QString themeName = theme.first == ThemeMode::Light ? QStringLiteral("light") : QStringLiteral("dark");
        for (const auto &action : actions)
        {
            const QIcon icon = action.second->icon();
            QVERIFY2(!icon.isNull(), qPrintable(action.first));
            for (int size : {16, 24, 32})
            {
                QString worst;
                const QImage image = icon.pixmap(QSize(size, size)).toImage();
                QVERIFY2(qAlpha(image.convertToFormat(QImage::Format_ARGB32).pixel(0, 0)) == 0,
                         qPrintable(action.first + QStringLiteral(": the icon's corner is transparent")));
                const double lowest = lowestOutlineContrast(image, theme.second, &worst);
                if (lowest < 4.5)
                {
                    failures.append(QStringLiteral("%1 theme, %2 icon at %3 px: %4:1 (%5)")
                                    .arg(themeName, action.first).arg(size).arg(lowest, 0, 'f', 2).arg(worst));
                }
            }
        }
    }
    QVERIFY2(failures.isEmpty(), qPrintable(failures.join(QStringLiteral("\n"))));
}

/**
 *
 * A checked menu item shows that it is checked, in both themes: a tick for a
 * check box item, a dot for one of a group, and a frame round the icon for an
 * item with an icon (the editing modes in the Mode menu). Each item is drawn
 * unchecked and checked; what changes must reach 4.5:1 against the menu.
 *
 **/
void TestEditing::checkedMenuItemsShowAMark()
{
    MainWindow *window = Harness::window();
    QSettings themeSettings(QStringLiteral("Palaeoware"), QStringLiteral("SPIERS"));
    const QVariant savedTheme = themeSettings.value(QStringLiteral("Theme"));
    const ThemeMode startMode = CustomStyleTheme::currentApplicationMode();
    auto restore = qScopeGuard([&]()
    {
        CustomStyleTheme::applyToApplication(startMode);
        QSettings settings(QStringLiteral("Palaeoware"), QStringLiteral("SPIERS"));
        if (savedTheme.isValid())
        {
            settings.setValue(QStringLiteral("Theme"), savedTheme);
        }
        else
        {
            settings.remove(QStringLiteral("Theme"));
        }
    });

    const QList<QPair<ThemeMode, QColor>> themes =
    {
        {ThemeMode::Light, QColor(0xFA, 0xFA, 0xFA)},
        {ThemeMode::Dark, QColor(0x2E, 0x2E, 0x2E)}
    };
    QStringList failures;
    for (const auto &theme : themes)
    {
        CustomStyleTheme::applyToApplication(theme.first);
        QCoreApplication::processEvents();
        const QString themeName = theme.first == ThemeMode::Light ? QStringLiteral("light") : QStringLiteral("dark");

        QMenu menu;
        QAction *plain = menu.addAction(QStringLiteral("Check box item"));
        plain->setCheckable(true);
        QActionGroup group(&menu);
        group.setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
        QAction *radio = menu.addAction(QStringLiteral("Group item"));
        radio->setCheckable(true);
        group.addAction(radio);
        QAction *withIcon = menu.addAction(window->actionMask->icon(), QStringLiteral("Item with an icon"));
        withIcon->setCheckable(true);
        const QList<QPair<QString, QAction *>> items =
        {
            {QStringLiteral("check box item"), plain},
            {QStringLiteral("group item"), radio},
            {QStringLiteral("item with an icon"), withIcon}
        };
        menu.ensurePolished();
        menu.adjustSize();
        const QImage unchecked = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        for (const auto &item : items)
        {
            item.second->setChecked(true);
        }
        const QImage checked = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(checked.size(), unchecked.size());
        const qreal ratio = checked.devicePixelRatio();

        for (const auto &item : items)
        {
            const QRect area = menu.actionGeometry(item.second);
            double best = 0.0;
            for (int y = qRound(area.top() * ratio); y < qRound((area.bottom() + 1) * ratio) && y < checked.height(); y++)
            {
                for (int x = qRound(area.left() * ratio); x < qRound((area.right() + 1) * ratio) && x < checked.width(); x++)
                {
                    if (checked.pixel(x, y) != unchecked.pixel(x, y))
                    {
                        best = qMax(best, contrastRatio(QColor(checked.pixel(x, y)), theme.second));
                    }
                }
            }
            if (best < 4.5)
            {
                failures.append(QStringLiteral("%1 theme, %2: checked mark %3:1").arg(themeName, item.first).arg(best, 0, 'f', 2));
            }
        }
    }
    QVERIFY2(failures.isEmpty(), qPrintable(failures.join(QStringLiteral("\n"))));
}
