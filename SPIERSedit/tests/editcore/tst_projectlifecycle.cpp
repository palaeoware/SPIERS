/**
 * @file
 * Source: Project creation, save and reopen characterisation tests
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
#include "project/mask.h"
#include "gui/views/paintbrush.h"
#include "gui/dialogs/progressdialog.h"
#include "processing/curves.h"
#include "editcoretests.h"
#include "exclusivefilelock.h"
#include "io/fileio.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/recompression.h"
#include "io/spe/legacysettings.h"
#include "app/globals.h"
#include "gui/dialogs/datasetcheckdialog.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/panels/generationpanel.h"
#include "gui/panels/outputobjectspanel.h"
#include "gui/panels/curvespanel.h"
#include "gui/panels/segmentspanel.h"
#include "gui/panels/maskspanel.h"
#include "ml/mlfeaturepresets.h"
#include "ml/mlinterface.h"
#include "gui/dialogs/newprojectdialog.h"
#include "gui/dialogs/resampledialog.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "gui/dialogs/settingsdialog.h"
#include "gui/dialogs/slicespacingdialog.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"
#include "statedump.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QApplication>
#include <QDockWidget>
#include <QKeySequence>
#include <QMouseEvent>
#include <QMutexLocker>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPointF>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QScopeGuard>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTest>

#include <cmath>

extern QImage generateThresh(Project &project);

void TestProjectLifecycle::initTestCase()
{
    QVERIFY(Harness::window() != nullptr);
}

/**
 *
 * The old Visual Basic SPIERS import reads settings.dat with helpers that
 * count every read past the end of the file. A version -6 file cut short after
 * a few fields must report how many reads failed. Records the warnings shown.
 *
 **/
void TestProjectLifecycle::legacySettingsReadErrorsAreCounted()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_legacy_read_errors");
    spec.slices = 3;
    spec.seed = 71;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    const QString folder = Harness::workRoot() + QStringLiteral("/legacy_read_errors");
    QDir(folder).removeRecursively();
    QVERIFY(QDir().mkpath(folder));

    QStringList lines;
    auto importWith = [&](const QString &label, int extraShorts)
    {
        QFile file(folder + QStringLiteral("/settings.dat"));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QDataStream out(&file);
        out.setByteOrder(QDataStream::LittleEndian);
        out << static_cast<qint16>(-6);
        for (int i = 0; i < extraShorts; i++)
        {
            out << static_cast<qint16>(1);
        }
        file.close();

        const int before = DialogResponder::instance()->messages().count();
        getSettings(*requireProject(), QDir(folder));
        const QStringList shown = DialogResponder::instance()->messages().mid(before);
        lines << label + QStringLiteral(": ") + (shown.isEmpty() ? QStringLiteral("(no message)") : shown.join(QStringLiteral(" | ")));
    };

    importWith(QStringLiteral("cut short after 3 fields"), 3);

    VERIFY_GOLDEN(QStringLiteral("lifecycle_legacy_read_errors"), lines);
}

/**
 *
 * Every window shows the SPIERSedit logo in its title bar: the main window
 * gives its icon to the application, and dialogs, message boxes and progress
 * boxes take it from there.
 *
 **/
void TestProjectLifecycle::dialogsShowTheProgramIcon()
{
    const QIcon programIcon = Harness::window()->windowIcon();
    QVERIFY2(!programIcon.isNull(), "the main window has no icon");
    QCOMPARE(qApp->windowIcon().cacheKey(), programIcon.cacheKey());

    QMessageBox messageBox;
    QCOMPARE(messageBox.windowIcon().cacheKey(), programIcon.cacheKey());
    QProgressDialog progress;
    QCOMPARE(progress.windowIcon().cacheKey(), programIcon.cacheKey());
    SettingsDialog settings;
    QCOMPARE(settings.windowIcon().cacheKey(), programIcon.cacheKey());
    SliceSpacingDialog spacing;
    QCOMPARE(spacing.windowIcon().cacheKey(), programIcon.cacheKey());
}

/**
 *
 * The Test menu (Test Crash Handler) is for developers: it is in the menu
 * bar of debug builds only.
 *
 **/
void TestProjectLifecycle::testMenuOnlyInDebugBuilds()
{
    MainWindow *window = Harness::window();
#ifdef QT_DEBUG
    QVERIFY(window->menuTest->menuAction()->isVisible());
    QVERIFY(window->actionTestCrashHandler->isEnabled());
#else
    QVERIFY(!window->menuTest->menuAction()->isVisible());
    QVERIFY(!window->actionTestCrashHandler->isEnabled());
#endif
}

/**
 *
 * The Settings dialog keeps the undo memory to 16-65536 MB and the slice
 * cache to 64-65536 MB: both are held in memory, so a huge value can use up
 * the computer's memory, and an undo limit of 0 keeps no undo steps.
 *
 **/
void TestProjectLifecycle::settingsMemoryBoxesHaveSafeRanges()
{
    SettingsDialog dialog;
    QCOMPARE(dialog.spinBoxUndo->minimum(), 16);
    QCOMPARE(dialog.spinBoxUndo->maximum(), 65536);
    QCOMPARE(dialog.spinBoxCache->minimum(), 64);
    QCOMPARE(dialog.spinBoxCache->maximum(), 65536);
}

/**
 *
 * With every panel open on both sides, the main window still fits the
 * screen, and no spin box, combo box, line edit or button in a panel is
 * squashed below the height it needs: a crowded panel scrolls instead.
 * Every panel but the 3D preview has its contents in a scroll area that
 * scrolls vertically only, and is wide enough that nothing is cut off; the
 * 3D preview never scrolls.
 *
 **/
