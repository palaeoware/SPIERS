/**
 * @file
 * Header: Opt-in tests on large real datasets, covering the manual GUI smoke checklist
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
#include "project/mask.h"
#include "gui/dialogs/progressdialog.h"
#include "processing/curves.h"
#include "gui/dialogs/deletemaskdialog.h"
#include "app/guistate.h"
#include "editcoretests.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "ml/mlfeaturepresets.h"
#include "ml/mlinterface.h"
#include "project/segment.h"
#include "gui/views/slicescene.h"
#include "gui/views/previewwidget.h"
#include "statedump.h"
#include "testharness.h"
#include "undo/undo.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsSceneMouseEvent>
#include <QInputDialog>
#include <QListWidget>
#include <QProcess>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>

namespace
{

const int LONG_TIMEOUT_MS = 20 * 60 * 1000;

/**
 *
 * Folder holding the datasets (SPIERS_REALDATA_DIR), or empty if not set.
 *
 **/
QString realDataDir()
{
    return QDir::fromNativeSeparators(qEnvironmentVariable("SPIERS_REALDATA_DIR"));
}

/**
 *
 * Mirror every dataset folder (each subfolder whose name does not start with
 * an underscore) into <dir>/_work with robocopy /MIR, so every run starts
 * from the same files and the originals are never written. After the first
 * run only changed files are copied.
 *
 **/
bool mirrorDatasets(const QString &root, QString *errorMessage)
{
    const QStringList folders = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &folder : folders)
    {
        if (folder.startsWith(QLatin1Char('_')))
        {
            continue;
        }
        QElapsedTimer timer;
        timer.start();
        QProcess robocopy;
        robocopy.start(QStringLiteral("robocopy"),
                       {QDir::toNativeSeparators(root + QLatin1Char('/') + folder),
                        QDir::toNativeSeparators(root + QStringLiteral("/_work/") + folder),
                        QStringLiteral("/MIR"), QStringLiteral("/NJH"), QStringLiteral("/NJS"), QStringLiteral("/NP"),
                        QStringLiteral("/NFL"), QStringLiteral("/NDL"), QStringLiteral("/R:1"), QStringLiteral("/W:1"), QStringLiteral("/MT:8")});
        if (!robocopy.waitForFinished(LONG_TIMEOUT_MS) || robocopy.exitCode() >= 8)
        {
            *errorMessage = QStringLiteral("robocopy of %1 failed (exit %2)").arg(folder).arg(robocopy.exitCode());
            return false;
        }
        qInfo().noquote() << QStringLiteral("mirrored %1 in %2 s").arg(folder).arg(timer.elapsed() / 1000.0, 0, 'f', 1);
    }
    return true;
}

/**
 *
 * The .spe files of the mirrored datasets (backup folders left out).
 *
 **/
QStringList findProjects(const QString &workRoot)
{
    QStringList result;
    QDirIterator iterator(workRoot, {QStringLiteral("*.spe")}, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext())
    {
        const QString path = iterator.next();
        if (!path.contains(QStringLiteral("_spe_backups")))
        {
            result.append(path);
        }
    }
    result.sort();
    return result;
}

/**
 *
 * Send a mouse event to the editing scene, as a real click or drag would.
 *
 **/
void sendMouse(QEvent::Type type, const QPoint &point, Qt::MouseButton button, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QGraphicsSceneMouseEvent event(type);
    event.setScenePos(QPointF(point));
    event.setButton(button);
    event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::MouseButtons(button));
    event.setModifiers(modifiers);
    QCoreApplication::sendEvent(guiState().scene(), &event);
}

/**
 *
 * A stroke: hover to the first point, press, drag through the rest, release.
 * The scene acts on a press only where the pointer already is, as it always
 * is with a real mouse.
 *
 **/
void stroke(const QList<QPoint> &points, Qt::MouseButton button = Qt::LeftButton, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    sendMouse(QEvent::GraphicsSceneMouseMove, points.first(), Qt::NoButton, modifiers);
    sendMouse(QEvent::GraphicsSceneMousePress, points.first(), button, modifiers);
    for (int i = 1; i < points.count(); i++)
    {
        sendMouse(QEvent::GraphicsSceneMouseMove, points.at(i), button, modifiers);
    }
    sendMouse(QEvent::GraphicsSceneMouseRelease, points.last(), button, modifiers);
    Harness::processEvents();
}

/**
 *
 * Add a curve node as the user does: point at it, then choose Add new point
 * (a key shortcut) for the selected curve.
 *
 **/
void addCurveNode(const QPoint &point)
{
    sendMouse(QEvent::GraphicsSceneMouseMove, point, Qt::NoButton);
    Harness::window()->actionAdd_new_point->trigger();
    Harness::processEvents();
}

/**
 *
 * Select one curve in the curve list, as a click on it does; the list's
 * selection is what sets SelectedCurve.
 *
 **/
void selectCurve(int curve)
{
    QTreeWidget *tree = Harness::window()->curvesPanel->CurvesTreeWidget;
    tree->clearSelection();
    Harness::window()->curvesPanel->item(curve)->setSelected(true);
    Harness::processEvents();
}

/**
 *
 * A point at the given fractions of the working image.
 *
 **/
QPoint at(double fx, double fy)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    return QPoint(static_cast<int>(geometry.fwidth * fx), static_cast<int>(geometry.fheight * fy));
}

/**
 *
 * A short horizontal stroke centred on the given fractions of the image.
 *
 **/
QList<QPoint> strokeAt(double fx, double fy)
{
    QList<QPoint> points;
    for (int i = -3; i <= 3; i++)
    {
        points.append(at(fx, fy) + QPoint(i * 4, 0));
    }
    return points;
}

/**
 *
 * Check a checkable action to the given state through trigger(), as a click would.
 *
 **/
void setAction(QAction *action, bool checked)
{
    if (action->isChecked() != checked)
    {
        action->trigger();
    }
    Harness::processEvents();
}

void invoke(const char *slot)
{
    Harness::invokeWindowSlot(slot);
    Harness::processEvents();
}

/**
 *
 * Double-click a tree item, as the user would, waiting past the program's
 * 100 ms double-click guard first.
 *
 **/
void doubleClick(QTreeWidget *tree, QTreeWidgetItem *item, int column)
{
    Harness::processEvents(150);
    emit tree->itemDoubleClicked(item, column);
    Harness::processEvents();
}

void answerTextDialog(const QString &text)
{
    DialogResponder::instance()->pushHandler([text](QWidget *widget)
    {
        QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->setTextValue(text);
        dialog->accept();
        return true;
    });
}

void answerColourDialog(const QColor &colour)
{
    DialogResponder::instance()->pushHandler([colour](QWidget *widget)
    {
        QColorDialog *dialog = qobject_cast<QColorDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->setCurrentColor(colour);
        dialog->accept();
        return true;
    });
}

/**
 *
 * Select a range of slices in the slice list (the selection Generate uses).
 *
 **/
void selectSlices(int first, int last)
{
    QListWidget *list = Harness::window()->SliceSelectorList;
    list->clearSelection();
    for (int i = first; i <= last && i < list->count(); i++)
    {
        list->item(i)->setSelected(true);
    }
    Harness::processEvents();
}