void TestProjectLifecycle::dockPanelsScrollRatherThanSquash()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_dock_panels");
    spec.slices = 3;
    spec.seed = 71;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();

    QList<QDockWidget *> docks;
    QList<bool> wasVisible;
    for (QDockWidget *dock : window->findChildren<QDockWidget *>())
    {
        if (!dock->isFloating())
        {
            docks << dock;
            wasVisible << dock->isVisible();
        }
    }
    auto restore = qScopeGuard([&docks, &wasVisible]()
    {
        for (int i = 0; i < docks.count(); i++)
        {
            docks[i]->setVisible(wasVisible[i]);
        }
        QCoreApplication::processEvents();
    });
    for (QDockWidget *dock : std::as_const(docks))
    {
        dock->setVisible(true);
    }
    for (int i = 0; i < 5; i++)
    {
        QCoreApplication::processEvents();
    }

    QVERIFY(qobject_cast<QScrollArea *>(window->DockPreview3D->widget()) == nullptr);
    QStringList problems;
    const int screenHeight = window->screen()->availableGeometry().height();
    if (window->minimumSizeHint().height() > screenHeight)
    {
        problems << QStringLiteral("main window needs %1 px, screen has %2").arg(window->minimumSizeHint().height()).arg(screenHeight);
    }
    for (QDockWidget *dock : std::as_const(docks))
    {
        if (dock == window->DockPreview3D)
        {
            continue;
        }
        QScrollArea *scrollArea = qobject_cast<QScrollArea *>(dock->widget());
        if (!scrollArea)
        {
            problems << dock->objectName() + QStringLiteral(": contents not in a scroll area");
        }
        else if (dock->isVisible())
        {
            // Only vertical scrolling: no horizontal bar, and the panel is wide enough that nothing is cut off
            if (scrollArea->horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff)
            {
                problems << dock->objectName() + QStringLiteral(": can scroll horizontally");
            }
            QWidget *contents = scrollArea->widget();
            if (contents->width() > scrollArea->viewport()->width())
            {
                problems << QStringLiteral("%1: contents %2 px wide in a %3 px view").arg(dock->objectName())
                         .arg(contents->width()).arg(scrollArea->viewport()->width());
            }
        }
        const QList<QWidget *> children = dock->findChildren<QWidget *>();
        for (QWidget *child : children)
        {
            // The line edit inside a spin box or combo box is sized by its owner, which is checked itself
            const bool innerEdit = qobject_cast<QLineEdit *>(child)
                                   && (qobject_cast<QAbstractSpinBox *>(child->parentWidget()) || qobject_cast<QComboBox *>(child->parentWidget()));
            const bool control = !innerEdit && (qobject_cast<QAbstractSpinBox *>(child) || qobject_cast<QComboBox *>(child)
                                                || qobject_cast<QLineEdit *>(child) || qobject_cast<QPushButton *>(child));
            if (control && child->isVisible() && child->height() < child->minimumSizeHint().height())
            {
                problems << QStringLiteral("%1/%2: %3 px high, needs %4").arg(dock->objectName(), child->objectName())
                         .arg(child->height()).arg(child->minimumSizeHint().height());
            }
            if (control && child->isVisible() && child->width() < child->minimumSizeHint().width())
            {
                problems << QStringLiteral("%1/%2: %3 px wide, needs %4").arg(dock->objectName(), child->objectName())
                         .arg(child->width()).arg(child->minimumSizeHint().width());
            }
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * The panels of one side share its width: each fills it, and so do its
 * contents (a panel is at least as wide as its form and its controls need,
 * never capped). Widening a side with the mouse widens every panel on it.
 * Before, a panel kept the fixed width of its form (350 px, 180 px on the
 * left), so a side widened by another panel left a gap beside it, and a
 * panel widened for its controls left its contents at the form width.
 *
 **/
void TestProjectLifecycle::dockPanelsFillTheirColumn()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_dock_widths");
    spec.slices = 3;
    spec.seed = 79;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    auto settle = []()
    {
        for (int i = 0; i < 5; i++)
        {
            QCoreApplication::processEvents();
        }
    };
    // The panels on screen on one side (a panel tabbed behind another is "visible" but off screen)
    auto shownOn = [window](Qt::DockWidgetArea area)
    {
        QList<QDockWidget *> docks;
        for (QDockWidget *dock : window->findChildren<QDockWidget *>())
        {
            if (dock->isVisible() && !dock->isFloating() && window->dockWidgetArea(dock) == area && !dock->visibleRegion().isEmpty())
            {
                docks << dock;
            }
        }
        return docks;
    };
    settle();
    const QList<Qt::DockWidgetArea> areas = {Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea};
    QList<QDockWidget *> widened;
    QList<int> widthsBefore;
    for (const Qt::DockWidgetArea area : areas)
    {
        const QList<QDockWidget *> docks = shownOn(area);
        QVERIFY(!docks.isEmpty());
        widened << docks.first();
        widthsBefore << docks.first()->width();
    }
    window->resizeDocks(widened, {widthsBefore[0] + 120, widthsBefore[1] + 120}, Qt::Horizontal);
    settle();

    QStringList problems;
    for (int side = 0; side < areas.count(); side++)
    {
        if (widened[side]->width() <= widthsBefore[side])
        {
            problems << widened[side]->objectName() + QStringLiteral(": its side did not widen");
        }
        const QList<QDockWidget *> docks = shownOn(areas[side]);
        int sideWidth = 0;
        for (QDockWidget *dock : docks)
        {
            sideWidth = qMax(sideWidth, dock->width());
        }
        for (QDockWidget *dock : docks)
        {
            if (dock->width() != sideWidth)
            {
                problems << QStringLiteral("%1: %2 px wide on a %3 px side").arg(dock->objectName()).arg(dock->width()).arg(sideWidth);
            }
            QScrollArea *scrollArea = qobject_cast<QScrollArea *>(dock->widget());
            if (scrollArea && scrollArea->widget()->width() != scrollArea->viewport()->width())
            {
                problems << QStringLiteral("%1: contents %2 px wide in a %3 px view").arg(dock->objectName())
                         .arg(scrollArea->widget()->width()).arg(scrollArea->viewport()->width());
            }
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * Each side of docked panels can be made wider and narrower by dragging the
 * separator between it and the slice view with the mouse, as the user does.
 * The side is first widened by code (resizeDocks()), so that it can also be
 * dragged narrower, and put back at the end.
 *
 **/
void TestProjectLifecycle::dockSidesCanBeDraggedWiderAndNarrower()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_dock_drag");
    spec.slices = 3;
    spec.seed = 97;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    auto settle = []()
    {
        for (int i = 0; i < 5; i++)
        {
            QCoreApplication::processEvents();
        }
    };
    // A panel on screen on the side (a panel tabbed behind another is "visible" but off screen)
    auto shownOn = [window](Qt::DockWidgetArea area) -> QDockWidget *
    {
        for (QDockWidget *dock : window->findChildren<QDockWidget *>())
        {
            if (dock->isVisible() && !dock->isFloating() && window->dockWidgetArea(dock) == area && !dock->visibleRegion().isEmpty())
            {
                return dock;
            }
        }
        return nullptr;
    };
    settle();
    const int separatorWidth = window->style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, window);
    QStringList problems;
    for (const Qt::DockWidgetArea area : {Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea})
    {
        QDockWidget *dock = shownOn(area);
        QVERIFY(dock != nullptr);
        const QString side = area == Qt::LeftDockWidgetArea ? QStringLiteral("left") : QStringLiteral("right");
        const int startWidth = dock->width();
        window->resizeDocks({dock}, {startWidth + 100}, Qt::Horizontal);
        settle();
        // The separator between the side and the slice view, in window coordinates
        auto separatorPoint = [window, dock, area, separatorWidth]()
        {
            const QRect geometry = dock->geometry();
            const int x = area == Qt::LeftDockWidgetArea ? geometry.right() + 1 + separatorWidth / 2 : geometry.left() - 1 - separatorWidth / 2;
            return QPoint(x, geometry.center().y());
        };
        // Mouse events with the left button held throughout (QTest::mouseMove() sends no buttons)
        auto drag = [window, &separatorPoint, &settle](int dx)
        {
            const QPoint from = separatorPoint();
            auto send = [window](QEvent::Type type, const QPoint &at, Qt::MouseButton button, Qt::MouseButtons held)
            {
                QMouseEvent event(type, QPointF(at), QPointF(window->mapToGlobal(at)), button, held, Qt::NoModifier);
                QApplication::sendEvent(window, &event);
            };
            send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            for (int step = 1; step <= 4; step++)
            {
                send(QEvent::MouseMove, from + QPoint(dx * step / 4, 0), Qt::NoButton, Qt::LeftButton);
                settle();
            }
            send(QEvent::MouseButtonRelease, from + QPoint(dx, 0), Qt::LeftButton, Qt::NoButton);
            settle();
        };
        const int outward = area == Qt::LeftDockWidgetArea ? 1 : -1;
        const int before = dock->width();
        drag(-40 * outward);
        const int narrowed = dock->width();
        if (narrowed >= before)
        {
            problems << QStringLiteral("%1 side: dragging its separator inwards left it %2 px (was %3)").arg(side).arg(narrowed).arg(before);
        }
        drag(40 * outward);
        const int widened = dock->width();
        if (widened <= narrowed)
        {
            problems << QStringLiteral("%1 side: dragging its separator outwards left it %2 px (was %3)").arg(side).arg(widened).arg(narrowed);
        }
        window->resizeDocks({dock}, {startWidth}, Qt::Horizontal);
        settle();
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * The left side can be made as narrow as the widest controls on it need
 * (the Main Toolbox's), however many panels share it. Before, it stopped at
 * 286 px: the slice list of the Slice Selector (tabbed behind the toolbox)
 * would not go below its preferred width, and the toolbox and Undo History
 * kept the 180 px of the form though their controls needed less.
 *
 **/
void TestProjectLifecycle::leftSideShrinksToItsWidestControls()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_left_side_width");
    spec.slices = 3;
    spec.seed = 101;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    auto settle = []()
    {
        for (int i = 0; i < 5; i++)
        {
            QCoreApplication::processEvents();
        }
    };
    settle();
    QDockWidget *toolbox = window->dockWidget_Main;
    QVERIFY(toolbox->isVisible() && window->dockWidgetArea(toolbox) == Qt::LeftDockWidgetArea);
    QScrollArea *scrollArea = qobject_cast<QScrollArea *>(toolbox->widget());
    QVERIFY(scrollArea != nullptr);
    // What the toolbox's controls need, beside the scroll bar and the scroll area's frame
    const int controlsNeed = scrollArea->widget()->minimumSizeHint().width() + scrollArea->verticalScrollBar()->sizeHint().width()
                             + 2 * scrollArea->frameWidth();
    // The panel on screen on the side (a panel tabbed behind another keeps an old width)
    QDockWidget *shown = nullptr;
    for (QDockWidget *dock : window->findChildren<QDockWidget *>())
    {
        if (dock->isVisible() && !dock->isFloating() && window->dockWidgetArea(dock) == Qt::LeftDockWidgetArea && !dock->visibleRegion().isEmpty())
        {
            shown = dock;
            break;
        }
    }
    QVERIFY(shown != nullptr);
    const int startWidth = shown->width();
    window->resizeDocks({shown}, {1}, Qt::Horizontal);
    settle();
    const int narrowest = shown->width();
    window->resizeDocks({shown}, {startWidth}, Qt::Horizontal);
    settle();
    QVERIFY2(narrowest <= controlsNeed, qPrintable(QStringLiteral("the left side stops at %1 px; the toolbox's controls need %2 px")
                                                     .arg(narrowest).arg(controlsNeed)));
}

/**
 *
 * Alt+F1 shows and hides the Undo History panel, as F1 to F9 do the other
 * panels, and no other command has it.
 *
 **/
void TestProjectLifecycle::undoHistoryPanelHasItsOwnShortcut()
{
    MainWindow *window = Harness::window();
    const QKeySequence altF1(Qt::ALT | Qt::Key_F1);
    QDockWidget *undoDock = window->findChild<QDockWidget *>(QStringLiteral("DockUndoHistory"));
    QVERIFY(undoDock != nullptr);
    QVERIFY(undoDock->toggleViewAction()->shortcuts().contains(altF1));
    QStringList others;
    for (QAction *action : window->findChildren<QAction *>())
    {
        if (action != undoDock->toggleViewAction() && action->shortcuts().contains(altF1))
        {
            others << action->text();
        }
    }
    QVERIFY2(others.isEmpty(), qPrintable(QStringLiteral("Alt+F1 is also on: ") + others.join(QStringLiteral(", "))));
}

/**
 *
 * Before a project is open, the menus and panels that work on one are
 * disabled; opening a project enables them. Before, the Masks menu and every
 * panel but Generate could be used with no project open.
 *
 **/
void TestProjectLifecycle::projectControlsWaitForAProject()
{
    const QStringList projectMenus = {QStringLiteral("menuMode"), QStringLiteral("menuSliceSpacing"), QStringLiteral("menuOutput"),
                                      QStringLiteral("menuUndo"), QStringLiteral("menuBrush"), QStringLiteral("menuMasks"),
                                      QStringLiteral("menuSegments"), QStringLiteral("menuCurves"), QStringLiteral("menuML")
                                     };
    const QStringList projectDocks = {QStringLiteral("dockWidget_Main"), QStringLiteral("dockWidget_Generate"), QStringLiteral("SliceSelector"),
                                      QStringLiteral("DockMasksSettings"), QStringLiteral("DockSegmentsSettings"),
                                      QStringLiteral("DockCurvesSettings"), QStringLiteral("DockOutputSettings")
                                     };
    const QStringList enabledAtStart = Harness::enabledBeforeAnyProject();
    QStringList problems;
    for (const QString &name : projectMenus + projectDocks)
    {
        if (enabledAtStart.contains(name))
        {
            problems << name + QStringLiteral(" was enabled with no project open");
        }
    }

    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_project_controls");
    spec.slices = 3;
    spec.seed = 89;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    for (const QString &name : projectMenus)
    {
        const QMenu *menu = window->findChild<QMenu *>(name);
        if (menu == nullptr || !menu->isEnabled())
        {
            problems << name + QStringLiteral(" is not enabled with a project open");
        }
    }
    for (const QString &name : projectDocks)
    {
        const QDockWidget *dock = window->findChild<QDockWidget *>(name);
        if (dock == nullptr || !dock->isEnabled())
        {
            problems << name + QStringLiteral(" is not enabled with a project open");
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * In the Masks, Segments, Curves and Output panels the name column takes the
 * tree's spare width, so the columns fill the tree, also after the panel is
 * widened; it is never narrower than its names (a long one scrolls the tree
 * sideways rather than being cut). Before, the last column took the spare
 * width.
 *
 **/
void TestProjectLifecycle::panelTreeNameColumnsFillTheTree()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_tree_columns");
    spec.slices = 3;
    spec.seed = 83;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    QList<QDockWidget *> docks = {window->DockMasksSettings, window->DockSegmentsSettings, window->DockCurvesSettings, window->DockOutputSettings};
    QList<bool> wasVisible;
    for (QDockWidget *dock : std::as_const(docks))
    {
        wasVisible << dock->isVisible();
        dock->setVisible(true);
    }
    const int outputTab = window->outputTabs->currentIndex();
    auto restore = qScopeGuard([&docks, &wasVisible, window, outputTab]()
    {
        for (int i = 0; i < docks.count(); i++)
        {
            docks[i]->setVisible(wasVisible[i]);
        }
        window->outputTabs->setCurrentIndex(outputTab);
        QCoreApplication::processEvents();
    });
    window->outputTabs->setCurrentWidget(window->outputObjectsPanel);
    auto settle = []()
    {
        for (int i = 0; i < 5; i++)
        {
            QCoreApplication::processEvents();
        }
    };
    settle();
    const QList<QPair<QTreeWidget *, int>> trees = {{window->masksPanel->masksTreeWidget, 1}, {window->segmentsPanel->segmentsTreeWidget, 1},
        {window->curvesPanel->curvesTreeWidget, 0}, {window->outputObjectsPanel->outputObjectsTreeWidget, 0}
    };
    QStringList problems;
    auto check = [&trees, &problems](const QString &when)
    {
        for (const QPair<QTreeWidget *, int> &tree : trees)
        {
            QHeaderView *header = tree.first->header();
            int columns = 0;
            for (int i = 0; i < header->count(); i++)
            {
                if (!header->isSectionHidden(i)) columns += header->sectionSize(i);
            }
            const int names = qMax(static_cast<QAbstractItemView *>(tree.first)->sizeHintForColumn(tree.second), header->sectionSizeHint(tree.second));
            const int viewport = tree.first->viewport()->width();
            if (columns < viewport || (columns > viewport && header->sectionSize(tree.second) > names))
            {
                problems << QStringLiteral("%1 %2: columns %3 px wide in a %4 px tree").arg(when, tree.first->objectName()).arg(columns).arg(viewport);
            }
            if (header->sectionSize(tree.second) < names)
            {
                problems << QStringLiteral("%1 %2: name column %3 px, names need %4").arg(when, tree.first->objectName()).arg(header->sectionSize(tree.second)).arg(names);
            }
        }
    };
    check(QStringLiteral("at first:"));
    QList<QList<int>> widthsBefore;
    for (const QPair<QTreeWidget *, int> &tree : trees)
    {
        QList<int> widths;
        for (int i = 0; i < tree.first->header()->count(); i++) widths << tree.first->header()->sectionSize(i);
        widthsBefore << widths;
    }
    QDockWidget *right = window->DockMasksSettings;
    window->resizeDocks({right}, {right->width() + 120}, Qt::Horizontal);
    settle();
    check(QStringLiteral("widened:"));
    for (int t = 0; t < trees.count(); t++)
    {
        // The name column takes the new width; the others keep theirs
        QHeaderView *header = trees[t].first->header();
        for (int i = 0; i < header->count(); i++)
        {
            if (i == trees[t].second && header->sectionSize(i) <= widthsBefore[t][i])
            {
                problems << QStringLiteral("widened: %1: name column stayed %2 px").arg(trees[t].first->objectName()).arg(header->sectionSize(i));
            }
            if (i != trees[t].second && !header->isSectionHidden(i) && header->sectionSize(i) != widthsBefore[t][i])
            {
                problems << QStringLiteral("widened: %1: column %2 went from %3 to %4 px").arg(trees[t].first->objectName()).arg(i).arg(widthsBefore[t][i]).arg(header->sectionSize(i));
            }
        }
    }
    window->masksPanel->masksTreeWidget->topLevelItem(0)->setText(1, QString(80, QLatin1Char('W')));
    settle();
    check(QStringLiteral("long name:"));
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

/**
 *
 * Closing a panel gives its height to the others on that side; showing it
 * again gives it back, so the 3D preview (or any panel) returns to the
 * height it had rather than keeping the space it was lent.
 *
 **/
void TestProjectLifecycle::panelGetsItsHeightBackWhenShownAgain()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_panel_heights");
    spec.slices = 3;
    spec.seed = 73;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    auto settle = []()
    {
        for (int i = 0; i < 5; i++)
        {
            QCoreApplication::processEvents();
        }
    };
    window->DockPreview3D->setVisible(true);
    window->DockMasksSettings->setVisible(true);
    window->dockWidget_Generate->setVisible(true);
    settle();
    const int previewHeight = window->DockPreview3D->height();
    const int masksHeight = window->DockMasksSettings->height();
    const int generateHeight = window->dockWidget_Generate->height();

    for (QDockWidget *panel : {window->DockMasksSettings, window->dockWidget_Generate})
    {
        panel->setVisible(false);
        settle();
        panel->setVisible(true);
        settle();
    }
    const QString heights = QStringLiteral("preview %1 -> %2, masks %3 -> %4, generate %5 -> %6")
                            .arg(previewHeight).arg(window->DockPreview3D->height()).arg(masksHeight)
                            .arg(window->DockMasksSettings->height()).arg(generateHeight).arg(window->dockWidget_Generate->height());
    QVERIFY2(qAbs(window->DockPreview3D->height() - previewHeight) <= 2, qPrintable(heights));
    QVERIFY2(qAbs(window->DockMasksSettings->height() - masksHeight) <= 2, qPrintable(heights));
    QVERIFY2(qAbs(window->dockWidget_Generate->height() - generateHeight) <= 2, qPrintable(heights));
}

/**
 *
 * Every panel has a close button. Closing a panel with it hides the panel,
 * unticks its Window menu item and records it as hidden in the project, as
 * unticking the menu item does; ticking the item shows it again.
 *
 **/
void TestProjectLifecycle::panelCloseButtonUnticksItsMenuItem()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_panel_close");
    spec.slices = 3;
    spec.seed = 79;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();

    struct Panel
    {
        QDockWidget *dock;
        QAction *action;
        bool (*shown)(const ProjectPanelSettings &); /// The project's setting for the panel, or null if it has none
    };
    const QList<Panel> panels =
    {
        {window->dockWidget_Main, window->actionMainToolbox, [](const ProjectPanelSettings &p) { return p.showToolbox; }},
        {window->SliceSelector, window->actionSliceSelector, [](const ProjectPanelSettings &p) { return p.showSliceSelector; }},
        {window->dockWidget_Generate, window->actionGeneration, [](const ProjectPanelSettings &p) { return p.showGeneration; }},
        {window->DockMasksSettings, window->actionMasks, [](const ProjectPanelSettings &p) { return p.showMasks; }},
        {window->DockSegmentsSettings, window->actionSegments, [](const ProjectPanelSettings &p) { return p.showSegments; }},
        {window->DockCurvesSettings, window->actionCurves, [](const ProjectPanelSettings &p) { return p.showCurves; }},
        {window->DockOutputSettings, window->actionOutput, [](const ProjectPanelSettings &p) { return p.showOutput; }},
        {window->DockHist, window->actionHistorgram, [](const ProjectPanelSettings &p) { return p.showHistogram; }},
        {window->DockInfo, window->actionInfo, [](const ProjectPanelSettings &p) { return p.showInfo; }},
        {window->DockPreview3D, window->action3DPreview, [](const ProjectPanelSettings &p) { return p.show3DPreview; }},
        {window->DockGenerateTestData, window->actionGenerateTestData, nullptr},
        {window->undoHistoryDock(), window->undoHistoryDock()->toggleViewAction(), nullptr},
    };

    QStringList problems;
    for (const Panel &panel : panels)
    {
        const QString name = panel.dock->objectName();
        const bool wasVisible = panel.dock->isVisible();
        const bool wasChecked = panel.action->isChecked();
        if (!panel.dock->features().testFlag(QDockWidget::DockWidgetClosable))
        {
            problems << name + QStringLiteral(": no close button");
            continue;
        }
        if (!panel.action->isChecked())
        {
            panel.action->trigger();
        }
        QCoreApplication::processEvents();
        panel.dock->close(); // what the close button does
        QCoreApplication::processEvents();
        if (panel.dock->isVisible() || panel.action->isChecked()
                || (panel.shown && panel.shown(requireProject()->panelSettings())))
        {
            problems << QStringLiteral("%1 after close: visible %2, ticked %3").arg(name).arg(panel.dock->isVisible())
                     .arg(panel.action->isChecked());
        }
        panel.action->trigger();
        QCoreApplication::processEvents();
        if (!panel.dock->isVisible() || !panel.action->isChecked() || (panel.shown && !panel.shown(requireProject()->panelSettings())))
        {
            problems << name + QStringLiteral(": not shown again by its menu item");
        }
        if (panel.action->isChecked() != wasChecked)
        {
            panel.action->trigger();
        }
        panel.dock->setVisible(wasVisible);
        QCoreApplication::processEvents();
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
}

void TestProjectLifecycle::cleanup()
{
    // Every pixel buffer access, in the program and the test, held the lock
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

/**
 *
 * File > New on a full resolution stack: every global it sets, and the blank
 * working files it writes for every slice.
 *
 **/
void TestProjectLifecycle::newProjectFullResolution()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_full");
    spec.width = 98;
    spec.height = 75;
    spec.slices = 12;
    spec.seed = 11;

    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().fileCount, spec.slices);
    QCOMPARE(requireProject()->geometry().fwidth, spec.width);
    QCOMPARE(requireProject()->geometry().fheight, spec.height);

    VERIFY_GOLDEN(QStringLiteral("lifecycle_new_full_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_new_full_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * File > New with 2x downsampling and an odd output width, which exercises the
 * fwidth4 row padding used throughout the code.
 *
 **/
void TestProjectLifecycle::newProjectDownsampled()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_downsampled");
    spec.width = 122;
    spec.height = 96;
    spec.slices = 9;
    spec.seed = 23;

    QString error;
    QVERIFY2(Harness::createProject(spec, 2, &error), qPrintable(error));
    QCOMPARE(requireProject()->geometry().colMonoScale, 2);
    QCOMPARE(requireProject()->geometry().fwidth, 61);
    QCOMPARE(requireProject()->geometry().fheight, 48);
    QCOMPARE(requireProject()->geometry().fwidth4, 64);

    VERIFY_GOLDEN(QStringLiteral("lifecycle_new_downsampled_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_new_downsampled_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Save, open something else, reopen: everything the .spe stores must come back
 * unchanged, and the reopened state must match its golden file.
 *
 **/
void TestProjectLifecycle::saveAndReopenRoundTrip()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_roundtrip");
    spec.slices = 8;
    spec.seed = 37;

    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    // Change a spread of stored settings so the round trip covers more than defaults.
    requireProject()->segments()[0]->linPercent[0] = 70;
    requireProject()->segments()[0]->linPercent[1] = 20;
    requireProject()->segments()[0]->linPercent[2] = 10;
    requireProject()->segments()[0]->rangeBase = 40;
    requireProject()->segments()[0]->rangeTop = 180;
    requireProject()->setPixPerMM(12.5);
    requireProject()->setSlicePerMM(4.25);
    requireProject()->updateOutputSettings([](ProjectOutputSettings &output)
    {
        output.maxTriangles = 2500;
    });
    Harness::gotoSlice(5);
    Harness::gotoSlice(2);

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    QVERIFY(QFile::exists(speFile));
    const QStringList saved = dumpPersistentSettings(Harness::projectRoot());

    DatasetSpec other;
    other.name = QStringLiteral("lifecycle_roundtrip_other");
    other.slices = 4;
    other.seed = 41;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    const QStringList reopened = dumpPersistentSettings(Harness::projectRoot());
    for (int i = 0; i < qMin(saved.count(), reopened.count()); i++)
    {
        QCOMPARE(reopened.at(i), saved.at(i));
    }
    QCOMPARE(reopened.count(), saved.count());

    VERIFY_GOLDEN(QStringLiteral("lifecycle_reopened_state"), dumpProjectState(Harness::projectRoot()));
}

/**
 *
 * Opening a project after another one must not carry over segments, masks,
 * curves, output objects or buffers from the first.
 *
 **/
void TestProjectLifecycle::switchingProjectsResetsState()
{
    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_switch_first");
    first.slices = 6;
    first.seed = 53;
    QString error;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));
    Harness::invokeWindowSlot("on_segmentAdd_pressed");
    Harness::invokeWindowSlot("on_maskAdd_pressed");
    Harness::processEvents();
    Harness::fixRandomColours();
    QCOMPARE(requireProject()->segmentCount(), 2);

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_switch_second");
    second.width = 64;
    second.height = 48;
    second.slices = 5;
    second.seed = 59;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_switched_state"), dumpProjectState(Harness::projectRoot()));
}

/**
 *
 * File > New, Open and Import replace the project (replaceWithFreshProject()):
 * nothing in the window keeps the old one alive afterwards (machine learning
 * and its cache included), so its slice cache, undo history and buffers are
 * freed before the new project is read.
 *
 **/
void TestProjectLifecycle::replacingTheProjectFreesTheOldOne()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_replace_frees");
    spec.slices = 4;
    spec.seed = 61;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QVERIFY(Harness::waitForPreviewIdle(10000));
    Harness::stopBackgroundTimers();
    QWeakPointer<Project> old = requireProject().toWeakRef();
    Harness::window()->replaceWithFreshProject();
    const bool freed = old.isNull();

    // Leave the window with a project of its own again. The fresh project was
    // never started: File > New must not save it first, as it saves an open one
    guiState().setActive(false);
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QVERIFY2(freed, "the replaced project was still alive");
}

/**
 *
 * Output visible image set keeps the window usable while it writes (choosing
 * it again cancels), so the commands that replace the project (New, Open,
 * Open Recent, More, Import) are disabled until it is done: it would carry on
 * with the old project. Afterwards they are enabled again.
 *
 **/
void TestProjectLifecycle::imageSetExportBlocksReplacingTheProject()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_image_set_blocks");
    spec.slices = 12;
    spec.seed = 67;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    const QList<QAction *> replacing = {window->actionNew, window->actionOpen, window->actionImport, window->actionMore,
                                        window->menuOpenRecent->menuAction()
                                       };
    auto enabledStates = [&replacing]()
    {
        QStringList states;
        for (const QAction *action : replacing) states << (action->isEnabled() ? QStringLiteral("on") : QStringLiteral("off"));
        return states.join(QStringLiteral(" "));
    };
    const QString before = enabledStates();
    QCOMPARE(before, QStringLiteral("on on on on on"));

    const QString imageFolder = Harness::projectRoot() + QStringLiteral("/image_set");
    QDir(imageFolder).removeRecursively();
    QVERIFY(QDir().mkpath(imageFolder));
    DialogResponder::instance()->answerNextFileDialog(imageFolder);
    QString during;
    QTimer watch;
    QObject::connect(&watch, &QTimer::timeout, window, [&]()
    {
        if (QDir(imageFolder).entryList({QStringLiteral("*.png")}, QDir::Files).count() >= 3)
        {
            watch.stop();
            during = enabledStates();
            Harness::invokeWindowSlot("on_actionOutputVisibleImageSet_triggered"); //cancel
        }
    });
    watch.start(10);
    Harness::invokeWindowSlot("on_actionOutputVisibleImageSet_triggered");
    watch.stop();
    DialogResponder::instance()->reset();

    QCOMPARE(during, QStringLiteral("off off off off off"));
    QCOMPARE(enabledStates(), before);
}

/**
 *
 * Deleting the New project dialog clears its file list while its children are
 * being deleted; that list's signals must not reach the dialog then (its line
 * edit is already gone). Caught by the AddressSanitizer build every time; an
 * ordinary build crashed now and then.
 *
 **/
void TestProjectLifecycle::newProjectDialogClosesWithFilesListed()
{
    for (int round = 0; round < 3; round++)
    {
        NewProjectDialog *dialog = new NewProjectDialog();
        dialog->hideCopy(); // the New project form, which watches the file list
        dialog->listFiles->addItem(QStringLiteral("a.png"));
        dialog->listFiles->addItem(QStringLiteral("b.png"));
        dialog->lineEdit->setText(QStringLiteral("project"));
        QVERIFY(dialog->buttonBox->button(QDialogButtonBox::Ok)->isEnabled());
        QAbstractItemModel *model = dialog->listFiles->model();
        // When the line edit is gone the list has yet to clear its model: nothing of the dialog may still listen to it
        bool listenedAfterLineEditGone = false;
        connect(dialog->lineEdit, &QObject::destroyed, [&]()
        {
            listenedAfterLineEditGone = QObject::disconnect(model, nullptr, dialog, nullptr);
        });
        delete dialog;
        QVERIFY(!listenedAfterLineEditGone);
    }
}

/**
 *
 * A project saved before Add mask stopped at MAX_MASKS (696ab2c) can hold
 * more masks than a pixel's one-byte mask number can name. Opening it keeps
 * masks 0 to MAX_MASKS - 1, drops the rest from the selection and the output
 * objects, and says so once.
 *
 **/
void TestProjectLifecycle::openingCapsTheMaskCount()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_mask_cap");
    spec.slices = 3;
    spec.seed = 71;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const ProjectPtr project = requireProject();
    while (project->maskSettings().count() < MAX_MASKS + 3)
    {
        project->addMaskSetting(new Mask(*project, QStringLiteral("Mask")));
        project->adjustMaxUsedMask(1);
    }
    project->setSelectedMask(MAX_MASKS + 1);
    OutputObject *object = new OutputObject(*project, QStringLiteral("Object"));
    object->componentMasks = {1, MAX_MASKS + 1, 2};
    object->componentSegments = {0, 0, 0};
    project->addOutputObject(object);
    project->adjustOutputObjectsCount(1);
    Harness::saveProject();
    const QString speFile = Harness::settingsFile();

    DialogResponder::instance()->reset();
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    const ProjectPtr opened = requireProject();
    QCOMPARE(opened->maskSettings().count(), MAX_MASKS);
    QCOMPARE(opened->maxUsedMask(), MAX_MASKS - 1);
    QVERIFY(opened->selectedMask() < MAX_MASKS);
    QCOMPARE(opened->outputObjectsCount(), project->outputObjectsCount());
    QCOMPARE(opened->outputObjects().last()->componentMasks, QList<int>({1, 2}));
    QCOMPARE(opened->outputObjects().last()->componentSegments, QList<int>({0, 0}));
    int told = 0;
    for (const QString &message : DialogResponder::instance()->messages())
    {
        if (message.contains(QString::number(MAX_MASKS + 3)) && message.contains(QString::number(MAX_MASKS))) told++;
    }
    QCOMPARE(told, 1);
}

/**
 *
 * Project notes: typed into the notes box, saved with the project, and shown
 * again on reopen. Records what File > New does to the notes of the previous
 * project, whatever that is, so migrating Notes cannot change it unnoticed.
 *
 **/
void TestProjectLifecycle::notesFollowTheProject()
{
    auto notesState = [](const QString &when) -> QStringList
    {
        QString box = Harness::window()->plainTextEdit->toPlainText();
        QString stored = requireProject()->notes();
        return {
            when + QStringLiteral(" Notes = ") + stored.replace(QLatin1Char('\n'), QStringLiteral("\\n")),
            when + QStringLiteral(" box = ") + box.replace(QLatin1Char('\n'), QStringLiteral("\\n"))};
    };

    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_notes_first");
    first.slices = 4;
    first.seed = 31;
    QString error;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));
    QStringList lines = notesState(QStringLiteral("new"));

    Harness::window()->plainTextEdit->setPlainText(QStringLiteral("Specimen A\nsecond line"));
    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    lines += notesState(QStringLiteral("saved"));

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_notes_second");
    second.slices = 3;
    second.seed = 32;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    lines += notesState(QStringLiteral("other-new"));

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    lines += notesState(QStringLiteral("reopened"));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_notes"), lines);
}

/**
 *
 * The machine-learning settings (incremental sampling, sample percentage,
 * tree depth, tree count, minimum sample count, the feature list) and the
 * window layout: saved with the project, shown again on reopen. Records what
 * File > New does to them for the next project, so moving them out of the
 * controls cannot change it unnoticed.
 *
 **/
void TestProjectLifecycle::machineLearningSettingsAndLayoutFollowTheProject()
{
    MainWindow *window = Harness::window();
    if (window->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }
    GenerationPanel *panel = window->generationPanel;
    const QByteArray layoutBefore = window->saveState();
    const bool incrementalBefore = window->actionIncrementalSampling->isChecked();
    const int samplingBefore = panel->spinBoxMLSampling->value();
    const int depthBefore = panel->spinBoxMLDepth->value();
    const int treesBefore = panel->spinBoxMLTrees->value();
    const int minimumBefore = panel->spinBoxMinSampleCount->value();

    const auto state = [&](const QString &when) -> QStringList
    {
        QStringList features;
        for (int row = 0; row < panel->tblMLFeatureList->rowCount(); row++)
        {
            QTableWidgetItem *active = panel->tblMLFeatureList->item(row, 0);
            features << QStringLiteral("%1%2").arg(active != nullptr && active->checkState() == Qt::Checked ? QStringLiteral("+") : QStringLiteral("-"),
                                                   panel->tblMLFeatureList->item(row, 1) != nullptr ? panel->tblMLFeatureList->item(row, 1)->text() : QString());
        }
        QStringList docks;
        for (QDockWidget *dock : window->findChildren<QDockWidget *>())
        {
            docks << QStringLiteral("%1:%2").arg(dock->objectName()).arg(static_cast<int>(window->dockWidgetArea(dock)));
        }
        docks.sort();
        return {
            when + QStringLiteral(" ML = incremental %1, sampling %2, depth %3, trees %4, minimum %5")
                .arg(window->actionIncrementalSampling->isChecked()).arg(panel->spinBoxMLSampling->value()).arg(panel->spinBoxMLDepth->value())
                .arg(panel->spinBoxMLTrees->value()).arg(panel->spinBoxMinSampleCount->value()),
            when + QStringLiteral(" features = ") + features.join(QStringLiteral(", ")),
            when + QStringLiteral(" docks = ") + docks.join(QStringLiteral(" "))};
    };

    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_ml_settings_first");
    first.slices = 4;
    first.seed = 33;
    QString error;
    QVERIFY2(Harness::createProject(first, 2, &error), qPrintable(error));
    QStringList lines = state(QStringLiteral("new"));

    window->actionIncrementalSampling->setChecked(!incrementalBefore);
    panel->spinBoxMLSampling->setValue(35);
    panel->spinBoxMLDepth->setValue(17);
    panel->spinBoxMLTrees->setValue(120);
    panel->spinBoxMinSampleCount->setValue(7);
    window->applyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
    panel->tblMLFeatureList->clearSelection();
    panel->tblMLFeatureList->selectRow(1);
    Harness::invokeWindowSlot("on_btnMLDeactivateFeature_clicked");
    window->addDockWidget(Qt::LeftDockWidgetArea, window->DockCurvesSettings);
    Harness::processEvents(50);
    lines += state(QStringLiteral("changed"));
    Harness::saveProject();
    const QString speFile = Harness::settingsFile();

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_ml_settings_second");
    second.slices = 3;
    second.seed = 34;
    QVERIFY2(Harness::createProject(second, 2, &error), qPrintable(error));
    lines += state(QStringLiteral("other-new"));
    // Other values in the other project, so reopening has to restore them
    window->actionIncrementalSampling->setChecked(incrementalBefore);
    panel->spinBoxMLSampling->setValue(60);
    panel->spinBoxMLDepth->setValue(25);
    panel->spinBoxMLTrees->setValue(300);
    panel->spinBoxMinSampleCount->setValue(12);
    window->addDockWidget(Qt::RightDockWidgetArea, window->DockCurvesSettings);
    Harness::processEvents(50);
    lines += state(QStringLiteral("other-changed"));
    Harness::saveProject();

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    Harness::processEvents(50);
    lines += state(QStringLiteral("reopened"));

    // Back to how the window was, for the tests that follow
    window->restoreState(layoutBefore);
    window->actionIncrementalSampling->setChecked(incrementalBefore);
    panel->spinBoxMLSampling->setValue(samplingBefore);
    panel->spinBoxMLDepth->setValue(depthBefore);
    panel->spinBoxMLTrees->setValue(treesBefore);
    panel->spinBoxMinSampleCount->setValue(minimumBefore);

    VERIFY_GOLDEN(QStringLiteral("lifecycle_ml_settings"), lines);
}

/**
 *
 * A segment image that cannot be read when its slice is shown: the user is
 * asked (Retry now, or Continue without it), may fix the file, and Retry now
 * reads it again until it loads. (Until 2027 a warning said it would try
 * again, with no way out; the Failures suite covers Continue without it.)
 *
 **/
void TestProjectLifecycle::segmentImageThatFailsToLoadIsRetried()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_segment_retry");
    spec.slices = 4;
    spec.seed = 35;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::gotoSlice(2);
    const QString before = Harness::currentSliceFingerprint();
    Harness::gotoSlice(0);
    Harness::saveProject();
    requireProject()->sliceWriter().flush();

    const QString baseName = QFileInfo(requireProject()->slices().fullFiles.at(2)).completeBaseName();
    QString path = QDir::fromNativeSeparators(Harness::projectRoot()) + QLatin1Char('/') + requireProject()->settingsFileName() + QStringLiteral("/s1_") + baseName;
    path += QFile::exists(path + QStringLiteral(".bmp")) ? QStringLiteral(".bmp") : QStringLiteral(".png");
    QFile file(path);
    QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(path));
    const QByteArray good = file.readAll();
    file.close();
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("not an image");
    file.close();

    QStringList lines;
    int warnings = 0;
    // Answers the question with Retry now; with @p repair, the user fixes the file first
    const auto answer = [&](bool repair)
    {
        DialogResponder::instance()->pushHandler([ &, repair](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr) return false;
            warnings++;
            lines << box->windowTitle() + QStringLiteral(": ") + box->text().replace(QDir::toNativeSeparators(path), QStringLiteral("<file>")).replace(path, QStringLiteral("<file>")).replace(QLatin1Char('\n'), QStringLiteral("\\n"));
            if (repair)
            {
                QFile repaired(path);
                if (repaired.open(QIODevice::WriteOnly | QIODevice::Truncate))
                {
                    repaired.write(good);
                }
            }
            for (QAbstractButton *button : box->buttons())
            {
                if (button->text() == QStringLiteral("Retry now"))
                {
                    button->click();
                    return true;
                }
            }
            box->reject();
            return true;
        });
    };
    answer(false);
    answer(true);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(2);
    lines << QStringLiteral("answers left = %1").arg(DialogResponder::instance()->pendingHandlers());
    DialogResponder::instance()->reset();
    lines << QStringLiteral("warnings = %1").arg(warnings);
    lines << QStringLiteral("slice matches = %1").arg(Harness::currentSliceFingerprint() == before);

    VERIFY_GOLDEN(QStringLiteral("lifecycle_segment_retry"), lines);
}