/**
 *
 * The in-memory fingerprint of a slice, after moving to it.
 *
 **/
QString fingerprintOf(int slice)
{
    Harness::gotoSlice(slice);
    return Harness::currentSliceFingerprint();
}

QString sliceList(const QList<int> &slices)
{
    QStringList parts;
    for (int slice : slices)
    {
        parts.append(QString::number(slice));
    }
    return parts.join(QStringLiteral(", "));
}

/// Answers Yes to the next message box whose text starts with @p textStart (a question some datasets raise and others do not)
void answerYesTo(const QString &textStart)
{
    DialogResponder::instance()->pushHandler([textStart](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || !box->text().startsWith(textStart) || box->button(QMessageBox::Yes) == nullptr)
        {
            return false;
        }
        box->button(QMessageBox::Yes)->click();
        return true;
    });
}

QString seconds(const QElapsedTimer &timer)
{
    return QString::number(timer.elapsed() / 1000.0, 'f', 1) + QStringLiteral(" s");
}

}

/**
 *
 * Mirrors the datasets and opens each once, reporting its size. Skips the
 * whole suite when SPIERS_REALDATA_DIR is not set.
 *
 **/
void TestRealData::initTestCase()
{
    if (realDataDir().isEmpty())
    {
        QSKIP("set SPIERS_REALDATA_DIR to a folder of SPIERSedit datasets to run this suite");
    }
    QString error;
    QVERIFY2(mirrorDatasets(realDataDir(), &error), qPrintable(error));
    m_projects = findProjects(realDataDir() + QStringLiteral("/_work"));
    QVERIFY2(!m_projects.isEmpty(), "no .spe files found under SPIERS_REALDATA_DIR");

    int mostSegments = -1;
    int mostSlices = -1;
    for (const QString &project : m_projects)
    {
        QElapsedTimer timer;
        timer.start();
        QVERIFY2(Harness::openProject(project, &error), qPrintable(error));
        const ProjectGeometry geometry = requireProject()->geometry();
        const int slices = requireProject()->slices().fileCount;
        const int segments = requireProject()->segmentCount();
        qInfo().noquote() << QStringLiteral("%1: %2 slices, %3 x %4 working, %5 segments, %6 masks, %7 curves, %8 pixels/mm, %9 slices/mm, opened in %10")
                          .arg(QFileInfo(project).fileName()).arg(slices).arg(geometry.fwidth).arg(geometry.fheight).arg(segments)
                          .arg(requireProject()->maxUsedMask() + 1).arg(requireProject()->curveCount())
                          .arg(requireProject()->pixPerMM()).arg(requireProject()->slicePerMM()).arg(seconds(timer));
        // The main dataset has the most segments (fewest slices on a tie); the large one the most slices.
        if (segments > mostSegments || (segments == mostSegments && slices < requireProject()->slices().fileCount))
        {
            mostSegments = segments;
            m_main = project;
        }
        if (slices > mostSlices)
        {
            mostSlices = slices;
            m_large = project;
        }
    }
    qInfo().noquote() << QStringLiteral("main dataset %1, large dataset %2").arg(QFileInfo(m_main).fileName(), QFileInfo(m_large).fileName());
    m_exportRoot = realDataDir() + QStringLiteral("/_work/_exports");
    QDir(m_exportRoot).removeRecursively();
    QVERIFY(QDir().mkpath(m_exportRoot));
}

void TestRealData::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

bool TestRealData::openMain(QString *errorMessage)
{
    if (!Harness::openProject(m_main, errorMessage))
    {
        return false;
    }
    Harness::waitForPreviewIdle(LONG_TIMEOUT_MS);
    return true;
}

/**
 *
 * Checklist 1 and 2: open each dataset, then move through slices with the
 * slider, the spin box, the slice list and the q / a keys. A slice must show
 * the same data every time the editor comes back to it.
 *
 **/
void TestRealData::openAndNavigate()
{
    for (const QString &project : std::as_const(m_projects))
    {
        QString error;
        QVERIFY2(Harness::openProject(project, &error), qPrintable(error));
        MainWindow *window = Harness::window();
        const int count = requireProject()->slices().fileCount;
        const QList<int> slices = {0, count / 3, count - 1, count / 2, 1};

        QElapsedTimer timer;
        timer.start();
        QStringList first;
        for (int slice : slices)
        {
            first.append(fingerprintOf(slice));
        }
        for (int i = 0; i < slices.count(); i++)
        {
            // Slider (numbered from 1)
            window->SliderPos->setValue(slices.at(i) + 1);
            Harness::processEvents();
            QCOMPARE(requireProject()->currentFile(), slices.at(i));
            QCOMPARE(Harness::currentSliceFingerprint(), first.at(i));
            // Slice list
            window->SliceSelectorList->setCurrentRow(slices.at(i));
            Harness::processEvents();
            QCOMPARE(Harness::currentSliceFingerprint(), first.at(i));
        }
        // The spin box
        window->PosSpinBox->setValue(count / 2 + 1);
        Harness::processEvents();
        QCOMPARE(requireProject()->currentFile(), count / 2);
        QCOMPARE(Harness::currentSliceFingerprint(), first.at(3));

        // Fast scrolling through a run of slices
        for (int slice = 0; slice < qMin(count, 60); slice++)
        {
            window->PosSpinBox->setValue(slice + 1);
            QCoreApplication::processEvents();
        }
        Harness::processEvents();
        QCOMPARE(fingerprintOf(0), first.at(0));
        qInfo().noquote() << QStringLiteral("%1: navigation checks took %2").arg(QFileInfo(project).fileName(), seconds(timer));
    }
}

/**
 *
 * Checklist 3: every brush mode (brighten, mask, lock, segment, recalc), 2D and
 * 3D, square and round, through real mouse events on the scene. Each 2D stroke
 * must change the slice, Undo must restore it and Redo redo it; a stroke made
 * on one slice must still be there after moving away and back.
 *
 **/