/**
 *
 * File notes: typed into the File > New dialog, saved with the project,
 * restored on reopen and shown in the recent files list. Records what each
 * step does today, so migrating FileNotes cannot change it unnoticed.
 *
 **/
void TestProjectLifecycle::fileNotesFollowTheProject()
{
    auto fileNotesState = [](const QString &when) -> QStringList
    {
        QString stored = requireProject()->fileNotes();
        const QList<RecentFiles> recentFiles = appSettings().recentFiles();
        QString recent = recentFiles.isEmpty() ? QStringLiteral("<none>") : recentFiles.first().notes;
        QString recentFile = recentFiles.isEmpty() ? QString() : QFileInfo(recentFiles.first().file).fileName();
        return {
            when + QStringLiteral(" FileNotes = ") + stored.replace(QLatin1Char('\n'), QStringLiteral("\\n")),
            when + QStringLiteral(" recent[0] = ") + recentFile + QStringLiteral(" : ") + recent.replace(QLatin1Char('\n'), QStringLiteral("\\n"))};
    };

    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_filenotes_first");
    first.slices = 4;
    first.seed = 41;
    first.notes = QStringLiteral("CT scan of specimen B\nvoxel 12 um");
    QString error;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));
    QStringList lines = fileNotesState(QStringLiteral("new"));

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    lines += fileNotesState(QStringLiteral("saved"));

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_filenotes_second");
    second.slices = 3;
    second.seed = 42;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    lines += fileNotesState(QStringLiteral("other-new"));

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    lines += fileNotesState(QStringLiteral("reopened"));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_filenotes"), lines);
}

/**
 *
 * The legacy sample array (SampleArraySize entries of 4 bytes, carried
 * through from older project files): saved, and restored on reopen. Records
 * what File > New does to it today, so migrating it cannot change that
 * unnoticed.
 *
 **/
void TestProjectLifecycle::sampleArrayFollowsTheProject()
{
    auto sampleState = [](const QString &when) -> QStringList
    {
        return {
            when + QStringLiteral(" SampleArraySize = ") + QString::number(requireProject()->sampleArraySize()),
            when + QStringLiteral(" SampleArray = ") + shortHash(requireProject()->sampleArray())};
    };

    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_samples_first");
    first.slices = 4;
    first.seed = 51;
    QString error;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));

    // File > New used to reset SampleArraySize but not SampleArray, so the
    // array carried into the next project ("other-new" in the golden). Each
    // New now starts a fresh project; clear it anyway however this test ends.
    auto restore = qScopeGuard([]()
    {
        requireProject()->setSampleArraySize(0);
        requireProject()->setSampleArray(QByteArray());
    });

    requireProject()->setSampleArraySize(3);
    requireProject()->setSampleArray(QByteArray("ABCDEFGHIJKL"));
    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    QStringList lines = sampleState(QStringLiteral("saved"));

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_samples_second");
    second.slices = 3;
    second.seed = 52;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    lines += sampleState(QStringLiteral("other-new"));

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    lines += sampleState(QStringLiteral("reopened"));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_samplearray"), lines);
}

/**
 *
 * Z sampling (zsparsity) above 1: File > New with every third slice of 12,
 * then save and reopen (the sampled file list is rebuilt from the full list on
 * load), then Change downsampling to every second slice. The working file list,
 * its count and the sampling must follow each step.
 *
 * A 4-slice project is created first so the state carried over from earlier
 * tests is always the same (it once fixed LastOutputFile, which File > New
 * took from the full slice count until 1d7558d).
 *
 **/
void TestProjectLifecycle::zSamplingFollowsTheProject()
{
    QString error;
    DatasetSpec other;
    other.name = QStringLiteral("lifecycle_zsampling_other");
    other.slices = 4;
    other.seed = 59;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));
    const QString otherSpeFile = Harness::settingsFile();

    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_zsampling");
    spec.slices = 12;
    spec.seed = 53;
    spec.zSparsity = 3;

    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::gotoSlice(2);
    VERIFY_GOLDEN(QStringLiteral("lifecycle_zsampling_new_state"), dumpProjectState(Harness::projectRoot()));

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();

    QVERIFY2(Harness::openProject(otherSpeFile, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_zsampling_reopened_state"), dumpProjectState(Harness::projectRoot()));

    {
        ResampleDialog dialog;
        dialog.spinBoxZ->setValue(2);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();
    VERIFY_GOLDEN(QStringLiteral("lifecycle_zsampling_resampled_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_zsampling_resampled_files"), dumpWorkingFiles(Harness::projectRoot()));
}

/**
 *
 * Slice spacing on a z-sampled project (12 slices, every second one used):
 * Change slice spacing on two working slices, then Set slice position on a
 * third, through the real dialogs. FullStretches holds a position for every
 * source slice and Stretches the sampled ones; both must survive save and
 * reopen. A 4-slice project is created first, as in zSamplingFollowsTheProject.
 *
 **/
/**
 *
 * The slice cache is keyed by slice number only. Opening a second project of
 * the same size after visiting every slice of the first must still show the
 * second project's own slices: what the editor loads straight after the open
 * must match a reload with the cache emptied.
 *
 **/
void TestProjectLifecycle::openingAnotherProjectReloadsItsSlices()
{
    QString error;
    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_cache_first");
    first.slices = 5;
    first.seed = 11;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));
    Harness::saveProject();
    const QString firstFile = Harness::settingsFile();

    DatasetSpec second = first;
    second.name = QStringLiteral("lifecycle_cache_second");
    second.seed = 12;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    Harness::saveProject();
    const QString secondFile = Harness::settingsFile();

    auto fingerprints = [&first]()
    {
        QStringList result;
        for (int slice = 0; slice < first.slices; slice++)
        {
            Harness::gotoSlice(slice);
            PixelBuffersLocker pixelsLocker(*requireProject());
            result.append(Harness::currentSliceFingerprint() + QStringLiteral(" | ") + hashImage(requireProject()->colourArray()));
        }
        Harness::gotoSlice(0);
        return result;
    };

    QVERIFY2(Harness::openProject(firstFile, &error), qPrintable(error));
    const QStringList firstSlices = fingerprints();
    QVERIFY2(Harness::openProject(secondFile, &error), qPrintable(error));
    const QStringList afterOpen = fingerprints();
    clearSliceCache(*requireProject());
    const QStringList reloaded = fingerprints();

    QVERIFY(afterOpen.first() != firstSlices.first());
    QCOMPARE(afterOpen, reloaded);
}

/**
 *
 * File > Open of a file that is not a SPIERSedit settings file must warn and
 * leave the open project as it was: still active, under its own file name, so
 * a later save cannot write it over the refused file.
 *
 **/
void TestProjectLifecycle::refusedSettingsFileKeepsTheOpenProject()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_refused_open");
    spec.slices = 4;
    spec.seed = 21;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::saveProject();
    const QString openFile = requireProject()->fullSettingsFileName();
    const QStringList stateBefore = dumpProjectState(Harness::projectRoot());

    const QString refusedPath = QDir(Harness::workRoot()).absoluteFilePath(QStringLiteral("not_spiers.spe"));
    const QByteArray refusedContents("This is not a SPIERSedit settings file");
    {
        QFile refused(refusedPath);
        QVERIFY(refused.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(refused.write(refusedContents), refusedContents.size());
    }

    DialogResponder::instance()->reset();
    QVERIFY(!Harness::openProject(refusedPath, &error));
    QVERIFY2(DialogResponder::instance()->messages().join(QStringLiteral("\n")).contains(QStringLiteral("is not a valid SPIERSedit file")),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral("\n"))));
    QVERIFY(guiState().active());
    QCOMPARE(requireProject()->fullSettingsFileName(), openFile);
    QCOMPARE(dumpProjectState(Harness::projectRoot()), stateBefore);

    Harness::saveProject();
    QFile refused(refusedPath);
    QVERIFY(refused.open(QIODevice::ReadOnly));
    QCOMPARE(refused.readAll(), refusedContents);
}

/**
 *
 * A .spe written before z sampling was added ends before the zsparsity field.
 * Opening one must give zsparsity 1 (every slice), not the 0 of a fresh
 * project: 0 maps every slice's curve to slice 0 and makes Resample think the
 * z sampling changed.
 *
 **/
void TestProjectLifecycle::olderFileWithoutZSamplingOpensUnsampled()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_old_no_zsparsity");
    spec.slices = 4;
    spec.seed = 23;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().zsparsity, 1);

    // Distinctive values, so the fields written after zsparsity can be found in the file.
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.yaw = 12.5;
        display.pitch = -3.25;
        display.roll = 7.75;
    });
    Harness::saveProject();
    const QString speFile = requireProject()->fullSettingsFileName();

    QByteArray marker;
    {
        QDataStream stream(&marker, QIODevice::WriteOnly);
        stream.setVersion(QDataStream::Qt_4_3);
        stream.setByteOrder(QDataStream::LittleEndian); // as writeProjectFile()
        stream << requireProject()->slices().zsparsity << requireProject()->brushSettings().threeD << requireProject()->brushSettings().sizeY << requireProject()->brushSettings().sizeZ
               << requireProject()->displaySettings().yaw << requireProject()->displaySettings().pitch << requireProject()->displaySettings().roll;
    }

    // New and Open save the open project first, so switch to another project
    // before cutting the file.
    DatasetSpec otherSpec;
    otherSpec.name = QStringLiteral("lifecycle_old_no_zsparsity_other");
    otherSpec.slices = 3;
    otherSpec.seed = 24;
    QVERIFY2(Harness::createProject(otherSpec, 1, &error), qPrintable(error));

    QFile file(speFile);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray contents = file.readAll();
    file.close();
    const qsizetype markerAt = contents.indexOf(marker);
    QVERIFY(markerAt > 0);
    QCOMPARE(contents.lastIndexOf(marker), markerAt);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(contents.left(markerAt)), markerAt);
    file.close();

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().zsparsity, 1);
    QCOMPARE(requireProject()->slices().fileCount, spec.slices);
}

/**
 *
 * A .spe written before "Segment brush applies locks" was added ends before
 * that value. Opening one while another project has the option ticked gives
 * the default, off, in the project and in the menu tick, as File > New does
 * (the tick used to keep the other project's state while the project had it
 * off).
 *
 **/