void TestRealData::brushModesUndoRedo()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;
    invoke("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(requireProject()->maxUsedMask());
    requireProject()->setCurrentSegment(0);
    invoke("UndoTimer");

    struct Mode
    {
        QAction *action;
        const char *name;
    };
    const QList<Mode> modes =
    {
        {window->actionBright, "brighten"}, {window->actionMask, "mask"}, {window->actionLock, "lock"},
        {window->actionSegment, "segment"}, {window->actionRecalc, "recalc"},
    };

    int column = 0;
    for (bool threeD : {false, true})
    {
        for (bool square : {true, false})
        {
            setAction(window->action3D_Brush, threeD);
            setAction(window->actionSquare, square);
            QMetaObject::invokeMethod(window, "BrushChanged", Qt::DirectConnection, Q_ARG(int, 9));
            for (const Mode &mode : modes)
            {
                const int slice = (count / 4 + column * 7) % count;
                Harness::gotoSlice(slice);
                setAction(mode.action, true);
                const QString label = QStringLiteral("%1 %2 %3 on slice %4").arg(QLatin1String(mode.name), threeD ? QStringLiteral("3D") : QStringLiteral("2D"),
                                      square ? QStringLiteral("square") : QStringLiteral("round")).arg(slice);
                invoke("UndoTimer");
                const QString before = Harness::currentSliceFingerprint();
                const double fx = 0.2 + 0.06 * (column % 10);
                const double fy = 0.3 + 0.1 * (column / 10);
                // Recalc regenerates from the source, so brighten the spot first to give it something to recalculate.
                if (mode.action == window->actionRecalc)
                {
                    setAction(window->actionBright, true);
                    stroke(strokeAt(fx, fy));
                    setAction(mode.action, true);
                    const QString brightened = Harness::currentSliceFingerprint();
                    stroke(strokeAt(fx, fy));
                    QVERIFY2(Harness::currentSliceFingerprint() != brightened, qPrintable(label + QStringLiteral(" changed nothing")));
                    column++;
                    continue;
                }
                QElapsedTimer strokeTimer;
                strokeTimer.start();
                stroke(strokeAt(fx, fy));
                if (threeD)
                {
                    qInfo().noquote() << QStringLiteral("%1: stroke took %2 ms").arg(label).arg(strokeTimer.elapsed());
                }
                const QString after = Harness::currentSliceFingerprint();
                QVERIFY2(after != before, qPrintable(label + QStringLiteral(" changed nothing")));
                invoke("UndoTimer");
                invoke("Undo");
                QVERIFY2(Harness::currentSliceFingerprint() == before, qPrintable(label + QStringLiteral(": Undo did not restore the slice")));
                invoke("Redo");
                QVERIFY2(Harness::currentSliceFingerprint() == after, qPrintable(label + QStringLiteral(": Redo did not redo the stroke")));
                QVERIFY2(fingerprintOf((slice + 5) % count) != QString(), "move away");
                QVERIFY2(fingerprintOf(slice) == after, qPrintable(label + QStringLiteral(": the stroke was lost after moving away and back")));
                column++;
            }
        }
    }
    setAction(window->action3D_Brush, false);

    // Several undo steps in a row, across slice changes
    setAction(window->actionMask, true);
    QStringList states;
    QList<int> visited;
    for (int step = 0; step < 4; step++)
    {
        const int slice = (count / 3 + step * 11) % count;
        Harness::gotoSlice(slice);
        invoke("UndoTimer");
        states.append(Harness::currentSliceFingerprint());
        visited.append(slice);
        stroke(strokeAt(0.5, 0.5 + 0.05 * step));
        invoke("UndoTimer");
    }
    for (int step = 3; step >= 0; step--)
    {
        // Undo the stroke, then the move that led to its slice
        invoke("Undo");
        if (requireProject()->currentFile() == visited.at(step))
        {
            QVERIFY2(Harness::currentSliceFingerprint() == states.at(step), qPrintable(QStringLiteral("undo step %1").arg(step)));
        }
        invoke("Undo");
    }
}

/**
 *
 * Checklist 4: add, rename, recolour, hide, lock and delete masks, segments and
 * curves; draw a curve on several slices with curve-mode clicks; create a mask
 * from the curve.
 *
 **/
void TestRealData::objectsAndCurves()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;
    const int masksBefore = requireProject()->maxUsedMask();
    const int segmentsBefore = requireProject()->segmentCount();
    const int curvesBefore = requireProject()->curveCount();

    invoke("on_MaskAdd_pressed");
    invoke("on_SegmentAdd_pressed");
    invoke("on_Curve_Add_pressed");
    QCOMPARE(requireProject()->maxUsedMask(), masksBefore + 1);
    QCOMPARE(requireProject()->segmentCount(), segmentsBefore + 1);
    QCOMPARE(requireProject()->curveCount(), curvesBefore + 1);
    const int mask = masksBefore + 1;
    const int segment = segmentsBefore;
    const int curve = curvesBefore;

    // Rename and recolour through the tree widgets' double-click handlers
    answerTextDialog(QStringLiteral("Test mask"));
    doubleClick(window->masksPanel->MasksTreeWidget, window->masksPanel->item(mask), 1);
    QCOMPARE(requireProject()->maskSettings()[mask]->Name, QStringLiteral("Test mask"));
    answerColourDialog(QColor(10, 200, 30));
    doubleClick(window->masksPanel->MasksTreeWidget, window->masksPanel->item(mask), 3);
    QCOMPARE(requireProject()->maskSettings()[mask]->ForeColour[1], 200);
    answerTextDialog(QStringLiteral("Test segment"));
    doubleClick(window->segmentsPanel->SegmentsTreeWidget, window->segmentsPanel->item(segment), 1);
    QCOMPARE(requireProject()->segments()[segment]->Name, QStringLiteral("Test segment"));
    answerColourDialog(QColor(220, 40, 50));
    doubleClick(window->segmentsPanel->SegmentsTreeWidget, window->segmentsPanel->item(segment), 2);
    QCOMPARE(requireProject()->segments()[segment]->Colour[0], 220);
    answerTextDialog(QStringLiteral("Test curve"));
    doubleClick(window->curvesPanel->CurvesTreeWidget, Harness::window()->curvesPanel->item(curve), 0);
    QCOMPARE(requireProject()->curves()[curve]->Name, QStringLiteral("Test curve"));
    answerColourDialog(QColor(30, 60, 250));
    doubleClick(window->curvesPanel->CurvesTreeWidget, Harness::window()->curvesPanel->item(curve), 1);
    QCOMPARE(requireProject()->curves()[curve]->Colour[2], 250);

    // Hide and lock, then back
    for (int toggle = 0; toggle < 2; toggle++)
    {
        const bool show = requireProject()->maskSettings()[mask]->Show;
        doubleClick(window->masksPanel->MasksTreeWidget, window->masksPanel->item(mask), 4);
        QCOMPARE(requireProject()->maskSettings()[mask]->Show, !show);
        const bool lock = requireProject()->maskSettings()[mask]->Lock;
        doubleClick(window->masksPanel->MasksTreeWidget, window->masksPanel->item(mask), 5);
        QCOMPARE(requireProject()->maskSettings()[mask]->Lock, !lock);
        const bool active = requireProject()->segments()[segment]->Activated;
        doubleClick(window->segmentsPanel->SegmentsTreeWidget, window->segmentsPanel->item(segment), 3);
        QCOMPARE(requireProject()->segments()[segment]->Activated, !active);
        const bool segmentLocked = requireProject()->segments()[segment]->Locked;
        doubleClick(window->segmentsPanel->SegmentsTreeWidget, window->segmentsPanel->item(segment), 4);
        QCOMPARE(requireProject()->segments()[segment]->Locked, !segmentLocked);
    }

    // A curve drawn with curve-mode clicks on several slices
    selectCurve(curve);
    QCOMPARE(requireProject()->selectedCurve(), curve);
    setAction(window->actionCurve, true);
    const QList<int> curveSlices = {count / 5, count / 5 + 3, count / 5 + 6};
    for (int slice : curveSlices)
    {
        Harness::gotoSlice(slice);
        const QList<QPoint> nodes = {at(0.3, 0.3), at(0.6, 0.32), at(0.62, 0.6), at(0.4, 0.66), at(0.28, 0.5)};
        for (const QPoint &node : nodes)
        {
            addCurveNode(node);
        }
        QVERIFY2(requireProject()->curves()[curve]->SplinePoints[slice * requireProject()->slices().zsparsity]->Count > 0,
                 qPrintable(QStringLiteral("no curve nodes on slice %1").arg(slice)));
    }
    doubleClick(window->curvesPanel->CurvesTreeWidget, Harness::window()->curvesPanel->item(curve), 2);  // closed
    doubleClick(window->curvesPanel->CurvesTreeWidget, Harness::window()->curvesPanel->item(curve), 2);  // filled
    QVERIFY(requireProject()->curves()[curve]->Closed);
    QVERIFY(requireProject()->curves()[curve]->Filled);

    // Create mask from curve into the new mask
    requireProject()->setSelectedMask(mask);
    Harness::gotoSlice(curveSlices.first());
    const QString before = Harness::currentSliceFingerprint();
    selectSlices(curveSlices.first(), curveSlices.last());
    for (int i = 0; i < requireProject()->curveCount(); i++)
    {
        Harness::window()->curvesPanel->item(i)->setSelected(i == curve);
    }
    invoke("on_actionCreate_mask_from_curve_triggered");
    QVERIFY2(fingerprintOf(curveSlices.first()) != before, "Create mask from curve changed nothing");
    setAction(window->actionMask, true);

    // Delete the three new objects again
    for (int i = 0; i <= requireProject()->maxUsedMask(); i++)
    {
        window->masksPanel->item(i)->setSelected(i == mask);
    }
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        DeleteMaskDialog *dialog = qobject_cast<DeleteMaskDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->ListTargetMasks->setCurrentRow(0);  // reassign its pixels to the first mask
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });
    invoke("on_MaskDelete_pressed");
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(requireProject()->maxUsedMask(), masksBefore);
    for (int i = 0; i < requireProject()->segmentCount(); i++)
    {
        window->segmentsPanel->item(i)->setSelected(i == segment);
    }
    invoke("on_SegmentDelete_pressed");
    QCOMPARE(requireProject()->segmentCount(), segmentsBefore);
    for (int i = 0; i < requireProject()->curveCount(); i++)
    {
        Harness::window()->curvesPanel->item(i)->setSelected(i == curve);
    }
    invoke("on_CurveDelete_pressed");
    QCOMPARE(requireProject()->curveCount(), curvesBefore);
}

/**
 *
 * Checklist 5: every generation tab except ML (linear, range, LCE, radial,
 * gradient) on one slice and on a selection. Slices outside the selection
 * must not change.
 *
 **/
void TestRealData::generationEveryTab()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;

    // The gradient tab works from the selected curve: add a closed one.
    invoke("on_Curve_Add_pressed");
    const int curve = requireProject()->curveCount() - 1;
    selectCurve(curve);
    QCOMPARE(requireProject()->selectedCurve(), curve);
    setAction(window->actionCurve, true);
    for (int slice = count / 2 - 2; slice <= count / 2 + 2; slice++)
    {
        Harness::gotoSlice(slice);
        const QList<QPoint> nodes = {at(0.35, 0.35), at(0.65, 0.35), at(0.65, 0.65), at(0.35, 0.65)};
        for (const QPoint &node : nodes)
        {
            addCurveNode(node);
        }
    }
    requireProject()->curves()[curve]->Closed = true;
    requireProject()->curves()[curve]->Filled = true;
    QCOMPARE(requireProject()->selectedCurve(), curve);
    setAction(window->actionBright, true);

    const QList<QPair<int, QString>> tabs =
    {
        {0, QStringLiteral("linear")}, {2, QStringLiteral("range")}, {3, QStringLiteral("LCE")}, {4, QStringLiteral("radial")}, {5, QStringLiteral("gradient")},
    };
    const int outside = qMin(count - 1, count / 2 + 40);
    for (const auto &tab : tabs)
    {
        window->generationPanel->tabWidget->setCurrentIndex(tab.first);
        Harness::processEvents();
        const QString outsideBefore = fingerprintOf(outside);

        // One slice
        Harness::gotoSlice(count / 2);
        selectSlices(count / 2, count / 2);
        QElapsedTimer timer;
        timer.start();
        invoke("on_GenerateButton_clicked");
        const QString single = seconds(timer);

        // A selection of 21 slices
        selectSlices(count / 2 - 10, count / 2 + 10);
        timer.restart();
        invoke("on_GenerateButton_clicked");
        qInfo().noquote() << QStringLiteral("%1: one slice %2, 21 slices %3").arg(tab.second, single, seconds(timer));
        QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
                 qPrintable(tab.second + QStringLiteral(" reported: ") + DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
        QVERIFY2(fingerprintOf(outside) == outsideBefore, qPrintable(tab.second + QStringLiteral(" changed a slice outside the selection")));
    }
    window->generationPanel->tabWidget->setCurrentIndex(0);
}

/**
 *
 * Checklist 6: ML preset, training on locked labels, generation on a
 * selection, and the mask flood fill (a Ctrl+click in mask mode).
 *
 **/