void TestProjectLifecycle::olderFileWithoutSegmentBrushLocksUnticksIt()
{
    QString error;
    MainWindow *window = Harness::window();
    auto setAppliesLocks = [window](bool applies)
    {
        requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
        {
            brushSettings.segmentAppliesLocks = applies;
        });
        window->actionSegmentBrushAppliesLocks->setChecked(applies);
    };
    auto readFile = [](const QString &name)
    {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };

    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_old_no_brush_locks");
    spec.slices = 3;
    spec.seed = 61;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString speFile = requireProject()->fullSettingsFileName();
    // The value's place in the file: the one byte that differs between saving it off and on
    setAppliesLocks(false);
    Harness::saveProject();
    const QByteArray withoutLocks = readFile(speFile);
    setAppliesLocks(true);
    Harness::saveProject();
    const QByteArray withLocks = readFile(speFile);
    QCOMPARE(withLocks.size(), withoutLocks.size());
    qsizetype valueAt = -1;
    for (qsizetype i = 0; i < withLocks.size(); i++)
    {
        if (withLocks.at(i) != withoutLocks.at(i))
        {
            QCOMPARE(valueAt, qsizetype(-1)); // one byte only
            valueAt = i;
        }
    }
    QVERIFY(valueAt > 0);

    // New and Open save the open project first, so switch to another project before cutting the file
    DatasetSpec otherSpec;
    otherSpec.name = QStringLiteral("lifecycle_old_no_brush_locks_other");
    otherSpec.slices = 3;
    otherSpec.seed = 62;
    QVERIFY2(Harness::createProject(otherSpec, 1, &error), qPrintable(error));
    setAppliesLocks(true);
    QFile file(speFile);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(withLocks.left(valueAt)), valueAt);
    file.close();

    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    QCOMPARE(requireProject()->brushSettings().segmentAppliesLocks, false);
    QCOMPARE(window->actionSegmentBrushAppliesLocks->isChecked(), false);

    // File > New starts with it off too
    setAppliesLocks(true);
    DatasetSpec newSpec;
    newSpec.name = QStringLiteral("lifecycle_old_no_brush_locks_new");
    newSpec.slices = 3;
    newSpec.seed = 63;
    QVERIFY2(Harness::createProject(newSpec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->brushSettings().segmentAppliesLocks, false);
    QCOMPARE(window->actionSegmentBrushAppliesLocks->isChecked(), false);
}

/**
 *
 * Recompress source files writes each slice's image in the new format and
 * only then deletes the original. A slice whose new file cannot be written
 * (here a folder stands in its way) keeps its original image, the project
 * still names it, and one message says so. The original used to be deleted
 * whether or not the new file was written, losing the source image.
 *
 **/
void TestProjectLifecycle::sourceRecompressionKeepsFilesItCannotWrite()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_recompress_blocked");
    spec.slices = 5;
    spec.seed = 81;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QStringList originals = requireProject()->slices().fullFiles;
    const int blockedSlice = 2;
    const QString blocked = originals.at(blockedSlice).left(originals.at(blockedSlice).lastIndexOf(QLatin1Char('.'))) + QStringLiteral(".bmp");
    QVERIFY(QDir().mkpath(blocked));
    auto removeBlock = qScopeGuard([blocked]()
    {
        QDir(blocked).removeRecursively();
    });

    {
        ProgressDialog recompress;
        recompressSourceFiles(*requireProject(), recompress, 0);
    }
    const QStringList files = requireProject()->slices().fullFiles;
    QCOMPARE(files.count(), originals.count());
    for (int slice = 0; slice < files.count(); slice++)
    {
        QVERIFY2(QFileInfo(files.at(slice)).isFile(), qPrintable(QStringLiteral("slice %1: %2 is a file").arg(slice).arg(files.at(slice))));
        QVERIFY2(!QImage(files.at(slice)).isNull(), qPrintable(QStringLiteral("slice %1 loads").arg(slice)));
        if (slice == blockedSlice)
        {
            QCOMPARE(files.at(slice), originals.at(slice));
        }
        else
        {
            QVERIFY(files.at(slice).endsWith(QStringLiteral(".bmp")));
            QVERIFY2(!QFile::exists(originals.at(slice)), "a converted slice's original is removed");
        }
    }
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("1 of 5 source files could not be converted")).count() == 1,
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

/**
 *
 * Recompress source files to JPG, answering Yes to converting the colour
 * images to greyscale, writes greyscale JPGs. It used to write nothing for
 * this combination while still deleting every original and naming the
 * missing JPGs in the project.
 *
 **/
void TestProjectLifecycle::sourceRecompressionToGreyJpgWritesGreyFiles()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_recompress_grey_jpg");
    spec.slices = 3;
    spec.seed = 82;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    // Grey pixels saved as colour, as the question expects
    for (const QString &file : requireProject()->slices().fullFiles)
    {
        QImage image(file);
        QVERIFY(!image.isNull());
        QImage grey = image.convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_RGB32);
        QVERIFY(grey.save(file));
    }
    clearSliceCache(*requireProject());
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || box->windowTitle() != QStringLiteral("Convert to Greyscale?")) return false;
        box->button(QMessageBox::Yes)->click();
        return true;
    });
    const QStringList originals = requireProject()->slices().fullFiles;
    {
        ProgressDialog recompress;
        recompressSourceFiles(*requireProject(), recompress, 2);
    }
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    const QStringList files = requireProject()->slices().fullFiles;
    for (int slice = 0; slice < files.count(); slice++)
    {
        QVERIFY2(files.at(slice).endsWith(QStringLiteral(".jpg")), qPrintable(files.at(slice)));
        const QImage written(files.at(slice));
        QVERIFY2(!written.isNull(), qPrintable(QStringLiteral("slice %1 was written").arg(slice)));
        QVERIFY2(written.allGray(), qPrintable(QStringLiteral("slice %1 is grey").arg(slice)));
        QVERIFY(!QFile::exists(originals.at(slice)));
    }
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("could not be converted")).isEmpty(),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

namespace {

/// Fingerprints of every slice, each loaded by going to it (from the cache or the files)
QStringList everySliceFingerprint()
{
    QStringList fingerprints;
    for (int slice = 0; slice < requireProject()->slices().fileCount; slice++)
    {
        Harness::gotoSlice(slice);
        fingerprints.append(Harness::currentSliceFingerprint());
    }
    return fingerprints;
}

/// The working folder's files named @p prefix with @p extension
int workingFileCount(const QString &prefix, const QString &extension)
{
    const QString settings = requireProject()->fullSettingsFileName();
    const QDir folder(settings.left(settings.length() - 4));
    return folder.entryList({prefix + QStringLiteral("*.") + extension}, QDir::Files).count();
}

}

/**
 *
 * Recompress working files run to the end: every slice's segment file is in
 * the new format, every slice reads back as it was (from the cache and from
 * the files), and the compression setting, the timers and the current slice
 * are as before. Baseline before the work moves out of ProgressDialog.
 *
 **/
void TestProjectLifecycle::workingRecompressionConvertsEverySlice()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_recompress_working_all");
    spec.slices = 6;
    spec.seed = 84;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const int levelBefore = appSettings().fileCompressionLevel();
    const QStringList before = everySliceFingerprint();
    Harness::gotoSlice(2);
    {
        ProgressDialog recompress;
        recompressWorkingFiles(*requireProject(), recompress, 1);
    }
    requireProject()->sliceWriter().flush();
    QCOMPARE(workingFileCount(QStringLiteral("s1_"), QStringLiteral("png")), spec.slices);
    QCOMPARE(workingFileCount(QStringLiteral("s1_"), QStringLiteral("bmp")), 0);
    QCOMPARE(appSettings().fileCompressionLevel(), levelBefore);
    QVERIFY(!guiState().timersPaused());
    QCOMPARE(requireProject()->currentFile(), 2);
    QCOMPARE(everySliceFingerprint(), before);
    clearSliceCache(*requireProject());
    QCOMPARE(everySliceFingerprint(), before);
}

namespace {

/// The working file @p prefix + source slice @p fullSlice's name + @p extension
QString workingFileOf(const QString &prefix, int fullSlice, const QString &extension)
{
    const QString source = requireProject()->slices().fullFiles.at(fullSlice);
    const int lastSeparator = qMax(source.lastIndexOf(QLatin1Char('\\')), source.lastIndexOf(QLatin1Char('/')));
    const int lastDot = source.lastIndexOf(QLatin1Char('.'));
    return source.left(lastSeparator) + QStringLiteral("/") + requireProject()->settingsFileName() + QStringLiteral("/") + prefix
           + source.mid(lastSeparator + 1, lastDot - lastSeparator - 1) + extension;
}

/// "raw" if @p size is @p rawSize bytes, else "compressed"
QString storedForm(qsizetype size, qsizetype rawSize)
{
    return size == rawSize ? QStringLiteral("raw") : QStringLiteral("compressed");
}

/// The working files of source slice @p fullSlice: masks and locks raw or compressed, the segment files' formats
QString workingFilesOf(int fullSlice)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    const qsizetype pixels = static_cast<qsizetype>(geometry.fwidth) * geometry.fheight;
    const QFileInfo masks(workingFileOf(QStringLiteral("m_"), fullSlice, QStringLiteral(".bmp")));
    const QFileInfo locks(workingFileOf(QStringLiteral("l_"), fullSlice, QStringLiteral(".bmp")));
    QStringList segments;
    for (int segment = 0; segment < requireProject()->segmentCount(); segment++)
    {
        const QString stem = workingFileOf(QStringLiteral("s%1_").arg(segment + 1), fullSlice, QString());
        QStringList formats;
        if (QFile::exists(stem + QStringLiteral(".bmp")))
        {
            formats << QStringLiteral("bmp");
        }
        if (QFile::exists(stem + QStringLiteral(".png")))
        {
            formats << QStringLiteral("png");
        }
        segments << (formats.isEmpty() ? QStringLiteral("none") : formats.join(QLatin1Char('+')));
    }
    return QStringLiteral("masks %1, locks %2, segments %3")
           .arg(masks.exists() ? storedForm(masks.size(), pixels) : QStringLiteral("none"),
                locks.exists() ? storedForm(locks.size(), pixels * 2) : QStringLiteral("none"), segments.join(QStringLiteral(", ")));
}

/// What the slice cache holds of working slice @p slice (read without marking it used)
QString sliceCacheContents(int slice)
{
    SliceCache &cache = requireProject()->sliceCache();
    QMutexLocker<QRecursiveMutex> locker(&cache.mutex());
    const Cache *entry = nullptr;
    for (const Cache *candidate : std::as_const(cache.entries))
    {
        if (candidate->fileNumber == slice)
        {
            entry = candidate;
        }
    }
    if (entry == nullptr)
    {
        return QStringLiteral("not cached");
    }
    const ProjectGeometry geometry = requireProject()->geometry();
    const qsizetype pixels = static_cast<qsizetype>(geometry.fwidth) * geometry.fheight;
    QString colour = QStringLiteral("none");
    if (entry->colData != nullptr)
    {
        colour = QStringLiteral("image");
    }
    else if (entry->colDataCompressed != nullptr)
    {
        colour = entry->colDataCompressed->startsWith("\x89PNG") ? QStringLiteral("png") : QStringLiteral("jpg");
    }
    QStringList segments;
    for (const CacheGreyData *grey : entry->greyData)
    {
        segments << (grey->data != nullptr ? QStringLiteral("image") : grey->compressedData != nullptr ? QStringLiteral("png") : QStringLiteral("none"));
    }
    return QStringLiteral("colour %1, masks %2, locks %3, segments %4")
           .arg(colour, entry->masks != nullptr ? storedForm(entry->masks->size(), pixels) : QStringLiteral("none"),
                entry->locks != nullptr ? storedForm(entry->locks->size(), pixels * 2) : QStringLiteral("none"), segments.join(QStringLiteral(", ")));
}

/// Whether @p first and @p second have the same pixels (not the row padding)
bool sameGreyPixels(const QImage &first, const QImage &second)
{
    const ProjectGeometry geometry = requireProject()->geometry();
    return hashImageRows(&first, geometry.fwidth, geometry.fheight) == hashImageRows(&second, geometry.fwidth, geometry.fheight);
}

/// The shown slice's masks, locks and segment 0 (copies)
struct ShownSlice
{
    QByteArray masks;
    QByteArray locks;
    QImage grey;
};

ShownSlice shownSlice()
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    return {requireProject()->masks(), requireProject()->locks(), requireProject()->greyArrays().at(0)->copy()};
}

/// "same" if @p same, else "different"
QString sameOrNot(bool same)
{
    return same ? QStringLiteral("same") : QStringLiteral("different");
}

}

/**
 *
 * One slice painted, saved, and read back from the slice cache, from its
 * files, by the direct reads resample uses and by the reads the 3D preview
 * thread uses, under every file compression, cache compression and "Tune
 * cache for rendering" setting the Settings dialog offers. Records what is
 * written and what the cache keeps (with rendering tuned, the source image
 * and the locks are never cached). Baseline before the slice file code moves
 * out of fileio.cpp.
 *
 **/
void TestProjectLifecycle::sliceFilesUnderEveryStorageSetting()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_slice_files");
    spec.slices = 4;
    spec.seed = 85;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const int cacheMemoryBefore = appSettings().cacheMemoryMB();
    appSettings().setCacheMemoryMB(512); // room for every slice, whatever the run's cache size
    auto restore = qScopeGuard([cacheMemoryBefore]
    {
        appSettings().setCacheMemoryMB(cacheMemoryBefore);
        appSettings().setFileCompressionLevel(0);
        appSettings().setCacheCompressionLevel(cacheCompressionLevel());
        appSettings().setRenderCache(false);
        clearSliceCache(*requireProject());
    });
    Harness::invokeWindowSlot("on_maskAdd_pressed"); // mask 1, to paint with
    requireProject()->setCurrentSegment(0);
    const QString workingFolder = requireProject()->settingsFileName();
    const ProjectGeometry geometry = requireProject()->geometry();
    const int pixels = geometry.fwidth * geometry.fheight;

    QStringList lines;
    int round = 0;
    for (int fileLevel : {0, 1, 9})
    {
        for (int cacheLevel : {0, 1, 9})
        {
            for (bool renderCache : {false, true})
            {
                appSettings().setFileCompressionLevel(fileLevel);
                appSettings().setCacheCompressionLevel(cacheLevel);
                appSettings().setRenderCache(renderCache);
                Harness::gotoSlice(0);
                clearSliceCache(*requireProject()); // as the Settings dialog does
                Harness::gotoSlice(1);
                Harness::endStroke();
                const int x = 10 + round * 3;
                guiState().brush().resize(2, PaintBrush::Shape::Round, 0);
                guiState().brush().lock(x, 20, 255);
                guiState().brush().mask(x, 40, 1);
                guiState().brush().brighten(x, 60, 0, 60);
                Harness::endStroke();
                const QString painted = Harness::currentSliceFingerprint();
                const ShownSlice shown = shownSlice();

                Harness::gotoSlice(2);
                requireProject()->sliceWriter().flush();
                lines << QStringLiteral("file %1, cache %2, %3:").arg(fileLevel).arg(cacheLevel)
                      .arg(renderCache ? QStringLiteral("tuned for rendering") : QStringLiteral("not tuned"));
                lines << QStringLiteral("  written: ") + workingFilesOf(1);
                lines << QStringLiteral("  cached after saving: ") + sliceCacheContents(1);

                Harness::gotoSlice(1);
                lines << QStringLiteral("  read back after saving: ") + sameOrNot(Harness::currentSliceFingerprint() == painted);

                QByteArray directMasks;
                QByteArray directLocks;
                QImage directGrey;
                const bool masksRead = readMasksFileDirect(*requireProject(), 1, pixels, &directMasks) == WorkingFileRead::Read;
                const bool locksRead = readLocksFileDirect(*requireProject(), 1, pixels * 2, &directLocks) == WorkingFileRead::Read;
                const bool greyRead = readSegmentFileDirect(*requireProject(), 1, 0, &directGrey);
                lines << QStringLiteral("  direct reads: masks %1, locks %2, segment %3")
                      .arg(sameOrNot(masksRead && directMasks == shown.masks), sameOrNot(locksRead && directLocks == shown.locks),
                           sameOrNot(greyRead && sameGreyPixels(directGrey, shown.grey)));
                lines << QStringLiteral("  preview thread reads: masks %1, segment %2")
                      .arg(sameOrNot(readMasks(*requireProject(), workingFolder, 1) == shown.masks),
                           sameOrNot(sameGreyPixels(readSegmentImage(*requireProject(), workingFolder, 1, 0), shown.grey)));

                Harness::gotoSlice(2);
                clearSliceCache(*requireProject());
                Harness::gotoSlice(1);
                lines << QStringLiteral("  read back from the files: ") + sameOrNot(Harness::currentSliceFingerprint() == painted);
                lines << QStringLiteral("  cached after reading the files: ") + sliceCacheContents(1);
                round++;
            }
        }
    }
    QVERIFY(DialogResponder::instance()->messages().isEmpty());
    VERIFY_GOLDEN(QStringLiteral("lifecycle_slice_files"), lines);
}

/**
 *
 * With z sampling, the editor reads and writes working slice n (the n-th
 * sampled source slice), while the direct reads and writes resample uses
 * take the number of the source slice: on every 2nd slice, working slice 1
 * is source slice 2. Baseline before the slice file code moves out of
 * fileio.cpp.
 *
 **/
void TestProjectLifecycle::directSliceFileAccessUsesTheFullSliceList()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_slice_files_sampled");
    spec.slices = 6;
    spec.seed = 86;
    spec.zSparsity = 2;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().fileCount, 3);
    requireProject()->setCurrentSegment(0);
    const ProjectGeometry geometry = requireProject()->geometry();
    const int pixels = geometry.fwidth * geometry.fheight;

    // Painted on working slice 1, read directly as source slice 2
    Harness::gotoSlice(1);
    Harness::endStroke();
    guiState().brush().resize(3, PaintBrush::Shape::Round, 0);
    guiState().brush().lock(20, 20, 255);
    guiState().brush().brighten(30, 30, 0, 60);
    Harness::endStroke();
    const ShownSlice shown = shownSlice();
    Harness::gotoSlice(0);
    requireProject()->sliceWriter().flush();
    QByteArray directLocks;
    QImage directGrey;
    QVERIFY(readLocksFileDirect(*requireProject(), 2, pixels * 2, &directLocks) == WorkingFileRead::Read);
    QCOMPARE(directLocks, shown.locks);
    QVERIFY(readSegmentFileDirect(*requireProject(), 2, 0, &directGrey));
    QVERIFY(sameGreyPixels(directGrey, shown.grey));
    QVERIFY(readLocksFileDirect(*requireProject(), 1, pixels * 2, &directLocks) == WorkingFileRead::Missing);

    // Written directly as source slice 4, shown on working slice 2
    Harness::invokeWindowSlot("on_maskAdd_pressed"); // mask 1, so it is not read as mask 0
    QByteArray masks(pixels, 0);
    masks[5] = 1;
    writeMasksFileDirect(*requireProject(), 4, masks);
    QByteArray locks(pixels * 2, 0);
    locks[pixels] = static_cast<char>(255);
    writeLocksFileDirect(*requireProject(), 4, locks);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(2);
    QCOMPARE(shownSlice().locks, locks);
    QCOMPARE(shownSlice().masks, masks);
    QVERIFY(QFile::exists(workingFileOf(QStringLiteral("l_"), 4, QStringLiteral(".bmp"))));
    QVERIFY(!QFile::exists(workingFileOf(QStringLiteral("l_"), 3, QStringLiteral(".bmp")))); // not a working slice
    Harness::gotoSlice(0);
    QVERIFY(DialogResponder::instance()->messages().isEmpty());
}

/**
 *
 * Resample from every 2nd slice to every slice with "Interpolate" ticked:
 * each new slice gets a copy of the masks and locks files of the working
 * slice before it (the closest, looking down first). Baseline before
 * resample names its files through workingfilepaths.
 *
 **/