void TestRealData::machineLearning()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;
    if (requireProject()->segmentCount() < 2)
    {
        invoke("on_SegmentAdd_pressed");
    }

    // Labels: on three slices, a patch for each visible segment, painted to
    // that segment with the segment brush, then locked (training uses locked
    // pixels, labelled with the segment showing there).
    QMetaObject::invokeMethod(window, "BrushChanged", Qt::DirectConnection, Q_ARG(int, 15));
    const QList<int> labelled = {count / 2 - 6, count / 2, count / 2 + 6};
    for (int slice : labelled)
    {
        Harness::gotoSlice(slice);
        for (int segment = 0; segment < requireProject()->segmentCount(); segment++)
        {
            if (!requireProject()->segments()[segment]->Activated)
            {
                continue;
            }
            requireProject()->setCurrentSegment(segment);
            const double fx = 0.15 + 0.12 * (segment % 6);
            setAction(window->actionSegment, true);
            stroke(strokeAt(fx, 0.45));
            stroke(strokeAt(fx, 0.55));
            setAction(window->actionLock, true);
            stroke(strokeAt(fx, 0.45));
            stroke(strokeAt(fx, 0.55));
        }
    }
    requireProject()->setCurrentSegment(0);

    // A dataset saved with machine-learning features asks before the preset replaces them
    answerYesTo(QStringLiteral("This will remove all features"));
    Harness::window()->ApplyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
    Harness::processEvents(200);
    QStringList afterPreset = DialogResponder::instance()->messages();
    afterPreset.removeAll(QStringLiteral("Confirm: This will remove all features and replace them with a predefined set. Are you sure?"));
    QVERIFY2(afterPreset.isEmpty(), qPrintable(QStringLiteral("the preset reported: ") + afterPreset.join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
    selectSlices(labelled.first(), labelled.last());
    QElapsedTimer timer;
    timer.start();
    invoke("on_trainML_clicked");
    qInfo().noquote() << QStringLiteral("ML training took %1").arg(seconds(timer));
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
             qPrintable(QStringLiteral("training reported: ") + DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    const int outside = qMin(count - 1, labelled.last() + 30);
    const QString outsideBefore = fingerprintOf(outside);
    const QString insideBefore = fingerprintOf(count / 2 + 3);
    window->generationPanel->tabWidget->setCurrentIndex(1);
    selectSlices(labelled.first(), labelled.last());
    // A dataset with hidden segments asks whether to set them to 0 where it generates. Its default is No, which
    // stops generation: answer Yes, as a user who wants to generate does
    answerYesTo(QStringLiteral("The following hidden segments will be set to 0"));
    timer.restart();
    invoke("on_GenerateButton_clicked");
    qInfo().noquote() << QStringLiteral("ML generation of %1 slices took %2").arg(labelled.last() - labelled.first() + 1).arg(seconds(timer));
    QStringList afterGeneration = DialogResponder::instance()->messages();
    afterGeneration.removeIf([](const QString &message)
    {
        return message.startsWith(QStringLiteral("Hidden segments: "));
    });
    QVERIFY2(afterGeneration.isEmpty(), qPrintable(QStringLiteral("generation reported: ") + afterGeneration.join(QStringLiteral(" | "))));
    QVERIFY2(fingerprintOf(count / 2 + 3) != insideBefore, "ML generation changed nothing in the selection");
    QVERIFY2(fingerprintOf(outside) == outsideBefore, "ML generation changed a slice outside the selection");
    DialogResponder::instance()->reset();
    window->generationPanel->tabWidget->setCurrentIndex(0);

    // Mask flood fill: Ctrl+click in mask mode
    invoke("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(requireProject()->maxUsedMask());
    setAction(window->actionMask, true);
    Harness::gotoSlice(count / 2);
    const QString beforeFill = Harness::currentSliceFingerprint();
    timer.restart();
    stroke({at(0.5, 0.5)}, Qt::LeftButton, Qt::ControlModifier);
    qInfo().noquote() << QStringLiteral("mask flood fill took %1").arg(seconds(timer));
    QVERIFY2(Harness::currentSliceFingerprint() != beforeFill, "the mask flood fill changed nothing");
}

/**
 *
 * A 3D stroke on a calibrated dataset (the one with the most pixels per mm)
 * reaches only the slices within the brush radius. It used to run through the
 * whole stack (minutes on a large dataset, with the progress bar at 100%).
 *
 **/
void TestRealData::threeDBrushOnCalibratedData()
{
    QString calibrated;
    double mostPixelsPerMM = 0.0;
    for (const QString &project : std::as_const(m_projects))
    {
        QString error;
        QVERIFY2(Harness::openProject(project, &error), qPrintable(error));
        if (requireProject()->pixPerMM() > mostPixelsPerMM)
        {
            mostPixelsPerMM = requireProject()->pixPerMM();
            calibrated = project;
        }
    }
    QString error;
    QVERIFY2(Harness::openProject(calibrated, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;
    invoke("on_MaskAdd_pressed");
    requireProject()->setSelectedMask(requireProject()->maxUsedMask());
    setAction(window->actionMask, true);
    setAction(window->action3D_Brush, true);
    QMetaObject::invokeMethod(window, "BrushChanged", Qt::DirectConnection, Q_ARG(int, 11));

    // Reach in slices: the brush radius (working pixels) converted to mm, then to slices
    const double reach = 11.0 * requireProject()->geometry().colMonoScale / requireProject()->pixPerMM() * requireProject()->slicePerMM();
    const int centre = count / 2;
    const int inside = qMax(0, static_cast<int>(reach) - 2);
    const int outside = static_cast<int>(reach) + 3;
    const QString insideBefore = fingerprintOf(centre + inside);
    const QString outsideBefore = fingerprintOf(centre + outside);

    Harness::gotoSlice(centre);
    QElapsedTimer timer;
    timer.start();
    stroke(strokeAt(0.5, 0.5));
    qInfo().noquote() << QStringLiteral("%1 (%2 pixels/mm, %3 slices/mm): 3D stroke reaching %4 slices each way took %5")
                      .arg(QFileInfo(calibrated).fileName()).arg(requireProject()->pixPerMM()).arg(requireProject()->slicePerMM())
                      .arg(reach, 0, 'f', 1).arg(seconds(timer));
    setAction(window->action3D_Brush, false);

    QVERIFY2(fingerprintOf(centre + inside) != insideBefore, "the 3D stroke did not reach a slice inside its radius");
    QVERIFY2(fingerprintOf(centre + outside) == outsideBefore, "the 3D stroke reached a slice outside its radius");
}

void TestRealData::longThreeDDragOnLargeData_data()
{
    QTest::addColumn<bool>("mostSlices");
    QTest::addColumn<QString>("mode");
    for (bool mostSlices : {true, false})
    {
        for (const QString &mode : {QStringLiteral("mask"), QStringLiteral("segment")})
        {
            QTest::addRow("%s, %s", mostSlices ? "most slices" : "main", qPrintable(mode)) << mostSlices << mode;
        }
    }
}

/**
 *
 * A long 3D brush drag (a zigzag across most of the slice) on the dataset
 * with the most slices and on the main dataset (the largest slices), timing the drag, the release (which paints every
 * other slice the brush reaches), storing the undo step, Undo and Redo, and
 * noting whether the progress dialog for slow work appeared. The slices the
 * brush reached must change, Undo must put them back and Redo paint them
 * again.
 *
 **/
void TestRealData::longThreeDDragOnLargeData()
{
    QFETCH(bool, mostSlices);
    QFETCH(QString, mode);
    const QString dataset = mostSlices ? m_large : m_main;
    QString error;
    QVERIFY2(Harness::openProject(dataset, &error), qPrintable(error));
    Harness::waitForPreviewIdle(LONG_TIMEOUT_MS);
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;
    const int brushSize = 15;
    if (mode == QStringLiteral("mask"))
    {
        invoke("on_MaskAdd_pressed");
        requireProject()->setSelectedMask(requireProject()->maxUsedMask());
        setAction(window->actionMask, true);
    }
    else
    {
        requireProject()->setCurrentSegment(0);
        setAction(window->actionSegment, true);
    }
    setAction(window->actionSquare, false);
    setAction(window->action3D_Brush, true);
    QMetaObject::invokeMethod(window, "BrushChanged", Qt::DirectConnection, Q_ARG(int, brushSize));

    // Reach in slices, as in threeDBrushOnCalibratedData; sample slices inside it, both sides of the centre
    const double reach = brushSize * requireProject()->geometry().colMonoScale / requireProject()->pixPerMM() * requireProject()->slicePerMM();
    const int centre = count / 2;
    QList<int> samples;
    for (int offset : {1, qMax(1, static_cast<int>(reach / 2)), qMax(1, static_cast<int>(reach) - 2)})
    {
        for (int slice : {centre - offset, centre + offset})
        {
            if (slice >= 0 && slice < count && slice != centre && !samples.contains(slice)) samples.append(slice);
        }
    }
    QMap<int, QString> before;
    for (int slice : std::as_const(samples)) before.insert(slice, fingerprintOf(slice));

    // Note whether the slow-work progress dialog shows (it processes events while it is painted)
    bool progressShown = false;
    QTimer watcher;
    watcher.setInterval(0);
    QObject::connect(&watcher, &QTimer::timeout, [&progressShown]()
    {
        QWidget *dialog = Harness::window()->findChild<QWidget *>(QStringLiteral("slowWorkProgress"));
        if (dialog && dialog->isVisible()) progressShown = true;
    });
    watcher.start();
    auto timed = [&progressShown](const char *slot, qint64 *milliseconds)
    {
        progressShown = false;
        QElapsedTimer timer;
        timer.start();
        invoke(slot);
        *milliseconds = timer.elapsed();
        return progressShown;
    };

    Harness::gotoSlice(centre);
    invoke("UndoTimer");
    const QString centreBefore = Harness::currentSliceFingerprint();
    QList<QPoint> path;
    for (int i = 0; i <= 240; i++)
    {
        const double fx = 0.15 + 0.7 * i / 240.0;
        const double fy = 0.5 + ((i / 20) % 2 == 0 ? 1.0 : -1.0) * (0.15 - 0.3 * (i % 20) / 20.0);
        path.append(at(fx, fy));
    }
    QElapsedTimer timer;
    timer.start();
    sendMouse(QEvent::GraphicsSceneMouseMove, path.first(), Qt::NoButton);
    sendMouse(QEvent::GraphicsSceneMousePress, path.first(), Qt::LeftButton);
    for (int i = 1; i < path.count(); i++) sendMouse(QEvent::GraphicsSceneMouseMove, path.at(i), Qt::LeftButton);
    const qint64 dragMs = timer.restart();
    sendMouse(QEvent::GraphicsSceneMouseRelease, path.last(), Qt::LeftButton);
    Harness::processEvents();
    const qint64 releaseMs = timer.restart();
    invoke("UndoTimer");
    const qint64 storeMs = timer.elapsed();
    const ProjectUndoHistory::Step strokeStep = requireProject()->undoHistory().undoSteps().first();
    const QString centreAfter = Harness::currentSliceFingerprint();
    QVERIFY2(centreAfter != centreBefore, "the drag changed nothing");
    const int otherSlices = static_cast<int>(strokeStep->OtherSlices.count());
    QVERIFY2(otherSlices > 0, "the stroke reached no other slice");

    qint64 undoMs = 0;
    qint64 redoMs = 0;
    const bool undoProgress = timed("Undo", &undoMs);
    QVERIFY2(Harness::currentSliceFingerprint() == centreBefore, "Undo did not restore the slice");
    const bool redoProgress = timed("Redo", &redoMs);
    QVERIFY2(Harness::currentSliceFingerprint() == centreAfter, "Redo did not redo the slice");

    // The slices reached were painted; then back to the stroke and undo it
    for (int slice : std::as_const(samples))
    {
        QVERIFY2(fingerprintOf(slice) != before.value(slice), qPrintable(QStringLiteral("the stroke did not reach slice %1").arg(slice)));
    }
    Harness::gotoSlice(centre);
    for (int presses = 0; requireProject()->undoHistory().undoSteps().first() != strokeStep; presses++)
    {
        QVERIFY2(presses < 2 * samples.count() + 4, "Undo did not get back to the stroke");
        invoke("Undo");
    }
    QCOMPARE(requireProject()->currentFile(), centre);
    qint64 secondUndoMs = 0;
    const bool secondUndoProgress = timed("Undo", &secondUndoMs);
    QVERIFY2(Harness::currentSliceFingerprint() == centreBefore, "the second Undo did not restore the slice");
    for (int slice : std::as_const(samples))
    {
        QVERIFY2(fingerprintOf(slice) == before.value(slice), qPrintable(QStringLiteral("Undo left slice %1 painted").arg(slice)));
    }
    setAction(window->action3D_Brush, false);

    const ProjectGeometry geometry = requireProject()->geometry();
    auto yesNo = [](bool shown)
    {
        return shown ? QStringLiteral(" (progress shown)") : QString();
    };
    qInfo().noquote() << QStringLiteral("%1, %2 mode: %3 slices %4 x %5, brush %6 reaching %7 slices each way; %8-point drag %9 ms, "
                                        "release %10 ms (%11 other slices), store %12 ms, step %13 kB; Undo %14 ms%15, Redo %16 ms%17, "
                                        "second Undo %18 ms%19")
                      .arg(QFileInfo(dataset).fileName(), mode).arg(count).arg(geometry.fwidth).arg(geometry.fheight).arg(brushSize)
                      .arg(reach, 0, 'f', 1).arg(path.count()).arg(dragMs).arg(releaseMs).arg(otherSlices).arg(storeMs)
                      .arg(strokeStep->dataSize() / 1024).arg(undoMs).arg(yesNo(undoProgress)).arg(redoMs).arg(yesNo(redoProgress))
                      .arg(secondUndoMs).arg(yesNo(secondUndoProgress));
}

/**
 *
 * Checklist 7: each 3D preview render mode, zoom, Z range and step changes,
 * and painting on several slices while the preview rebuilds. Every stroke
 * must stay on the slice it was painted on, and the slices in between must
 * not change.
 *
 **/
void TestRealData::previewWhilePainting()
{
    for (const QString &project : {m_main, m_large})
    {
        QString error;
        QVERIFY2(Harness::openProject(project, &error), qPrintable(error));
        MainWindow *window = Harness::window();
        PreviewWidget *preview = window->previewWidget3D;
        const int count = requireProject()->slices().fileCount;
        window->preview3DAutoRenderChk->setChecked(true);

        QElapsedTimer timer;
        for (int mode = 0; mode < window->preview3DModeCombo->count(); mode++)
        {
            window->preview3DModeCombo->setCurrentIndex(mode);
            Harness::processEvents();
            timer.start();
            preview->forceRebuild();
            QVERIFY2(!preview->findChildren<QThread *>().isEmpty(), "the 3D preview did not start a build thread");
            QVERIFY2(Harness::waitForPreviewIdle(LONG_TIMEOUT_MS), "the preview build did not finish");
            qInfo().noquote() << QStringLiteral("%1: preview mode '%2' built in %3")
                              .arg(QFileInfo(project).fileName(), window->preview3DModeCombo->currentText(), seconds(timer));
        }
        window->preview3DZoomInBtn->click();
        window->preview3DZoomOutBtn->click();
        window->preview3DResetBtn->click();

        // Z range and steps
        window->preview3DZMinSpin->setValue(count / 4);
        window->preview3DZMaxSpin->setValue(3 * count / 4);
        for (int step = 0; step < window->preview3DZStepCombo->count(); step++)
        {
            if (window->preview3DZStepCombo->model()->flags(window->preview3DZStepCombo->model()->index(step, 0)) & Qt::ItemIsEnabled)
            {
                window->preview3DZStepCombo->setCurrentIndex(step);
                Harness::processEvents(50);
            }
        }
        for (int step = 0; step < window->preview3DXYStepCombo->count(); step++)
        {
            if (window->preview3DXYStepCombo->model()->flags(window->preview3DXYStepCombo->model()->index(step, 0)) & Qt::ItemIsEnabled)
            {
                window->preview3DXYStepCombo->setCurrentIndex(step);
                Harness::processEvents(50);
            }
        }
        QVERIFY2(Harness::waitForPreviewIdle(LONG_TIMEOUT_MS), "the preview build did not finish after the range changes");
        window->preview3DZMinSpin->setValue(window->preview3DZMinSpin->minimum());
        window->preview3DZMaxSpin->setValue(window->preview3DZMaxSpin->maximum());

        // Paint while rebuilding, with the 2D brush (a project can be saved with the 3D brush on)
        setAction(window->action3D_Brush, false);
        invoke("on_MaskAdd_pressed");
        requireProject()->setSelectedMask(requireProject()->maxUsedMask());
        setAction(window->actionMask, true);
        QMetaObject::invokeMethod(window, "BrushChanged", Qt::DirectConnection, Q_ARG(int, 11));
        QList<int> painted;
        QList<int> unchanged;
        QStringList afterPaint;
        QMap<int, QString> untouched;
        for (int step = 0; step < 12; step++)
        {
            const int slice = (count / 6 + step * (count / 15 + 1)) % count;
            const int neighbour = (slice + 1) % count;
            if (!untouched.contains(neighbour) && !painted.contains(neighbour))
            {
                untouched.insert(neighbour, fingerprintOf(neighbour));
            }
            preview->forceRebuild();
            Harness::gotoSlice(slice);
            const QString beforePaint = Harness::currentSliceFingerprint();
            stroke(strokeAt(0.3 + 0.03 * step, 0.4));
            painted.append(slice);
            afterPaint.append(Harness::currentSliceFingerprint());
            if (afterPaint.last() == beforePaint)
            {
                // Locked masks in the dataset can refuse the stroke there
                unchanged.append(slice);
            }
            untouched.remove(slice);
        }
        QVERIFY2(Harness::waitForPreviewIdle(LONG_TIMEOUT_MS), "the preview build did not finish after painting");
        if (!unchanged.isEmpty())
        {
            qInfo().noquote() << QStringLiteral("%1: strokes that changed nothing (locked masks?) on slices %2")
                              .arg(QFileInfo(project).fileName(), sliceList(unchanged));
        }
        QVERIFY2(unchanged.count() * 2 < painted.count(), "most strokes during the preview build changed nothing");
        for (int i = 0; i < painted.count(); i++)
        {
            QVERIFY2(fingerprintOf(painted.at(i)) == afterPaint.at(i), qPrintable(QStringLiteral("the stroke on slice %1 changed or was lost").arg(painted.at(i))));
        }
        for (auto iterator = untouched.cbegin(); iterator != untouched.cend(); ++iterator)
        {
            QVERIFY2(fingerprintOf(iterator.key()) == iterator.value(), qPrintable(QStringLiteral("unpainted slice %1 changed").arg(iterator.key())));
        }
    }
}

/**
 *
 * Checklist 8: SPV export (current and legacy code) with a filled curve tied to
 * a segment, twice to check it is repeatable; DXF export; Measure volumes; and
 * Output visible image set, cancelled after a few slices.
 *
 **/
void TestRealData::exportEverything()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int count = requireProject()->slices().fileCount;

    invoke("on_Curve_Add_pressed");
    const int curve = requireProject()->curveCount() - 1;
    selectCurve(curve);
    QCOMPARE(requireProject()->selectedCurve(), curve);
    setAction(window->actionCurve, true);
    for (int slice = count / 3; slice < count / 3 + 8; slice++)
    {
        Harness::gotoSlice(slice);
        const QList<QPoint> nodes = {at(0.4, 0.2), at(0.7, 0.25), at(0.72, 0.5), at(0.45, 0.55)};
        for (const QPoint &node : nodes)
        {
            addCurveNode(node);
        }
    }
    requireProject()->curves()[curve]->Closed = true;
    requireProject()->curves()[curve]->Filled = true;
    requireProject()->curves()[curve]->Segment = 1;
    requireProject()->setCurvesDirty(true);
    setAction(window->actionBright, true);
    Harness::gotoSlice(0);

    auto exportSpv = [this, window](const QString &name, bool legacy)
    {
        const QString path = m_exportRoot + QLatin1Char('/') + name;
        QFile::remove(path);
        window->actionUse_Old_Exporting_Code->setChecked(legacy);
        DialogResponder::instance()->answerNextFileDialog(path);
        QElapsedTimer timer;
        timer.start();
        Harness::invokeWindowSlot("on_actionOutput_SPIERSview_triggered");
        Harness::processEvents();
        window->actionUse_Old_Exporting_Code->setChecked(false);
        qInfo().noquote() << QStringLiteral("%1 export took %2, %3 bytes").arg(name, seconds(timer)).arg(QFileInfo(path).size());
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? shortHash(file.readAll()) : QString();
    };
    const QString first = exportSpv(QStringLiteral("current_a.spv"), false);
    QVERIFY2(!first.isEmpty(), "the SPV export wrote nothing");
    QCOMPARE(exportSpv(QStringLiteral("current_b.spv"), false), first);
    const QString legacy = exportSpv(QStringLiteral("legacy.spv"), true);
    QVERIFY2(!legacy.isEmpty(), "the legacy SPV export wrote nothing");

    // DXF export: the dialog has no settings and writes nothing yet; it must open and close cleanly
    DialogResponder::instance()->pushHandler([](QWidget *widget)
    {
        if (!widget->inherits("ExportDXFDialog"))
        {
            return false;
        }
        static_cast<QDialog *>(widget)->reject();
        return true;
    });
    invoke("on_actionExport_DXF_triggered");

    DialogResponder::instance()->reset();
    invoke("on_actionMeasure_Volumes_triggered");
    QVERIFY2(!DialogResponder::instance()->messages().isEmpty(), "Measure Volumes showed no result");
    const QString volumes = DialogResponder::instance()->messages().join(QStringLiteral(" | "));
    qInfo().noquote() << QStringLiteral("Measure Volumes: ") + volumes.left(300);
    // The total is slices x width x height of the output, which passes 2^31 on large datasets
    QVERIFY2(!volumes.contains(QStringLiteral("Total voxels in volume: -")), "the total voxel count overflowed");
    QVERIFY2(!volumes.contains(QStringLiteral("(-")), "a percentage is negative");
    DialogResponder::instance()->reset();

    // Output visible image set: choosing the action again cancels it, here after about 15 images
    const QString imageFolder = m_exportRoot + QStringLiteral("/images");
    QDir(imageFolder).removeRecursively();
    QVERIFY(QDir().mkpath(imageFolder));
    DialogResponder::instance()->answerNextFileDialog(imageFolder);
    QTimer cancel;
    QObject::connect(&cancel, &QTimer::timeout, window, [&cancel, imageFolder, window]()
    {
        if (QDir(imageFolder).entryList({QStringLiteral("*.png")}, QDir::Files).count() >= 15)
        {
            cancel.stop();
            Harness::invokeWindowSlot("on_actionOutput_visible_image_set_triggered");
        }
    });
    cancel.start(20);
    invoke("on_actionOutput_visible_image_set_triggered");
    cancel.stop();
    const int images = QDir(imageFolder).entryList({QStringLiteral("*.png")}, QDir::Files).count();
    qInfo().noquote() << QStringLiteral("image set: %1 images written before cancel").arg(images);
    QVERIFY2(images >= 15, "the image set export wrote too few images");
    QVERIFY2(images < count || count < 20, "cancelling the image set export did not stop it");
}

/**
 *
 * Checklist 9: save, open another project, reopen: the saved state comes back.
 *
 **/
void TestRealData::saveCloseReopen()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    Harness::gotoSlice(requireProject()->slices().fileCount / 2);
    Harness::saveProject();
    const QStringList saved = dumpPersistentSettings(Harness::projectRoot());

    const QString other = m_projects.first() == m_main ? m_projects.last() : m_projects.first();
    QVERIFY2(Harness::openProject(other, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(m_main, &error), qPrintable(error));
    const QStringList reopened = dumpPersistentSettings(Harness::projectRoot());
    QCOMPARE(reopened.count(), saved.count());
    for (int i = 0; i < saved.count(); i++)
    {
        if (saved.at(i).startsWith(QStringLiteral("SelectedCurve =")))
        {
            continue;  // reopening rebuilds the curve list with nothing selected
        }
        QCOMPARE(reopened.at(i), saved.at(i));
    }
}

/**
 *
 * Checklist 10: the undo and autosave timers fire repeatedly with a project
 * open, as when the program is left idle, and with edits in between.
 *
 **/
void TestRealData::idleTimers()
{
    QString error;
    QVERIFY2(openMain(&error), qPrintable(error));
    MainWindow *window = Harness::window();
    setAction(window->actionMask, true);
    for (int round = 0; round < 10; round++)
    {
        invoke("UndoTimer");
        invoke("autosave");
        if (round % 3 == 0)
        {
            stroke(strokeAt(0.2 + 0.05 * round, 0.8));
        }
        Harness::processEvents(100);
    }
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(),
             qPrintable(QStringLiteral("timers reported: ") + DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

/**
 *
 * File > Import SPIERSedit 1.1 on every mirrored SPIERS 1.1 dataset (a folder
 * with imed/settings.dat and no .spe; the import writes only the copy in
 * _work, which the next run's mirror removes). The settings file must be read
 * whole, every slice must load and show the same data when the editor comes
 * back to it, and the imported dataset must reopen as it was saved.
 *
 **/
void TestRealData::importLegacyDatasets()
{
    const QString workRoot = realDataDir() + QStringLiteral("/_work");
    QStringList legacyFolders;
    const QStringList folders = QDir(workRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &folder : folders)
    {
        const QString path = workRoot + QLatin1Char('/') + folder;
        if (!folder.startsWith(QLatin1Char('_')) && QFile::exists(path + QStringLiteral("/imed/settings.dat"))
                && QDir(path).entryList({QStringLiteral("*.spe")}, QDir::Files).isEmpty())
        {
            legacyFolders.append(path);
        }
    }
    if (legacyFolders.isEmpty())
    {
        QSKIP("no SPIERS 1.1 dataset (a folder with imed/settings.dat and no .spe) under SPIERS_REALDATA_DIR");
    }

    for (const QString &folder : std::as_const(legacyFolders))
    {
        QStringList files;
        const QStringList images = QDir(folder).entryList({QStringLiteral("*.bmp")}, QDir::Files, QDir::Name);
        for (const QString &image : images)
        {
            files.append(folder + QLatin1Char('/') + image);
        }
        QVERIFY2(!files.isEmpty(), qPrintable(folder + QStringLiteral(" has no slice images")));

        DialogResponder::instance()->reset();
        Harness::answerImportDialogs(files, QStringLiteral("imported"));
        QElapsedTimer timer;
        timer.start();
        Harness::invokeWindowSlot("Menu_File_Import");
        Harness::processEvents();
        const QString messages = DialogResponder::instance()->messages().join(QStringLiteral(" | "));
        QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
        QVERIFY2(!DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty(), qPrintable(messages));
        QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("read errors")).isEmpty(), qPrintable(messages));
        QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("ends early")).isEmpty(), qPrintable(messages));
        QCOMPARE(requireProject()->settingsFileName(), QStringLiteral("imported"));
        QCOMPARE(requireProject()->slices().fileCount, files.count());

        QStringList segmentNames;
        for (const Segment *segment : requireProject()->segments())
        {
            segmentNames.append(segment->Name);
        }
        QStringList maskNames;
        const QList<Mask *> masks = requireProject()->maskSettings();
        for (int i = 0; i <= requireProject()->maxUsedMask() && i < masks.count(); i++)
        {
            maskNames.append(masks.at(i)->Name);
        }
        const ProjectGeometry geometry = requireProject()->geometry();
        qInfo().noquote() << QStringLiteral("%1: imported %2 slices, %3 x %4 working, segments [%5], masks [%6], %7 curves, %8 pixels/mm, %9 slices/mm, in %10")
                          .arg(QFileInfo(folder).fileName()).arg(files.count()).arg(geometry.fwidth).arg(geometry.fheight)
                          .arg(segmentNames.join(QStringLiteral(", ")), maskNames.join(QStringLiteral(", ")))
                          .arg(requireProject()->curveCount()).arg(requireProject()->pixPerMM()).arg(requireProject()->slicePerMM()).arg(seconds(timer));

        // Every slice loads, and shows the same data when the editor comes back to it
        const int count = requireProject()->slices().fileCount;
        QStringList first;
        for (int slice = 0; slice < count; slice++)
        {
            first.append(fingerprintOf(slice));
        }
        for (int slice = count - 1; slice >= 0; slice -= qMax(1, count / 7))
        {
            QCOMPARE(fingerprintOf(slice), first.at(slice));
        }

        // Saved, it reopens as it was
        Harness::gotoSlice(count / 2);
        Harness::saveProject();
        const QString speFile = Harness::settingsFile();
        const QStringList saved = dumpPersistentSettings(Harness::projectRoot());
        QString error;
        QVERIFY2(Harness::openProject(m_projects.first(), &error), qPrintable(error));
        QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
        const QStringList reopened = dumpPersistentSettings(Harness::projectRoot());
        QCOMPARE(reopened.count(), saved.count());
        for (int i = 0; i < saved.count(); i++)
        {
            if (!saved.at(i).startsWith(QStringLiteral("SelectedCurve =")))  // reopening selects no curve
            {
                QCOMPARE(reopened.at(i), saved.at(i));
            }
        }
        for (int slice = 0; slice < count; slice += qMax(1, count / 7))
        {
            QCOMPARE(fingerprintOf(slice), first.at(slice));
        }
    }
}