void TestProjectLifecycle::zResampleInterpolationCopiesMasksAndLocks()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_resample_interpolate");
    spec.slices = 6;
    spec.seed = 87;
    spec.zSparsity = 2;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().fileCount, 3);
    Harness::invokeWindowSlot("on_maskAdd_pressed"); // mask 1, to paint with
    for (int slice = 0; slice < 3; slice++)
    {
        Harness::gotoSlice(slice);
        Harness::endStroke();
        guiState().brush().resize(2, PaintBrush::Shape::Round, 0);
        guiState().brush().lock(10 + slice * 20, 20, 255);
        guiState().brush().mask(10 + slice * 20, 40, 1);
        Harness::endStroke();
    }
    Harness::gotoSlice(0);
    requireProject()->sliceWriter().flush();

    auto fileBytes = [](const QString &prefix, int fullSlice)
    {
        QFile file(workingFileOf(prefix, fullSlice, QStringLiteral(".bmp")));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    QList<QByteArray> locksBefore;
    QList<QByteArray> masksBefore;
    for (int working = 0; working < 3; working++)
    {
        locksBefore << fileBytes(QStringLiteral("l_"), working * 2);
        masksBefore << fileBytes(QStringLiteral("m_"), working * 2);
        QVERIFY(!locksBefore.last().isEmpty());
        QVERIFY(!masksBefore.last().isEmpty());
    }
    QVERIFY(locksBefore[0] != locksBefore[1]);
    QVERIFY(masksBefore[1] != masksBefore[2]);

    {
        ResampleDialog dialog;
        dialog.spinBoxZ->setValue(1);
        dialog.checkBoxInterpolate->setChecked(true);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    Harness::processEvents();
    QCOMPARE(requireProject()->slices().fileCount, 6);
    for (int fullSlice = 0; fullSlice < 6; fullSlice++)
    {
        const int copiedFrom = fullSlice / 2;
        QVERIFY2(fileBytes(QStringLiteral("l_"), fullSlice) == locksBefore[copiedFrom], qPrintable(QStringLiteral("locks of slice %1").arg(fullSlice)));
        QVERIFY2(fileBytes(QStringLiteral("m_"), fullSlice) == masksBefore[copiedFrom], qPrintable(QStringLiteral("masks of slice %1").arg(fullSlice)));
    }
    QVERIFY(DialogResponder::instance()->messages().isEmpty());
}

/**
 *
 * Escape stops Recompress working files between slices. The slices done so
 * far are in the new format and the rest in the old one; every slice reads
 * back as it was, from the cache and from the files, and the compression
 * setting and the timers are as before. Escape used to be ignored.
 *
 **/
void TestProjectLifecycle::workingRecompressionStopsOnEscape()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_recompress_working_escape");
    spec.slices = 10;
    spec.seed = 83;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const int levelBefore = appSettings().fileCompressionLevel();
    QCOMPARE(levelBefore, 0);
    const QStringList before = everySliceFingerprint();
    Harness::gotoSlice(4);
    requireProject()->sliceWriter().flush();
    QCOMPARE(workingFileCount(QStringLiteral("s1_"), QStringLiteral("bmp")), spec.slices);

    {
        ProgressInterrupter interrupter;
        ProgressDialog recompress;
        recompressWorkingFiles(*requireProject(), recompress, 1);
        QVERIFY(interrupter.sent());
    }
    requireProject()->sliceWriter().flush();
    const int converted = workingFileCount(QStringLiteral("s1_"), QStringLiteral("png"));
    const int left = workingFileCount(QStringLiteral("s1_"), QStringLiteral("bmp"));
    QVERIFY2(converted > 0 && left > 0, qPrintable(QStringLiteral("%1 converted, %2 left: stopped part-way").arg(converted).arg(left)));
    QCOMPARE(converted + left, spec.slices);
    QCOMPARE(appSettings().fileCompressionLevel(), levelBefore);
    QVERIFY(!guiState().timersPaused());
    QCOMPARE(requireProject()->currentFile(), 4);

    QCOMPARE(everySliceFingerprint(), before);
    clearSliceCache(*requireProject());
    QCOMPARE(everySliceFingerprint(), before);
}

void TestProjectLifecycle::sourceRecompressionStopsOnEscape_data()
{
    QTest::addColumn<bool>("toGrey");
    QTest::newRow("same colours") << false;
    QTest::newRow("to greyscale") << true;
}

/**
 *
 * Escape stops Recompress source files between images. The images done so
 * far are in the new format, the rest as they were; the project names each
 * one where it is, also after saving and reopening, and every slice loads.
 * With greyscale conversion the dataset then holds grey and colour images
 * side by side, and is not marked greyscale. Escape used to be ignored.
 *
 **/
void TestProjectLifecycle::sourceRecompressionStopsOnEscape()
{
    QFETCH(bool, toGrey);
    QString error;
    DatasetSpec spec;
    spec.name = toGrey ? QStringLiteral("lifecycle_recompress_source_escape_grey") : QStringLiteral("lifecycle_recompress_source_escape");
    spec.slices = 10;
    spec.seed = 84;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    if (toGrey)
    {
        // Grey pixels saved as colour, as the question expects
        for (const QString &file : requireProject()->slices().fullFiles)
        {
            QImage image(file);
            QVERIFY(image.convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_RGB32).save(file));
        }
        clearSliceCache(*requireProject());
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || box->windowTitle() != QStringLiteral("Convert to Greyscale?")) return false;
            box->button(QMessageBox::Yes)->click();
            return true;
        });
    }
    const QStringList before = everySliceFingerprint();
    const QStringList originals = requireProject()->slices().fullFiles;

    {
        ProgressInterrupter interrupter;
        ProgressDialog recompress;
        recompressSourceFiles(*requireProject(), recompress, 0); // the synthetic slices are PNGs: to BMP
        QVERIFY(interrupter.sent());
    }
    QVERIFY(!guiState().timersPaused());
    const QStringList files = requireProject()->slices().fullFiles;
    QCOMPARE(files.count(), originals.count());
    int converted = 0;
    for (int slice = 0; slice < files.count(); slice++)
    {
        QVERIFY2(QFileInfo(files.at(slice)).isFile(), qPrintable(files.at(slice)));
        if (files.at(slice) != originals.at(slice))
        {
            converted++;
            QVERIFY(files.at(slice).endsWith(QStringLiteral(".bmp")));
            QVERIFY(!QFile::exists(originals.at(slice)));
            if (toGrey) QCOMPARE(QImage(files.at(slice)).format(), QImage::Format_Indexed8);
        }
    }
    QVERIFY2(converted > 0 && converted < files.count(), qPrintable(QStringLiteral("%1 of %2 converted: stopped part-way").arg(converted).arg(files.count())));
    QCOMPARE(requireProject()->slices().files, files); // every slice is a working slice here

    // The .spe names each image where it is
    const QString speFile = Harness::settingsFile();
    DatasetSpec otherSpec;
    otherSpec.name = spec.name + QStringLiteral("_other");
    otherSpec.slices = 3;
    otherSpec.seed = 85;
    QVERIFY2(Harness::createProject(otherSpec, 1, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    QCOMPARE(requireProject()->slices().fullFiles, files);
    QCOMPARE(everySliceFingerprint(), before);
    QVERIFY2(DialogResponder::instance()->messages().isEmpty(), qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
}

/**
 *
 * Escape stops Add segment while it writes the new segment's empty file for
 * each slice: the files written so far are removed and no segment is added
 * (not in the project, its panel or the pixel buffers). Adding it again then
 * works as usual. Escape used to be ignored.
 *
 **/
void TestProjectLifecycle::addSegmentStopsOnEscape()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_add_segment_escape");
    spec.slices = 10;
    spec.seed = 86;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    const int segmentsBefore = requireProject()->segmentCount();
    const QString settings = requireProject()->fullSettingsFileName();
    const QDir folder(settings.left(settings.length() - 4));
    requireProject()->sliceWriter().flush();
    const QStringList filesBefore = folder.entryList(QDir::Files, QDir::Name);
    const QStringList before = everySliceFingerprint();

    {
        ProgressInterrupter interrupter;
        Harness::invokeWindowSlot("on_segmentAdd_pressed");
        QVERIFY(interrupter.sent());
    }
    Harness::processEvents();
    QCOMPARE(requireProject()->segmentCount(), segmentsBefore);
    QCOMPARE(requireProject()->segments().count(), segmentsBefore);
    QCOMPARE(window->segmentsPanel->segmentsTreeWidget->topLevelItemCount(), segmentsBefore);
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        QCOMPARE(requireProject()->greyArrays().count(), segmentsBefore);
    }
    requireProject()->sliceWriter().flush();
    QCOMPARE(folder.entryList(QDir::Files, QDir::Name), filesBefore);
    QVERIFY(!guiState().timersPaused());
    QCOMPARE(everySliceFingerprint(), before);

    Harness::invokeWindowSlot("on_segmentAdd_pressed");
    Harness::processEvents();
    QCOMPARE(requireProject()->segmentCount(), segmentsBefore + 1);
    QCOMPARE(folder.entryList({QStringLiteral("s%1_*").arg(segmentsBefore + 1)}, QDir::Files).count(), spec.slices);
}

/**
 *
 * Escape stops File > Save As while it copies the working folder: the half
 * copy is removed, no new .spe is left, and the project keeps its name and
 * folder. Save As again then copies everything. Escape used to be ignored.
 *
 **/
void TestProjectLifecycle::saveAsStopsOnEscape()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_save_as_escape");
    spec.slices = 10;
    spec.seed = 87;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString settings = requireProject()->fullSettingsFileName();
    const QString name = requireProject()->settingsFileName();
    const QString root = QFileInfo(settings).absolutePath();
    const QString copyName = QStringLiteral("lifecycle_save_as_escape_copy");
    QDir(root + QStringLiteral("/") + copyName).removeRecursively();
    QFile::remove(root + QStringLiteral("/") + copyName + QStringLiteral(".spe"));
    auto answerName = [copyName]()
    {
        DialogResponder::instance()->pushHandler([copyName](QWidget *widget) -> bool
        {
            QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
            if (dialog == nullptr) return false;
            dialog->setTextValue(copyName);
            dialog->accept();
            return true;
        });
    };

    answerName();
    {
        ProgressInterrupter interrupter;
        Harness::invokeWindowSlot("saveAs");
        QVERIFY(interrupter.sent());
    }
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(!QDir(root + QStringLiteral("/") + copyName).exists(), "the half copy is removed");
    QVERIFY(!QFile::exists(root + QStringLiteral("/") + copyName + QStringLiteral(".spe")));
    QCOMPARE(requireProject()->fullSettingsFileName(), settings);
    QCOMPARE(requireProject()->settingsFileName(), name);
    QVERIFY(!guiState().timersPaused());

    answerName();
    Harness::invokeWindowSlot("saveAs");
    Harness::processEvents();
    QCOMPARE(requireProject()->settingsFileName(), copyName);
    const QDir original(settings.left(settings.length() - 4));
    const QDir copy(root + QStringLiteral("/") + copyName);
    QCOMPARE(copy.entryList(QDir::Files, QDir::Name), original.entryList(QDir::Files, QDir::Name));
}

namespace {

/**
 *
 * Writes a SPIERS 1.1 settings.dat (file version -6) as getSettingsMinus6()
 * reads it, field by field in its order: one segment, one mask, no curves,
 * 1 pixel and 1 slice per mm, no downsampling. Strings end in two zero
 * bytes; booleans are shorts, -1 for true (Visual Basic); colours are
 * variants (a type short, then the value).
 *
 **/
void writeLegacySettings(QDataStream &out, int curveCount = 0)
{
    auto shorts = [&out](int count, int value)
    {
        for (int i = 0; i < count; i++) out << static_cast<qint16>(value);
    };
    auto ints = [&out](int count, int value)
    {
        for (int i = 0; i < count; i++) out << static_cast<qint32>(value);
    };
    auto bools = [&out](int count, bool value)
    {
        for (int i = 0; i < count; i++) out << static_cast<qint16>(value ? -1 : 0);
    };
    auto doubles = [&out](int count, double value)
    {
        for (int i = 0; i < count; i++) out << value;
    };
    auto strings = [&out](int count, const QByteArray &text)
    {
        for (int i = 0; i < count; i++)
        {
            out.writeRawData(text.constData(), static_cast<int>(text.size()));
            out << static_cast<qint8>(0) << static_cast<qint8>(0);
        }
    };
    auto variants = [&out](int count, int value)
    {
        for (int i = 0; i < count; i++) out << static_cast<qint16>(2) << static_cast<qint16>(value);
    };

    shorts(1, -6);                 // file version
    shorts(2, 10);                 // brighten up, down
    shorts(1, 1);                  // segment count
    strings(2, "x");               // two dummies
    strings(1, "Bone");            // segment names
    strings(7, "Unused");
    variants(8, 200);              // segment colours: red
    variants(1, 0);
    variants(8, 120);              // green
    variants(1, 0);
    variants(8, 40);               // blue
    shorts(24, 33);                // linear percentages
    shorts(8, 100);                // linear global
    bools(8, false);               // linear invert
    doubles(8, 0.0);               // neighbour brightness
    ints(8, 0);                    // neighbour sparseness
    bools(8, false);               // neighbour single
    ints(1, 0);                    // sample array size (no bytes follow)
    strings(1, "x");               // dummy
    strings(255, "Mask");          // mask names
    ints(3 * 256, 255);            // mask foreground colours
    ints(3 * 256, 0);              // mask background colours
    bools(256, true);              // show
    bools(256, true);              // write
    shorts(256, 50);               // contrast
    bools(256, false);             // lock
    shorts(3, 0);                  // highest mask used, selected mask, selected right mask
    doubles(3 * 10 * 8, 0.0);      // polynomial constants
    doubles(8, 0.0);               // polynomial Kall
    doubles(8, 0.0);               // polynomial order
    shorts(8, 1);                  // polynomial sparse
    shorts(8, 1);                  // retries
    shorts(8, 1);                  // converge
    doubles(8, 1.0);               // scale
    shorts(8, 0);                  // contrast
    shorts(1, curveCount);         // curve count
    strings(1, "x");               // dummy
    strings(254, "Curve");         // curve names
    ints(3 * 255, 0);              // curve colours
    bools(255, false);             // closed
    bools(255, false);             // filled
    shorts(255, 0);                // segment
    shorts(1, 0);                  // selected curve
    shorts(201, 0);                // output keys
    shorts(201, 1);                // output resampling
    shorts(1, 0);                  // output object count (not kept)
    bools(256 * 8 * 201, false);   // output object components
    doubles(2, 1.0);               // pixels and slices per mm
    doubles(2, 0.0);               // skew down, left
    shorts(2, 0);                  // last, first output file
    shorts(3 * 201, 128);          // output colours
    bools(2, true);                // toolbox settings
    shorts(14, 0);                 // zoom, brush and menu settings
    ints(1, 2000);                 // maximum triangles
    shorts(5, 0);                  // menu settings
    shorts(1, 1);                  // colour to mono scale
    shorts(1, 0);                  // dummy
    shorts(8, 0);                  // range base
    shorts(8, 255);                // range top
    doubles(8, 128.0);             // range centre
    doubles(8, 1.0);               // range gradient
    bools(2, false);               // range hard fill, selected only
    shorts(1, 0);                  // contrast minimum
    shorts(1, 255);                // contrast maximum
    shorts(2, 1);                  // z and xy downsampling
    shorts(1, 1);                  // pixel sensitivity
    bools(1, true);                // mirroring
    bools(255 * 201, false);       // output curves
}

/**
 *
 * A small SPIERS 1.1 dataset in @p folder: @p slices colour BMPs, and in
 * imed/ a settings.dat (writeLegacySettings()) and each slice's segment
 * image, filled with the slice number times 10. With @p settingsBytes 0 or
 * more, settings.dat is cut to that many bytes (a damaged file). With
 * @p curveCount above 0, settings.dat declares that many curves (their
 * points are written by writeLegacyCurveFile()). Returns the slice files,
 * sorted.
 *
 **/
QStringList writeLegacyDataset(const QString &folder, int slices, qint64 settingsBytes = -1, int curveCount = 0)
{
    QDir(folder).removeRecursively();
    QDir().mkpath(folder + QStringLiteral("/imed"));
    QStringList files;
    for (int slice = 0; slice < slices; slice++)
    {
        const QString name = QStringLiteral("slice%1").arg(slice, 3, 10, QLatin1Char('0'));
        QImage image(37, 29, QImage::Format_RGB32);
        image.fill(qRgb(40 + slice * 5, 90, 160 - slice * 5));
        const QString file = folder + QStringLiteral("/") + name + QStringLiteral(".bmp");
        if (!image.save(file)) return {};
        files.append(file);
        QImage segment(37, 29, QImage::Format_Indexed8);
        QVector<QRgb> grey(256);
        for (int i = 0; i < 256; i++) grey[i] = qRgb(i, i, i);
        segment.setColorTable(grey);
        segment.fill(uint(slice * 10));
        if (!segment.save(folder + QStringLiteral("/imed/s1_") + name + QStringLiteral(".bmp"))) return {};
    }
    QFile settings(folder + QStringLiteral("/imed/settings.dat"));
    if (!settings.open(QIODevice::WriteOnly)) return {};
    QByteArray contents;
    {
        QDataStream out(&contents, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        writeLegacySettings(out, curveCount);
    }
    if (settingsBytes >= 0) contents.truncate(settingsBytes);
    if (settings.write(contents) != contents.size()) return {};
    return files;
}

/// SPIERS 1.1 curve point @p point of curve @p curve on slice @p slice, as writeLegacyCurveFile() writes it
QPointF legacyCurvePoint(int slice, int curve, int point)
{
    return QPointF(10.5 + point * 3 + curve, 4.25 + slice * 2 + curve * 7);
}

/**
 *
 * Writes the SPIERS 1.1 curve file of slice @p slice into @p folder's imed/:
 * a double, then 255 x 100 x and y values (point by point, curve within
 * point), then each curve's point count as a short (408518 bytes). Curve c
 * has slice + c + 1 points (legacyCurvePoint()); the other curves none.
 *
 **/
bool writeLegacyCurveFile(const QString &folder, int slice, int curveCount)
{
    const QString name = QStringLiteral("slice%1").arg(slice, 3, 10, QLatin1Char('0'));
    QFile file(folder + QStringLiteral("/imed/curves_") + name + QStringLiteral(".bmp"));
    if (!file.open(QIODevice::WriteOnly)) return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out << -100000.0;
    for (int axis = 0; axis < 2; axis++)
    {
        for (int point = 0; point < 100; point++)
        {
            for (int curve = 0; curve < 255; curve++)
            {
                const QPointF value = legacyCurvePoint(slice, curve, point);
                out << (axis == 0 ? value.x() : value.y());
            }
        }
    }
    for (int curve = 0; curve < 255; curve++)
    {
        out << static_cast<qint16>(curve < curveCount ? slice + curve + 1 : 0);
    }
    return out.status() == QDataStream::Ok && file.size() == 408518;
}

/// The grey value at the middle of the current slice's first segment
int middleGrey()
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    const QImage *grey = requireProject()->greyArrays().value(0);
    return grey ? grey->constScanLine(grey->height() / 2)[grey->width() / 2] : -1;
}

}

/**
 *
 * File > Import SPIERSedit 1.1 makes a dataset from an old SPIERS 1.1 folder:
 * the slice images, the settings in imed/settings.dat and the working files
 * in imed/, copied into a new dataset folder beside them.
 *
 **/
void TestProjectLifecycle::importLegacyDataset()
{
    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_legacy");
    const QStringList files = writeLegacyDataset(folder, 6);
    QCOMPARE(files.count(), 6);
    Harness::answerImportDialogs(files, QStringLiteral("imported"));
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(!DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty(),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("read errors")).isEmpty(), "the test's settings.dat is read whole");
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("ends early")).isEmpty(), "a whole file asks nothing");
    QCOMPARE(requireProject()->settingsFileName(), QStringLiteral("imported"));
    QCOMPARE(requireProject()->slices().fileCount, 6);
    QCOMPARE(requireProject()->segmentCount(), 1);
    QVERIFY(QFile::exists(folder + QStringLiteral("/imported/s1_slice003.bmp")));
    for (int slice = 0; slice < 6; slice++)
    {
        Harness::gotoSlice(slice);
        QCOMPARE(middleGrey(), slice * 10);
    }
}

/**
 *
 * File > Import SPIERSedit 1.1 reads each slice's old curve file into the
 * curves settings.dat declares: every point of every slice. A curve file of
 * the wrong size leaves its slice's curves empty. Baseline before the import
 * moves out of ProgressDialog.
 *
 **/
void TestProjectLifecycle::importLegacyCurves()
{
    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_legacy_curves");
    const int curveCount = 2;
    const int damagedSlice = 3;
    const QStringList files = writeLegacyDataset(folder, 5, -1, curveCount);
    QCOMPARE(files.count(), 5);
    for (int slice = 0; slice < files.count(); slice++)
    {
        QVERIFY(writeLegacyCurveFile(folder, slice, curveCount));
    }
    {
        QFile damaged(folder + QStringLiteral("/imed/curves_slice003.bmp"));
        QVERIFY(damaged.open(QIODevice::ReadWrite));
        QVERIFY(damaged.resize(1000));
    }
    Harness::answerImportDialogs(files, QStringLiteral("imported"));
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(!DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty(),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));

    QCOMPARE(requireProject()->curveCount(), curveCount);
    const QList<Curve *> curves = requireProject()->curves();
    QCOMPARE(curves.count(), curveCount);
    for (int curve = 0; curve < curveCount; curve++)
    {
        for (int slice = 0; slice < files.count(); slice++)
        {
            const PointList *points = curves[curve]->splinePoints[slice];
            const int expected = slice == damagedSlice ? 0 : slice + curve + 1;
            QCOMPARE(points->count, expected);
            QCOMPARE(points->x.count(), expected);
            QCOMPARE(points->y.count(), expected);
            for (int point = 0; point < expected; point++)
            {
                const QPointF value = legacyCurvePoint(slice, curve, point);
                QCOMPARE(points->x[point], value.x());
                QCOMPARE(points->y[point], value.y());
            }
        }
    }
}

/**
 *
 * Escape stops File > Import SPIERSedit 1.1 while it copies the old working
 * files: the half copy is removed and the dataset that was open stays open,
 * as it was. Importing again then works. The import used to clear the open
 * dataset before copying, with no way to stop.
 *
 **/
void TestProjectLifecycle::importStopsOnEscape()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_import_escape_open");
    spec.slices = 4;
    spec.seed = 88;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString openSettings = requireProject()->fullSettingsFileName();
    const QStringList openSlices = everySliceFingerprint();

    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_escape");
    const QStringList files = writeLegacyDataset(folder, 10);
    QCOMPARE(files.count(), 10);
    Harness::answerImportDialogs(files, QStringLiteral("imported"));
    {
        ProgressInterrupter interrupter;
        Harness::invokeWindowSlot("fileImport");
        QVERIFY(interrupter.sent());
    }
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty(), "the import stopped");
    QVERIFY2(!QDir(folder + QStringLiteral("/imported")).exists(), "the half copy is removed");
    QVERIFY(!QFile::exists(folder + QStringLiteral("/imported.spe")));
    QVERIFY(guiState().active());
    QVERIFY(!guiState().timersPaused());
    QCOMPARE(requireProject()->fullSettingsFileName(), openSettings);
    QCOMPARE(everySliceFingerprint(), openSlices);

    Harness::answerImportDialogs(files, QStringLiteral("imported"));
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QVERIFY(!DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty());
    QCOMPARE(requireProject()->settingsFileName(), QStringLiteral("imported"));
    for (int slice = 0; slice < 10; slice++)
    {
        Harness::gotoSlice(slice);
        QCOMPARE(middleGrey(), slice * 10);
    }
}

/**
 *
 * File > Import of a SPIERS dataset whose settings file is of a version
 * that cannot be imported says so and stops before changing anything: the
 * open project stays open and no folder is made. It used to quit.
 *
 **/
void TestProjectLifecycle::importOfAnUnsupportedVersionKeepsTheOpenProject()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_import_version_open");
    spec.slices = 3;
    spec.seed = 89;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString openSettings = requireProject()->fullSettingsFileName();

    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_version");
    const QStringList files = writeLegacyDataset(folder, 3);
    QStringList lines;
    for (int version : {0, 2, 3, 7})
    {
        QFile settings(folder + QStringLiteral("/imed/settings.dat"));
        QVERIFY(settings.open(QIODevice::ReadWrite));
        QDataStream out(&settings);
        out.setByteOrder(QDataStream::LittleEndian);
        out << static_cast<qint16>(-version);
        settings.close();

        DialogResponder::instance()->reset();
        Harness::answerImportDialogs(files, QStringLiteral("imported"));
        Harness::invokeWindowSlot("fileImport");
        Harness::processEvents();
        lines << QStringLiteral("version %1: ").arg(version) + DialogResponder::instance()->messages().join(QStringLiteral(" | "));
        QCOMPARE(requireProject()->fullSettingsFileName(), openSettings);
        QVERIFY(!QDir(folder + QStringLiteral("/imported")).exists());
        QVERIFY(guiState().active());
    }
    VERIFY_GOLDEN(QStringLiteral("lifecycle_import_unsupported"), lines);
}

void TestProjectLifecycle::importAsksAboutADamagedSettingsFile_data()
{
    // The bytes from the colour scale (the "v4" fields) to the end of writeLegacySettings()'s file
    constexpr qint64 bytesFromColourScale = 2 + 2 + 8 * 2 + 8 * 2 + 8 * 8 + 8 * 8 + 2 * 2 + 2 + 2 + 2 * 2 + 2 + 2 + 255 * 201 * 2;
    QByteArray whole;
    {
        QDataStream out(&whole, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        writeLegacySettings(out);
    }
    QTest::addColumn<qint64>("bytes");
    QTest::addColumn<bool>("importAnyway");
    QTest::addColumn<QString>("segmentName");
    QTest::newRow("after the segment count, stop") << qint64(8) << false << QString();
    QTest::newRow("after the segment count, import") << qint64(8) << true << QStringLiteral("Segment 1");
    QTest::newRow("before the colour scale, stop") << whole.size() - bytesFromColourScale << false << QString();
    QTest::newRow("before the colour scale, import") << whole.size() - bytesFromColourScale << true << QStringLiteral("Bone");
}

/**
 *
 * File > Import SPIERSedit 1.1 with a settings.dat that ends early asks,
 * before it changes anything, whether to stop or to import with default
 * values for the settings the file does not reach. Stop leaves the open
 * dataset as it was and makes no folder. Import goes on: a setting the file
 * reaches is read (the segment name "Bone" when cut before the colour
 * scale), one it does not keeps its default (the name "Segment 1", the
 * colour scale 1). The old code imported without asking and divided by the
 * colour scale read as 0: it crashed.
 *
 **/
void TestProjectLifecycle::importAsksAboutADamagedSettingsFile()
{
    QFETCH(qint64, bytes);
    QFETCH(bool, importAnyway);
    QFETCH(QString, segmentName);
    QString error;
    DatasetSpec spec;
    const QString row = QStringLiteral("%1_%2").arg(bytes).arg(importAnyway ? QStringLiteral("import") : QStringLiteral("stop"));
    spec.name = QStringLiteral("lifecycle_import_damaged_open_") + row;
    spec.slices = 4;
    spec.seed = 91;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString openSettings = requireProject()->fullSettingsFileName();
    const QStringList openSlices = everySliceFingerprint();

    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_damaged_") + row;
    const QStringList files = writeLegacyDataset(folder, 5, bytes);
    QCOMPARE(files.count(), 5);
    Harness::answerImportDialogs(files, QStringLiteral("imported"));
    QString question;
    DialogResponder::instance()->pushHandler([importAnyway, &question](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr) return false;
        question = box->text();
        const QString wanted = importAnyway ? QStringLiteral("Import with defaults") : QStringLiteral("Stop the import");
        const QList<QAbstractButton *> buttons = box->buttons();
        for (QAbstractButton *button : buttons)
        {
            if (button->text() == wanted)
            {
                button->click();
                return true;
            }
        }
        return false;
    });
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(question.contains(QStringLiteral("settings.dat")), qPrintable(question));

    if (!importAnyway)
    {
        QVERIFY(DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty());
        QVERIFY2(!QDir(folder + QStringLiteral("/imported")).exists(), "no folder made");
        QVERIFY(!QFile::exists(folder + QStringLiteral("/imported.spe")));
        QVERIFY(guiState().active());
        QCOMPARE(requireProject()->fullSettingsFileName(), openSettings);
        QCOMPARE(everySliceFingerprint(), openSlices);
        return;
    }
    QVERIFY(!DialogResponder::instance()->messages().filter(QStringLiteral("successfully converted")).isEmpty());
    QCOMPARE(requireProject()->settingsFileName(), QStringLiteral("imported"));
    QCOMPARE(requireProject()->segmentCount(), 1);
    QCOMPARE(requireProject()->segments().at(0)->name, segmentName);
    QCOMPARE(requireProject()->geometry().colMonoScale, 1);
    for (int slice = 0; slice < 5; slice++)
    {
        Harness::gotoSlice(slice);
        QCOMPARE(middleGrey(), slice * 10);
    }
}

/**
 *
 * A slice whose segment file is missing loads that segment as empty (every
 * pixel 0), as missing mask and lock files do. It used to get an image whose
 * pixels were never set: whatever the memory held. Memory filled with 0xAB
 * and freed first makes such leftovers show.
 *
 **/
void TestProjectLifecycle::missingSegmentFileLoadsEmpty()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_missing_segment_file");
    spec.slices = 4;
    spec.seed = 89;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::pressGenerate(0); // grey in every slice, so an empty one stands out
    Harness::gotoSlice(0);
    requireProject()->sliceWriter().flush();
    const QString settings = requireProject()->fullSettingsFileName();
    const QDir folder(settings.left(settings.length() - 4));
    const QStringList segmentFiles = folder.entryList({QStringLiteral("s1_*")}, QDir::Files, QDir::Name);
    QCOMPARE(segmentFiles.count(), spec.slices);
    QVERIFY(QFile::remove(folder.filePath(segmentFiles.at(2))));
    clearSliceCache(*requireProject());

    const ProjectGeometry geometry = requireProject()->geometry();
    {
        QList<QImage> garbage;
        for (int i = 0; i < 16; i++)
        {
            QImage image(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
            image.fill(0xAB);
            garbage.append(image);
        }
    }
    Harness::gotoSlice(2);
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        const QImage *grey = requireProject()->greyArrays().at(0);
        int nonZero = 0;
        for (int y = 0; y < grey->height(); y++)
        {
            const uchar *row = grey->constScanLine(y);
            for (int x = 0; x < geometry.fwidth; x++) if (row[x] != 0) nonZero++;
        }
        QCOMPARE(nonZero, 0);
    }
    Harness::gotoSlice(1);
    QVERIFY2(Harness::currentSliceFingerprint() != QString(), "the other slices load as before");
}

/**
 *
 * File > Save As stops when a working file cannot be copied (here another
 * program holds it open): it says so, removes the part copied, and the
 * dataset stays open under its old name. It used to ignore the failure and
 * switch to a copy that lacked the file.
 *
 **/
void TestProjectLifecycle::saveAsReportsAFailedCopy()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_save_as_failed_copy");
    spec.slices = 4;
    spec.seed = 90;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    requireProject()->sliceWriter().flush();
    const QString settings = requireProject()->fullSettingsFileName();
    const QString root = QFileInfo(settings).absolutePath();
    const QDir folder(settings.left(settings.length() - 4));
    const QString copyName = QStringLiteral("lifecycle_save_as_failed_copy_copy");
    QDir(root + QStringLiteral("/") + copyName).removeRecursively();

    const QStringList segmentFiles = folder.entryList({QStringLiteral("s1_*")}, QDir::Files, QDir::Name);
    QVERIFY(!segmentFiles.isEmpty());
    ExclusiveFileLock lock(folder.filePath(segmentFiles.at(1)));
    if (!lock.locked()) QSKIP("cannot hold a file open on this platform");

    DialogResponder::instance()->pushHandler([copyName](QWidget *widget) -> bool
    {
        QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
        if (dialog == nullptr) return false;
        dialog->setTextValue(copyName);
        dialog->accept();
        return true;
    });
    Harness::invokeWindowSlot("saveAs");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QVERIFY2(!DialogResponder::instance()->messages().filter(segmentFiles.at(1)).isEmpty(),
             qPrintable(DialogResponder::instance()->messages().join(QStringLiteral(" | "))));
    QVERIFY2(!QDir(root + QStringLiteral("/") + copyName).exists(), "the part copied is removed");
    QVERIFY(!QFile::exists(root + QStringLiteral("/") + copyName + QStringLiteral(".spe")));
    QCOMPARE(requireProject()->fullSettingsFileName(), settings);
}

/**
 *
 * File > New and File > Open each install a new Project, and the previous one
 * is destroyed once nothing holds it (it is deleted with deleteLater, after the
 * 3D preview build that may hold it has stopped).
 *
 **/
void TestProjectLifecycle::eachNewAndOpenStartsAFreshProject()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_fresh_first");
    spec.slices = 3;
    spec.seed = 31;

    auto settle = []()
    {
        QVERIFY(Harness::waitForPreviewIdle(30000));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        Harness::processEvents();
    };

    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::saveProject();
    const QString firstFile = Harness::settingsFile();
    QPointer<Project> first = requireProject().data();

    spec.name = QStringLiteral("lifecycle_fresh_second");
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QPointer<Project> second = requireProject().data();
    QVERIFY(second != first);
    settle();
    QVERIFY2(first.isNull(), "File > New left the previous Project alive");

    QVERIFY2(Harness::openProject(firstFile, &error), qPrintable(error));
    QVERIFY(requireProject().data() != second.data());
    settle();
    QVERIFY2(second.isNull(), "File > Open left the previous Project alive");
}

void TestProjectLifecycle::sliceSpacingFollowsTheProject()
{
    QString error;
    DatasetSpec other;
    other.name = QStringLiteral("lifecycle_slicespacing_other");
    other.slices = 4;
    other.seed = 67;
    QVERIFY2(Harness::createProject(other, 1, &error), qPrintable(error));
    const QString otherSpeFile = Harness::settingsFile();

    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_slicespacing");
    spec.slices = 12;
    spec.seed = 61;
    spec.zSparsity = 2;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    QListWidget *sliceList = Harness::window()->sliceSelectorList;
    const auto selectOnly = [sliceList](const QList<int> &rows)
    {
        sliceList->clearSelection();
        for (const int row : rows)
        {
            sliceList->item(row)->setSelected(true);
        }
        Harness::processEvents();
    };

    // Change slice spacing: slices 2 and 3 sit 2.5 slice units after the slice before them.
    selectOnly({2, 3});
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        SliceSpacingDialog *dialog = qobject_cast<SliceSpacingDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->relativeSpinBox->setValue(250.0);
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });
    Harness::invokeWindowSlot("on_actionChangeSliceSpacing_triggered");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);

    // Set slice position: move slice 4 (and with it nothing else) to 14.5.
    selectOnly({4});
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QInputDialog *dialog = qobject_cast<QInputDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->setDoubleValue(14.5);
        dialog->accept();
        return true;
    });
    Harness::invokeWindowSlot("on_actionSetSlicePosition_triggered");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    sliceList->clearSelection();

    VERIFY_GOLDEN(QStringLiteral("lifecycle_slicespacing_state"), dumpProjectState(Harness::projectRoot()));

    Harness::saveProject();
    const QString speFile = Harness::settingsFile();
    QVERIFY2(Harness::openProject(otherSpeFile, &error), qPrintable(error));
    QVERIFY2(Harness::openProject(speFile, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_slicespacing_reopened_state"), dumpProjectState(Harness::projectRoot()));
}

/**
 *
 * The display settings at values other than their defaults, set through the
 * window as a user would: zoom, transparency (and its toggle), contrast, the
 * threshold, masks and segments overlays, the slice position, and the skew.
 * The slice shown on screen uses them, and they are saved to and read back
 * from the .spe. The 3D angles have no controls, so they are set directly.
 *
 **/
void TestProjectLifecycle::displaySettingsSurviveSaveAndReopen()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_display");
    spec.slices = 5;
    spec.seed = 31;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    Harness::gotoSlice(2);

    window->zoomSpinBox->setValue(250);
    window->mainToolboxPanel->transSlider->setValue(7);
    window->actionToggleSource->trigger();   // remembers 7, shows the source fully
    window->mainToolboxPanel->minSlider->setValue(20);
    window->mainToolboxPanel->maxSlider->setValue(200);
    window->actionThreshold->trigger();
    window->actionShowMasks->trigger();
    window->actionShowSegs->trigger();
    window->actionShowPositionSliceSelector->trigger();
    window->outputSettingsPanel->edgeDownMM->setValue(1.5);
    window->outputSettingsPanel->edgeLeftMM->setValue(-2.25);
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.yaw = 12.5;
        display.pitch = -3.25;
        display.roll = 7.75;
    });
    Harness::processEvents();

    QStringList shown;
    shown << QStringLiteral("Composite = ") + hashImage(generateThresh(*requireProject()));
    shown << QStringLiteral("Scale = ") + QString::number(window->graphicsView->transform().m11());
    shown << QStringLiteral("Title = ") + window->windowTitle().section(QLatin1Char('/'), -1);
    VERIFY_GOLDEN(QStringLiteral("lifecycle_display_shown"), shown);

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_display_reopened_state"), dumpProjectState(Harness::projectRoot()));
    QCOMPARE(window->zoomSpinBox->value(), 250);
    QCOMPARE(window->mainToolboxPanel->transSlider->value(), 15);
    QCOMPARE(window->mainToolboxPanel->minSlider->value(), 20);
    QCOMPARE(window->mainToolboxPanel->maxSlider->value(), 200);
    QCOMPARE(window->outputSettingsPanel->edgeDownMM->value(), 1.5);
    QCOMPARE(window->outputSettingsPanel->edgeLeftMM->value(), -2.25);
}

/**
 *
 * A zoom typed into the zoom box is used as typed. It used to be divided by
 * 100 in whole numbers: 10-99% gave zoom 0 (the image vanished) and 250%
 * gave 200%, with the slider left at the typed value.
 *
 **/
void TestProjectLifecycle::zoomBoxAcceptsAnyPercentage()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_zoom");
    spec.slices = 3;
    spec.seed = 37;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();

    for (int percent : {50, 250, 100})
    {
        window->zoomSpinBox->setValue(percent);
        Harness::processEvents();
        const QString row = QStringLiteral("typed %1%: ").arg(percent);
        QVERIFY2(qFuzzyCompare(window->graphicsView->transform().m11(), percent / 100.0),
                 qPrintable(row + QStringLiteral("view scale %1").arg(window->graphicsView->transform().m11())));
        QVERIFY2(window->zoomSpinBox->value() == percent, qPrintable(row + QStringLiteral("box shows %1").arg(window->zoomSpinBox->value())));
        const int slider = static_cast<int>((log10(static_cast<double>(percent)) - 1.0) * 500.0);
        QVERIFY2(window->zoomSlider->value() == slider, qPrintable(row + QStringLiteral("slider at %1, not %2").arg(window->zoomSlider->value()).arg(slider)));
    }
}

/**
 *
 * Every panel in the Window menu switched from its default through the menu,
 * as a user would, and the histogram set to the selected masks only. The .spe
 * saves which panels are shown; reopening shows and ticks the same panels.
 *
 **/
void TestProjectLifecycle::panelVisibilitySurvivesSaveAndReopen()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_panels");
    spec.slices = 3;
    spec.seed = 41;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();

    struct Panel
    {
        QAction *action;
        QWidget *widget;
    };
    const QList<Panel> panels =
    {
        {window->actionMainToolbox, window->dockWidget_Main},
        {window->actionSliceSelector, window->SliceSelector},
        {window->actionGeneration, window->dockWidget_Generate},
        {window->actionMasks, window->DockMasksSettings},
        {window->actionSegments, window->DockSegmentsSettings},
        {window->actionCurves, window->DockCurvesSettings},
        {window->actionOutput, window->DockOutputSettings},
        {window->actionHistorgram, window->DockHist},
        {window->actionInfo, window->DockInfo},
        {window->action3DPreview, window->DockPreview3D},
    };
    QList<bool> before;
    for (const Panel &panel : panels)
    {
        before.append(panel.action->isChecked());
    }
    auto restore = qScopeGuard([&]()
    {
        for (int i = 0; i < panels.size(); i++)
        {
            if (panels[i].action->isChecked() != before[i])
            {
                panels[i].action->trigger();
            }
        }
        if (window->actionHistogramShowsSelected->isChecked())
        {
            window->actionHistogramShowsSelected->trigger();
        }
        Harness::processEvents();
    });

    for (const Panel &panel : panels)
    {
        panel.action->trigger();
    }
    window->actionHistogramShowsSelected->trigger();
    Harness::processEvents();
    for (int i = 0; i < panels.size(); i++)
    {
        QVERIFY2(panels[i].action->isChecked() != before[i], qPrintable(panels[i].action->objectName()));
        QVERIFY2(panels[i].widget->isHidden() == before[i], qPrintable(panels[i].widget->objectName()));
    }

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_panels_reopened_state"), dumpProjectState(Harness::projectRoot()));
    for (int i = 0; i < panels.size(); i++)
    {
        QVERIFY2(panels[i].action->isChecked() != before[i], qPrintable(QStringLiteral("reopened ") + panels[i].action->objectName()));
        QVERIFY2(panels[i].widget->isHidden() == before[i], qPrintable(QStringLiteral("reopened ") + panels[i].widget->objectName()));
    }
    QVERIFY(window->actionHistogramShowsSelected->isChecked());
}

/**
 *
 * The selection at values other than its defaults, chosen through the window
 * as a user would: the lock mode, a different mask and segment for each mouse
 * button, and the second curve. The .spe saves them; reopening selects the
 * same ones and the mask and segment lists mark them (L, R or B).
 *
 **/
void TestProjectLifecycle::selectionSurvivesSaveAndReopen()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_selection");
    spec.slices = 3;
    spec.seed = 43;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    for (int i = 0; i < 2; i++)
    {
        Harness::invokeWindowSlot("on_maskAdd_pressed");
        Harness::invokeWindowSlot("on_segmentAdd_pressed");
        Harness::invokeWindowSlot("on_curveAdd_pressed");
    }
    Harness::fixRandomColours();

    window->actionLock->trigger();
    window->mainToolboxPanel->maskBoxLeft->setCurrentIndex(window->mainToolboxPanel->maskBoxLeft->findData(1));
    window->mainToolboxPanel->maskBoxRight->setCurrentIndex(window->mainToolboxPanel->maskBoxRight->findData(2));
    window->mainToolboxPanel->segBoxLeft->setCurrentIndex(window->mainToolboxPanel->segBoxLeft->findData(1));
    window->mainToolboxPanel->segBoxRight->setCurrentIndex(window->mainToolboxPanel->segBoxRight->findData(2));
    window->curvesPanel->curvesTreeWidget->setCurrentItem(Harness::window()->curvesPanel->item(1));
    Harness::processEvents();

    auto marks = [window]()
    {
        QStringList lines;
        const QList<Mask *> masks = requireProject()->maskSettings();
        for (int i = 0; i < masks.size(); i++)
        {
            lines << QStringLiteral("Mask %1 = %2").arg(i).arg(window->masksPanel->item(i)->text(0));
        }
        const QList<Segment *> segments = requireProject()->segments();
        for (int i = 0; i < segments.size(); i++)
        {
            lines << QStringLiteral("Segment %1 = %2").arg(i).arg(window->segmentsPanel->item(i)->text(0));
        }
        lines << QStringLiteral("Boxes = %1 %2 %3 %4")
              .arg(window->mainToolboxPanel->maskBoxLeft->currentData().toInt()).arg(window->mainToolboxPanel->maskBoxRight->currentData().toInt())
              .arg(window->mainToolboxPanel->segBoxLeft->currentData().toInt()).arg(window->mainToolboxPanel->segBoxRight->currentData().toInt());
        lines << QStringLiteral("Lock mode = %1").arg(window->actionLock->isChecked());
        const QList<QTreeWidgetItem *> selectedCurves = window->curvesPanel->curvesTreeWidget->selectedItems();
        const QList<Curve *> curves = requireProject()->curves();
        int selectedCurve = -1;
        for (int i = 0; i < curves.size(); i++)
        {
            if (selectedCurves.size() == 1 && selectedCurves[0] == Harness::window()->curvesPanel->item(i))
            {
                selectedCurve = i;
            }
        }
        lines << QStringLiteral("Curve selected in the list = %1").arg(selectedCurve);
        lines << QStringLiteral("SelectedCurve = %1").arg(requireProject()->selectedCurve());
        return lines;
    };
    VERIFY_GOLDEN(QStringLiteral("lifecycle_selection_shown"), marks());

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    Harness::fixRandomColours();
    VERIFY_GOLDEN(QStringLiteral("lifecycle_selection_reopened_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_selection_reopened_shown"), marks());
    window->actionBright->trigger();
}

/**
 *
 * The brush settings at values other than their defaults, set through the
 * window as a user would: size, brighten up, down and soft, the round brush,
 * the 3D brush, and what the segment brush applies. BrushY and BrushZ have no
 * controls, so they are set directly. The .spe saves them; reopening restores
 * the values, the controls and the brush shape.
 *
 **/
void TestProjectLifecycle::brushSettingsSurviveSaveAndReopen()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_brush");
    spec.slices = 3;
    spec.seed = 47;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();
    // The toolbar's brush size box (a private member without an object name)
    QSpinBox *brushSize = nullptr;
    for (QSpinBox *box : window->toolBar->findChildren<QSpinBox *>())
    {
        if (box->maximum() == 2000)
        {
            brushSize = box;
        }
    }
    QVERIFY(brushSize != nullptr);

    brushSize->setValue(9);
    window->mainToolboxPanel->spinUp->setValue(23);
    window->mainToolboxPanel->spinDown->setValue(17);
    window->mainToolboxPanel->spinSoft->setValue(4);
    window->actionSquare->trigger();                      // round brush
    window->action3DBrush->trigger();                    // 3D brush on
    window->actionSegmentBrushAppliesMasks->trigger();
    window->actionSegmentBrushAppliesLocks->trigger();
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.sizeY = 7;
    });
    requireProject()->updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.sizeZ = 3;
    });
    Harness::processEvents();

    auto shown = [window, brushSize]()
    {
        QStringList lines;
        lines << QStringLiteral("Size box = %1").arg(brushSize->value());
        lines << QStringLiteral("Bright boxes = %1 %2 %3").arg(window->mainToolboxPanel->spinUp->value()).arg(window->mainToolboxPanel->spinDown->value()).arg(window->mainToolboxPanel->spinSoft->value());
        lines << QStringLiteral("Square ticked = %1").arg(window->actionSquare->isChecked());
        lines << QStringLiteral("3D brush ticked = %1").arg(window->action3DBrush->isChecked());
        lines << QStringLiteral("Applies masks ticked = %1").arg(window->actionSegmentBrushAppliesMasks->isChecked());
        lines << QStringLiteral("Applies locks ticked = %1").arg(window->actionSegmentBrushAppliesLocks->isChecked());
        lines << QStringLiteral("Brush pixels = %1").arg(guiState().brush().pixelCount);
        return lines;
    };
    VERIFY_GOLDEN(QStringLiteral("lifecycle_brush_shown"), shown());

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_brush_reopened_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_brush_reopened_shown"), shown());

    // Back to the harness's brush (2D square, size 5), and the menu ticks off
    if (window->action3DBrush->isChecked())
    {
        window->action3DBrush->trigger();
    }
    if (!window->actionSquare->isChecked())
    {
        window->actionSquare->trigger();
    }
    if (window->actionSegmentBrushAppliesMasks->isChecked())
    {
        window->actionSegmentBrushAppliesMasks->trigger();
    }
    if (window->actionSegmentBrushAppliesLocks->isChecked())
    {
        window->actionSegmentBrushAppliesLocks->trigger();
    }
    brushSize->setValue(5);
}

/**
 *
 * The radial correction values (centre, radius, adjustment) belong to the
 * project: saved in its .spe and back on reopening, and a new project starts
 * from the defaults (centre 0, 0, radius 5, adjustment 0) rather than keeping
 * the previous project's.
 *
 **/
void TestProjectLifecycle::radialCorrectionFollowsTheProject()
{
    QString error;
    MainWindow *window = Harness::window();
    auto shown = [window]()
    {
        return QStringLiteral("%1 %2 %3 %4").arg(window->generationPanel->centreX->value()).arg(window->generationPanel->centreY->value())
               .arg(window->generationPanel->hardeningRadiusSpinBox->value()).arg(window->generationPanel->adjustRadialSpinBox->value());
    };
    auto restore = qScopeGuard([window]()
    {
        window->generationPanel->centreX->setValue(0);
        window->generationPanel->centreY->setValue(0);
        window->generationPanel->hardeningRadiusSpinBox->setValue(5);
        window->generationPanel->adjustRadialSpinBox->setValue(0);
    });
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_radial");
    spec.slices = 3;
    spec.seed = 53;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(shown(), QStringLiteral("0 0 5 0"));
    window->generationPanel->centreX->setValue(40);
    window->generationPanel->centreY->setValue(30);
    window->generationPanel->hardeningRadiusSpinBox->setValue(12);
    window->generationPanel->adjustRadialSpinBox->setValue(7);
    Harness::processEvents();
    Harness::saveProject();
    const QString saved = Harness::settingsFile();

    spec.name = QStringLiteral("lifecycle_radial_other");
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QCOMPARE(shown(), QStringLiteral("0 0 5 0"));

    QVERIFY2(Harness::openProject(saved, &error), qPrintable(error));
    QCOMPARE(shown(), QStringLiteral("40 30 12 7"));
}

/**
 *
 * The editing options at values other than their defaults, set through the
 * menus as a user would: curve markers drawn as crosses, the curve shape
 * locked, and the slice advancing after a mask copy (then going back instead,
 * which clears advancing). SegmentsLocked has no control (no longer used, but
 * still saved), so it is set directly. The .spe saves them; reopening restores
 * the values and the menu ticks.
 *
 **/
void TestProjectLifecycle::editingOptionsSurviveSaveAndReopen()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_editing_options");
    spec.slices = 3;
    spec.seed = 53;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    MainWindow *window = Harness::window();

    window->actionCurveMarkersAsCrosses->trigger();
    window->actionLockCurveShape->trigger();
    window->actionMaskAdvanceSliceAfterCopyOperation->trigger();
    requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
    {
        options.segmentsLocked = true;
    });
    Harness::processEvents();

    auto ticks = [window]()
    {
        QStringList lines;
        lines << QStringLiteral("Crosses ticked = %1").arg(window->actionCurveMarkersAsCrosses->isChecked());
        lines << QStringLiteral("Shape locked ticked = %1").arg(window->actionLockCurveShape->isChecked());
        lines << QStringLiteral("Advance ticked = %1").arg(window->actionMaskAdvanceSliceAfterCopyOperation->isChecked());
        lines << QStringLiteral("Go back ticked = %1").arg(window->actionMaskGoBackOneSliceAfterCopy->isChecked());
        return lines;
    };
    VERIFY_GOLDEN(QStringLiteral("lifecycle_editing_options_shown"), ticks());

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_editing_options_reopened_state"), dumpProjectState(Harness::projectRoot()));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_editing_options_reopened_shown"), ticks());

    // Going back clears advancing
    window->actionMaskGoBackOneSliceAfterCopy->trigger();
    Harness::processEvents();
    VERIFY_GOLDEN(QStringLiteral("lifecycle_editing_options_go_back"), ticks() + dumpPersistentSettings(Harness::projectRoot()).filter(QStringLiteral("MasksMove")));

    // Back to the defaults for the tests that follow
    window->actionCurveMarkersAsCrosses->trigger();
    window->actionLockCurveShape->trigger();
    window->actionMaskGoBackOneSliceAfterCopy->trigger();
    requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
    {
        options.segmentsLocked = false;
    });
    Harness::processEvents();
}

/**
 *
 * File > New refused after its first checks: the new project's folder cannot
 * be created (a folder of that name already exists, without a .spe). The open
 * project must keep its file names, so a later save writes its own .spe and
 * nothing is written under the refused name.
 *
 **/
void TestProjectLifecycle::refusedNewKeepsTheOpenProjectName()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_refused_new");
    spec.slices = 3;
    spec.seed = 59;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const QString openSettings = Harness::settingsFile();
    const QString datasetFolder = QFileInfo(openSettings).absolutePath();

    // A folder named like the new project, with no .spe beside it
    const QString refusedName = QStringLiteral("lifecycle_refused_new_taken");
    QVERIFY(QDir(datasetFolder).mkpath(refusedName));
    const QString refusedSettings = datasetFolder + QLatin1Char('/') + refusedName + QStringLiteral(".spe");
    QVERIFY(!QFile::exists(refusedSettings));

    QStringList images;
    const QStringList names = QDir(datasetFolder).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    for (const QString &name : names)
    {
        images << datasetFolder + QLatin1Char('/') + name;
    }
    QVERIFY(!images.isEmpty());
    DialogResponder::instance()->pushHandler([images, refusedName](QWidget *widget) -> bool
    {
        NewProjectDialog *dialog = qobject_cast<NewProjectDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->listFiles->addItems(images);
        dialog->lineEdit->setText(refusedName);
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });
    const int messagesBefore = DialogResponder::instance()->messages().count();
    Harness::invokeWindowSlot("fileNew");
    Harness::processEvents();
    const QStringList messages = DialogResponder::instance()->messages().mid(messagesBefore);
    QVERIFY2(messages.join(QLatin1Char(' ')).contains(QStringLiteral("ERROR")), qPrintable(messages.join(QStringLiteral(" | "))));

    QCOMPARE(Harness::settingsFile(), openSettings);
    Harness::saveProject();
    QVERIFY2(!QFile::exists(refusedSettings), "the open project was saved under the refused name");
    QVERIFY(QFile::exists(openSettings));
    DialogResponder::instance()->reset();
}

/**
 *
 * The machine learning feature list is saved in the .spe and handed to the ML
 * code after a reopen. Apply a preset, save, reopen: the same features come
 * back. A fresh project afterwards starts with no features.
 *
 **/
void TestProjectLifecycle::mlFeaturesSurviveSaveAndReopen()
{
    if (Harness::window()->mlInterface() == nullptr)
    {
        QSKIP("SPIERSedit was built without OpenCV machine learning support");
    }

    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_ml_features");
    spec.slices = 3;
    spec.seed = 59;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    const QByteArray noFeatures = Harness::window()->mlInterface()->dumpFeaturesToByteArray();
    Harness::window()->applyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
    Harness::processEvents(200);
    const QByteArray applied = Harness::window()->mlInterface()->dumpFeaturesToByteArray();
    QVERIFY(applied != noFeatures);

    Harness::saveProject();
    QVERIFY2(Harness::openProject(Harness::settingsFile(), &error), qPrintable(error));
    const QByteArray reopened = Harness::window()->mlInterface()->dumpFeaturesToByteArray();
    QCOMPARE(reopened, applied);

    QStringList lines;
    lines << QStringLiteral("Before preset = %1").arg(shortHash(noFeatures));
    lines << QStringLiteral("Applied = %1").arg(shortHash(applied));
    lines << QStringLiteral("Reopened = %1").arg(shortHash(reopened));
    lines << dumpProjectState(Harness::projectRoot()).filter(QStringLiteral("FeaturesByteArray"));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_ml_features_reopened"), lines);

    // A new project does not inherit the features
    DatasetSpec fresh;
    fresh.name = QStringLiteral("lifecycle_ml_features_fresh");
    fresh.slices = 3;
    fresh.seed = 61;
    QVERIFY2(Harness::createProject(fresh, 1, &error), qPrintable(error));
    VERIFY_GOLDEN(QStringLiteral("lifecycle_ml_features_fresh"),
                  QStringList() << QStringLiteral("Features = %1").arg(shortHash(Harness::window()->mlInterface()->dumpFeaturesToByteArray())));
}

/// The QSettings keys of the program-wide settings, as SPIERSedit stores them
static const QStringList APP_SETTING_KEYS =
{
    QStringLiteral("Cache Memory (Mb)"), QStringLiteral("Undo Memory (Mb)"), QStringLiteral("Undo Timer (Secs)"),
    QStringLiteral("Background Cacheing"), QStringLiteral("AutoSaveFrequency"), QStringLiteral("CacheCompressionLevel"),
    QStringLiteral("FileCompressionLevel"), QStringLiteral("RenderCache"), QStringLiteral("CacheMemML(Gb)"),
    QStringLiteral("PreviewPriority")
};

/**
 *
 * The program-wide settings as the program holds them, each followed by the
 * value stored in QSettings under its key (empty when the key is missing).
 *
 **/
static QStringList appSettingsLines(const QString &label)
{
    const QSettings stored(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
    const AppSettings &app = appSettings();
    const QList<QVariant> held = {app.cacheMemoryMB(), app.undoMemoryMB(), app.undoTimerSeconds(), app.backgroundCacheFilling(),
                                  app.autoSaveMinutes(), app.cacheCompressionLevel(), app.fileCompressionLevel(), app.renderCache(),
                                  app.mlCacheMemoryGB(), app.previewPriority()
                                 };
    QStringList lines;
    lines << QStringLiteral("[%1]").arg(label);
    for (int i = 0; i < APP_SETTING_KEYS.count(); i++)
    {
        lines << QStringLiteral("%1 = %2 (stored %3)").arg(APP_SETTING_KEYS[i], held[i].toString(),
                                                           stored.value(APP_SETTING_KEYS[i]).toString());
    }
    return lines;
}

/**
 *
 * Program-wide settings (Settings dialog, saved in QSettings, not in the
 * .spe): the dialog shows the current values and OK stores the new ones, with
 * the compression sliders mapping Off/Fast/Best to levels 0/1/9. They are
 * saved, read back when the program starts, and take the read defaults when
 * a key is missing. File > New turns background cacheing on (more than one
 * thread here), and the undo timer runs at the set interval.
 *
 **/
void TestProjectLifecycle::appSettingsSurviveTheDialogAndRestart()
{
    QSettings stored(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
    QMap<QString, QVariant> storedBefore;
    for (const QString &key : APP_SETTING_KEYS)
    {
        if (stored.contains(key))
        {
            storedBefore.insert(key, stored.value(key));
        }
    }
    auto restore = qScopeGuard([&]
    {
        for (const QString &key : APP_SETTING_KEYS)
        {
            if (storedBefore.contains(key))
            {
                stored.setValue(key, storedBefore.value(key));
            }
            else
            {
                stored.remove(key);
            }
        }
        stored.sync();
        loadAppSettings();
        Harness::applyDeterministicPreferences();
        if (Harness::window()->mlInterface() != nullptr)
        {
            Harness::window()->mlInterface()->resizeCache();
        }
        clearSliceCache(*requireProject());
        Harness::window()->setUpGUIFromSettings();
        Harness::stopBackgroundTimers();
    });

    // Start from fixed stored values: the harness's cache values follow
    // SPIERS_CACHE_COMPRESSION and SPIERS_TEST_CACHE_MB, and earlier tests save
    // the settings after File > New has turned background cacheing on.
    const QList<QVariant> fixedValues = {512, 512, 4, false, 5, 0, 0, false, 2, 0};
    for (int i = 0; i < APP_SETTING_KEYS.count(); i++)
    {
        stored.setValue(APP_SETTING_KEYS[i], fixedValues[i]);
    }
    stored.sync();
    loadAppSettings();

    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_app_settings");
    spec.slices = 3;
    spec.seed = 67;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));

    QStringList lines = appSettingsLines(QStringLiteral("after New"));

    {
        SettingsDialog dialog;
        lines << QStringLiteral("[dialog shows]");
        lines << QStringLiteral("Cache %1, ML cache %2, Undo %3, Undo timer %4, Background %5, Render cache %6, Autosave %7, "
                                "Cache compression %8, File compression %9, Preview %10")
              .arg(dialog.spinBoxCache->value()).arg(dialog.spinBoxCacheMemMLGb->value()).arg(dialog.spinBoxUndo->value())
              .arg(dialog.spinBoxUndoTimer->value()).arg(dialog.boxBackCache->isChecked()).arg(dialog.boxRenderCache->isChecked())
              .arg(dialog.autoSave->value()).arg(dialog.sliderCacheCompression->value()).arg(dialog.sliderFileCompression->value())
              .arg(dialog.previewPriorityCombo->currentIndex());

        dialog.spinBoxCache->setValue(300);
        dialog.spinBoxCacheMemMLGb->setValue(3);
        dialog.spinBoxUndo->setValue(200);
        dialog.spinBoxUndoTimer->setValue(7);
        dialog.boxBackCache->setChecked(false);
        dialog.boxRenderCache->setChecked(true);
        dialog.autoSave->setValue(9);
        dialog.sliderCacheCompression->setValue(2);
        dialog.sliderFileCompression->setValue(1);
        dialog.previewPriorityCombo->setCurrentIndex(1);
        QMetaObject::invokeMethod(&dialog, "on_buttonBox_accepted", Qt::DirectConnection);
    }
    lines << appSettingsLines(QStringLiteral("after OK"));

    Harness::window()->setUpGUIFromSettings();
    lines << QStringLiteral("Undo timer interval = %1 ms").arg(Harness::window()->timer2->interval());
    Harness::stopBackgroundTimers();

    // Saved, then read back as at the next start
    saveAppSettings();
    appSettings().setCacheMemoryMB(1);
    appSettings().setUndoMemoryMB(1);
    appSettings().setUndoTimerSeconds(1);
    appSettings().setBackgroundCacheFilling(true);
    appSettings().setAutoSaveMinutes(1);
    appSettings().setCacheCompressionLevel(5);
    appSettings().setFileCompressionLevel(5);
    appSettings().setRenderCache(false);
    appSettings().setMlCacheMemoryGB(1);
    appSettings().setPreviewPriority(2);
    loadAppSettings();
    lines << appSettingsLines(QStringLiteral("saved and read back"));

    // Every key missing: the values the program reads instead
    for (const QString &key : APP_SETTING_KEYS)
    {
        stored.remove(key);
    }
    stored.sync();
    loadAppSettings();
    lines << appSettingsLines(QStringLiteral("read with no stored settings"));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_app_settings"), lines);
}

/**
 *
 * The recent files list (File > Open Recent, saved in QSettings): New, Save
 * and Open put the project first without duplicates; Open Recent on a file
 * that no longer exists removes it; the menu shows nine and then "More...";
 * the list is saved and read back; Clear in the Settings dialog empties it.
 *
 **/
void TestProjectLifecycle::recentFilesFollowOpensAndSaves()
{
    MainWindow *window = Harness::window();
    const QList<RecentFiles> listBefore = appSettings().recentFiles();
    auto restore = qScopeGuard([window, listBefore]
    {
        appSettings().setRecentFiles(listBefore);
        saveAppSettings();
        Harness::invokeWindowSlot("buildRecentFiles");
    });
    appSettings().clearRecentFiles();

    QStringList lines;
    auto recordList = [&](const QString &label)
    {
        QStringList entries;
        const QList<RecentFiles> recentFiles = appSettings().recentFiles();
        for (const RecentFiles &recent : recentFiles)
        {
            entries << QFileInfo(recent.file).fileName() + QStringLiteral(" (") + recent.notes + QLatin1Char(')');
        }
        lines << label + QStringLiteral(": ") + entries.join(QStringLiteral(", "));
    };
    auto recordMenu = [&](const QString &label)
    {
        QStringList entries;
        const QList<QAction *> actions = window->menuOpenRecent->actions();
        for (QAction *action : actions)
        {
            entries << action->text();
        }
        lines << label + QStringLiteral(" menu: ") + entries.join(QStringLiteral(", "));
    };
    auto answerMessage = [](const QString &text)
    {
        DialogResponder::instance()->pushHandler([text](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || !box->text().contains(text))
            {
                return false;
            }
            box->button(QMessageBox::Ok)->click();
            return true;
        });
    };

    QString error;
    DatasetSpec first;
    first.name = QStringLiteral("lifecycle_recent_first");
    first.slices = 3;
    first.seed = 71;
    QVERIFY2(Harness::createProject(first, 1, &error), qPrintable(error));
    requireProject()->setFileNotes(QStringLiteral("first notes"));
    recordList(QStringLiteral("after New first"));
    Harness::saveProject();
    const QString firstFile = Harness::settingsFile();
    recordList(QStringLiteral("after Save first"));

    DatasetSpec second;
    second.name = QStringLiteral("lifecycle_recent_second");
    second.slices = 3;
    second.seed = 73;
    QVERIFY2(Harness::createProject(second, 1, &error), qPrintable(error));
    Harness::saveProject();
    recordList(QStringLiteral("after New and Save second"));

    QVERIFY2(Harness::openProject(firstFile, &error), qPrintable(error));
    recordList(QStringLiteral("after Open first"));
    recordMenu(QStringLiteral("after Open first"));

    // A file that has gone: Open Recent says so and drops it
    const QString missing = Harness::workRoot() + QStringLiteral("/gone/missing_project.spe");
    QList<RecentFiles> withMissing = appSettings().recentFiles();
    withMissing.prepend(RecentFiles{missing, QStringLiteral("gone")});
    appSettings().setRecentFiles(withMissing);
    Harness::invokeWindowSlot("buildRecentFiles");
    recordMenu(QStringLiteral("with a missing file"));
    QAction *missingAction = nullptr;
    const QList<QAction *> actions = window->menuOpenRecent->actions();
    for (QAction *action : actions)
    {
        if (action->statusTip() == missing)
        {
            missingAction = action;
        }
    }
    QVERIFY(missingAction != nullptr);
    answerMessage(QStringLiteral("not found"));
    missingAction->trigger();
    Harness::processEvents();
    recordList(QStringLiteral("after Open Recent on the missing file"));
    recordMenu(QStringLiteral("after Open Recent on the missing file"));
    lines << QStringLiteral("open project = %1").arg(requireProject()->settingsFileName());

    // More than nine
    QList<RecentFiles> twelve = appSettings().recentFiles();
    for (int i = 0; i < 10; i++)
    {
        twelve.append(RecentFiles{Harness::workRoot() + QStringLiteral("/extra/extra_%1.spe").arg(i), QString()});
    }
    appSettings().setRecentFiles(twelve);
    Harness::invokeWindowSlot("buildRecentFiles");
    recordMenu(QStringLiteral("with twelve files"));

    // Saved and read back as at the next start
    saveAppSettings();
    const QList<RecentFiles> written = appSettings().recentFiles();
    appSettings().clearRecentFiles();
    loadAppSettings();
    Harness::applyDeterministicPreferences();
    const QList<RecentFiles> readBack = appSettings().recentFiles();
    bool same = readBack.count() == written.count();
    for (int i = 0; same && i < written.count(); i++)
    {
        same = readBack[i].file == written[i].file && readBack[i].notes == written[i].notes;
    }
    lines << QStringLiteral("read back %1 files, same as written = %2").arg(readBack.count()).arg(same);

    // Clear in the Settings dialog
    {
        SettingsDialog dialog;
        answerMessage(QStringLiteral("List Cleared"));
        QMetaObject::invokeMethod(&dialog, "on_pushButton_clicked", Qt::DirectConnection);
        lines << QStringLiteral("Clear button enabled after clearing = %1").arg(dialog.pushButton->isEnabled());
    }
    recordList(QStringLiteral("after Clear"));
    {
        QSettings stored(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
        lines << QStringLiteral("stored entries after Clear = %1").arg(stored.beginReadArray(QStringLiteral("RecentFiles")));
        stored.endArray();
    }

    VERIFY_GOLDEN(QStringLiteral("lifecycle_recent_files"), lines);
}

/**
 *
 * A .spe named on the command line (the launch file) is opened by the first screen
 * update tick while no project is active: a missing or refused file gives a
 * message and is dropped, a good one is opened, with backslashes turned into
 * slashes, and becomes the current open file name (also set by File > Import).
 *
 **/
void TestProjectLifecycle::fileNamedAtLaunchOpensOnTheFirstTick()
{
    QString error;
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_launch_file");
    spec.slices = 3;
    spec.seed = 79;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::saveProject();
    const QString speFile = requireProject()->fullSettingsFileName();
    auto relative = [](const QString &path)
    {
        return QDir(Harness::workRoot()).relativeFilePath(path);
    };

    // Only a launch file or File > Import set it; start from none
    guiState().setCurrentOpenFileName(QString());
    QStringList lines;
    auto tick = [&](const QString &label, const QString &launchFile)
    {
        DialogResponder::instance()->reset();
        guiState().setLaunchFile(launchFile);
        guiState().setActive(false);
        Harness::invokeWindowSlot("screenUpdate");
        Harness::processEvents();
        Harness::stopBackgroundTimers();
        QStringList messages = DialogResponder::instance()->messages();
        for (QString &message : messages)
        {
            message.replace(QDir::toNativeSeparators(Harness::workRoot()), QStringLiteral("<work>"));
            message.replace(Harness::workRoot(), QStringLiteral("<work>"));
        }
        lines << QStringLiteral("%1: active %2, launch file left \"%3\", current open file %4, open project %5, messages [%6]")
              .arg(label).arg(guiState().active()).arg(guiState().launchFile(), relative(guiState().currentOpenFileName()), requireProject()->settingsFileName(),
                                                       messages.join(QStringLiteral(" | ")));
    };

    tick(QStringLiteral("missing file"), Harness::workRoot() + QStringLiteral("/missing_launch.spe"));

    const QString refusedPath = QDir(Harness::workRoot()).absoluteFilePath(QStringLiteral("not_spiers_launch.spe"));
    {
        QFile refused(refusedPath);
        QVERIFY(refused.open(QIODevice::WriteOnly | QIODevice::Truncate));
        refused.write("This is not a SPIERSedit settings file");
    }
    tick(QStringLiteral("refused file"), refusedPath);

    tick(QStringLiteral("good file with backslashes"), QDir::toNativeSeparators(speFile).replace(QLatin1Char('/'), QLatin1Char('\\')));
    lines << QStringLiteral("full settings file name = %1").arg(relative(requireProject()->fullSettingsFileName()));
    lines << QStringLiteral("recent[0] = %1").arg(relative(appSettings().recentFiles().value(0).file));

    VERIFY_GOLDEN(QStringLiteral("lifecycle_launch_file"), lines);
    QVERIFY(guiState().active());
}

/**
 *
 * No panel starts floating in the main window's form. MainWindow shows itself
 * (showMaximized()) before setUpDocks() docks and hides the panels, and a
 * floating panel is a window of its own, which the system shows at once: the
 * Masks and Curves panels flashed up as loose windows at start-up, and Curves
 * vanished again. The form is built on a plain window that is never shown.
 *
 **/
void TestProjectLifecycle::panelsStartDockedInTheForm()
{
    QMainWindow window;
    Ui::MainWindow form;
    form.setupUi(&window);
    QStringList floating;
    for (QDockWidget *dock : window.findChildren<QDockWidget *>())
    {
        if (dock->isFloating())
        {
            floating.append(dock->objectName());
        }
    }
    QVERIFY2(floating.isEmpty(), qPrintable(QStringLiteral("floating in the form: ") + floating.join(QStringLiteral(", "))));
}

/**
 *
 * Import checks the copied dataset before the open project closes: a SPIERS
 * 1.1 dataset whose masks files hold numbers its settings lack (it has mask
 * 0 only; slice 1 holds 9). Stop leaves that project open and removes the
 * copied folder, with no message from reading the settings quietly; Apply
 * imports it with the number as a new mask 1 and every check recorded.
 *
 **/
void TestProjectLifecycle::importChecksTheCopyBeforeTheOpenProjectCloses()
{
    const QString folder = Harness::workRoot() + QStringLiteral("/lifecycle_import_unknown_masks");
    const QStringList files = writeLegacyDataset(folder, 3);
    QCOMPARE(files.count(), 3);
    const qsizetype pixels = 37 * 29;
    {
        QByteArray masks(pixels, 0);
        masks[0] = static_cast<char>(9);
        QFile file(folder + QStringLiteral("/imed/m_slice001.bmp"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(masks), pixels);
    }
    const auto answer = [](bool fix, QStringList *rows)
    {
        DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
        {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr) return false;
            for (QAbstractButton *candidate : box->buttons())
            {
                if (candidate->text() == QStringLiteral("Check now")) candidate->click();
            }
            return true;
        });
        DialogResponder::instance()->pushHandler([fix, rows](QWidget *widget) -> bool
        {
            DatasetCheckDialog *dialog = qobject_cast<DatasetCheckDialog *>(widget);
            if (dialog == nullptr) return false;
            QTableWidget *table = dialog->maskNumbersTable();
            for (int row = 0; table != nullptr && row < table->rowCount(); row++)
            {
                rows->append(table->item(row, 0)->text() + QLatin1Char(' ') + table->item(row, 1)->text());
            }
            (fix ? dialog->applyButton() : dialog->stopButton())->click();
            return true;
        });
    };

    const QString openBefore = requireProject()->fullSettingsFileName();
    QStringList rows;
    Harness::answerImportDialogs(files, QStringLiteral("imported_masks"));
    answer(false, &rows);
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(rows, QStringList({QStringLiteral("9 1")}));
    QCOMPARE(requireProject()->fullSettingsFileName(), openBefore);
    QVERIFY(guiState().active());
    QVERIFY(!QDir(folder + QStringLiteral("/imported_masks")).exists());
    QVERIFY2(DialogResponder::instance()->messages().filter(QStringLiteral("read errors")).isEmpty(), "the quiet read shows nothing");

    rows.clear();
    Harness::answerImportDialogs(files, QStringLiteral("imported_masks"));
    answer(true, &rows);
    Harness::invokeWindowSlot("fileImport");
    Harness::processEvents();
    QCOMPARE(DialogResponder::instance()->pendingHandlers(), 0);
    QCOMPARE(rows, QStringList({QStringLiteral("9 1")}));
    QCOMPARE(requireProject()->settingsFileName(), QStringLiteral("imported_masks"));
    QCOMPARE(requireProject()->maskSettings().size(), 2);
    QCOMPARE(requireProject()->maskSettings().at(1)->name, QStringLiteral("Unknown mask 9"));
    QVERIFY(dueDatasetChecks(requireProject()->healthChecks()).isEmpty());
    QFile renumbered(folder + QStringLiteral("/imported_masks/m_slice001.bmp"));
    QVERIFY(renumbered.open(QIODevice::ReadOnly));
    const QByteArray stored = renumbered.readAll();
    const QByteArray numbers = stored.size() == pixels ? stored : qUncompress(stored);
    QCOMPARE(static_cast<int>(static_cast<uchar>(numbers.at(0))), 1);
}

/**
 *
 * An output object that names a mask, segment or curve the project does not
 * have (a damaged or hand-edited .spe) neither crashes the Output panel nor
 * its selection: the row names the missing one by its number, and selecting
 * the object selects the components that exist. (The panel read past the end
 * of the list until 2027.)
 *
 **/
void TestProjectLifecycle::outputObjectWithMissingComponentsDoesNotCrash()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("lifecycle_missing_components");
    spec.slices = 2;
    spec.seed = 61;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    const ProjectPtr project = requireProject();
    QVERIFY(!project->outputObjects().isEmpty());
    OutputObject *object = project->outputObjects().first();
    object->componentMasks = {0, 200};
    object->componentSegments = {0, 50};
    object->curveComponents = {30};

    MainWindow *window = Harness::window();
    window->outputObjectsPanel->refresh();
    Harness::processEvents();
    QTreeWidget *tree = window->outputObjectsPanel->outputObjectsTreeWidget;
    QVERIFY(tree->topLevelItemCount() > 0);
    const QString tip = tree->topLevelItem(0)->toolTip(0);
    QVERIFY2(tip.contains(QStringLiteral("Mask: 200 (not in this project)")), qPrintable(tip));
    QVERIFY2(tip.contains(QStringLiteral("Segment: 50 (not in this project)")), qPrintable(tip));
    QVERIFY2(tip.contains(QStringLiteral("Curve: 30 (not in this project)")), qPrintable(tip));
    QVERIFY2(tip.contains(QStringLiteral("Mask: ") + project->maskSettings().first()->name), qPrintable(tip));

    tree->clearSelection();
    tree->topLevelItem(0)->setSelected(true);
    Harness::processEvents();
    QVERIFY(window->masksPanel->item(0)->isSelected());
    QVERIFY(window->segmentsPanel->item(0)->isSelected());

    tree->clearSelection();
    object->componentMasks = {0};
    object->componentSegments = {0};
    object->curveComponents.clear();
    window->outputObjectsPanel->refresh();
    Harness::processEvents();
}
