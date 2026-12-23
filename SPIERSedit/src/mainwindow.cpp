/**
 * @file
 * Source: Main Window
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
#include "mainwindow.h"
#include "appsettings.h"
#include "guistate.h"

#include <math.h>
#include "aboutdialog.h"
#include "newprojectdialog.h"
#include "curves.h"
#include "qactiongroup.h"
#include "resampledialog.h"
#include "progressdialog.h"
#include "globals.h"
#include "display.h"
#include "rangehistogramscene.h"
#include "rangehistogramview.h"
#include "paintbrush.h"
#include "previewwidget.h"
#include "fileio.h"
#include "moredialog.h"
#include "undo.h"
#include "contrastdialog.h"
#include "deletemaskdialog.h"
#include "settingsdialog.h"
#include "slicewriter.h"
#include "../../SPIERScommon/src/netmodule.h"
#include "../../SPIERScommon/src/crashdetector.h"
#include "mlinterface.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QShortcut>
#include <QApplication>
#include <QStandardItemModel>
#include <QTimer>
#include <QTime>
#include <QInputDialog>
#include <QPicture>
#include <QPainter>
#include <QHeaderView>
#include <QFileInfo>
#include <QMutexLocker>
#include <QTextStream>
#include <QStandardPaths>
#include "mlfeaturepresets.h"

MainWindow *g_mainWindow = nullptr;
//Contains all main window manipulation code - e.g. dock handling

MainWindow::MainWindow(QWidget *parent, Qt::WindowFlags f)
    : QMainWindow(parent, f)
{
    // Made first, as it was before the window existed (main() runs MLInterface::TestML() beforehand)
    if (MLInterface::enabled)
    {
        m_mlInterface = std::make_unique<MLInterface>();
    }
    bh = new BeamHardening();
    DontRedoZoom = false;
    g_mainWindow = this;
    m_projectManager = new ProjectManager(this);  // Owns the project data
    // An empty Project (no files) until the first New, Open or Import, each of
    // which replaces it with a fresh one (see ReplaceWithFreshProject()).
    m_projectManager->newProject(QStringList());
    ReadSuperGlobals();
    // A working file the background writer could not write is reported like other file errors
    SliceWriter::setFailureHandler([](const QString &message)
    {
        Error(message);
    });
    setupUi(this);
    // Every dialog, message box and progress box takes its title bar icon from the application
    qApp->setWindowIcon(windowIcon());
    setStatusBar(nullptr);
    guiState().setCurrentOpenFileName("");

    showMaximized();

    SetUpDocks();

    // Disable window menu items by default (no project loaded yet)
    SetWindowMenuState(false);

    // Hide Test menu in Release builds
#ifndef QT_DEBUG
    menuTest->setVisible(false);
#endif

    //Connect all the menu commands
    //For commands which rely on F keys that are non functional on macOS define backup shortcuts
    QList<QKeySequence> shortcuts;
    shortcuts.append(QKeySequence(Qt::Key_F1));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_1));
    actionMain_Toolbox->setShortcuts(shortcuts);
    QObject::connect(actionMain_Toolbox, SIGNAL(triggered()), this, SLOT(Menu_Window_MainToolbox()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F2));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_2));
    actionSlice_Selector->setShortcuts(shortcuts);
    QObject::connect(actionSlice_Selector, SIGNAL(triggered()), this, SLOT(Menu_Window_SliceSelector()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F3));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_3));
    actionGeneration->setShortcuts(shortcuts);
    QObject::connect(actionGeneration, SIGNAL(triggered()), this, SLOT(Menu_Window_Generate()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F4));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_4));
    actionMasks->setShortcuts(shortcuts);
    QObject::connect(actionMasks, SIGNAL(triggered()), this, SLOT(Menu_Window_Masks()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F5));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_5));
    actionSegments->setShortcuts(shortcuts);
    QObject::connect(actionSegments, SIGNAL(triggered()), this, SLOT(Menu_Window_Segments()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F6));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_6));
    actionCurves->setShortcuts(shortcuts);
    QObject::connect(actionCurves, SIGNAL(triggered()), this, SLOT(Menu_Window_Curves()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F7));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_7));
    actionOutput->setShortcuts(shortcuts);
    QObject::connect(actionOutput, SIGNAL(triggered()), this, SLOT(Menu_Window_Output()));

    QObject::connect(actionGenerateTestData, SIGNAL(triggered()), this, SLOT(Menu_Window_GenerateTestData()));

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F8));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_8));
    actionHistorgram->setShortcuts(shortcuts);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F9));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_9));
    actionInfo->setShortcuts(shortcuts);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F12));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    actionView_in_SPIERSview->setShortcuts(shortcuts);

    QObject::connect(actionImport, SIGNAL(triggered()), this, SLOT(Menu_File_Import())); //file/open
    QObject::connect(actionExit, SIGNAL(triggered()), qApp, SLOT(quit())); //quit
    QObject::connect(actionToggle_Source, SIGNAL(triggered()), this, SLOT(TransToggled())); //quit
    QObject::connect(actionSquare, SIGNAL(triggered()), this, SLOT(SquareToggled())); //quit
    QObject::connect(actionThreshold, SIGNAL(triggered()), this, SLOT(ThresholdFlag())); //quit
    QObject::connect(actionShowMasks, SIGNAL(triggered()), this, SLOT(SetMasksFlag())); //quit
    QObject::connect(actionShowSegs, SIGNAL(triggered()), this, SLOT(SetSegsFlag())); //quit
    QObject::connect(actionSave_Settings, SIGNAL(triggered()), this, SLOT(SaveSettings())); //quit
    QObject::connect(actionSave_As, SIGNAL(triggered()), this, SLOT(SaveAs())); //quit
    QObject::connect(actionOpen, SIGNAL(triggered()), this, SLOT(FileOpen())); //quit
    QObject::connect(actionNew, SIGNAL(triggered()), this, SLOT(Menu_File_New())); //quit
    QObject::connect(actionUndo, SIGNAL(triggered()), this, SLOT(Undo())); //quit
    QObject::connect(actionRedo, SIGNAL(triggered()), this, SLOT(Redo())); //quit

    //connect other stuff
    QObject::connect(ZoomSlider, SIGNAL(valueChanged(int)), this, SLOT(Zoom_Slider_Changed(int)));
    QObject::connect(SliderPos, SIGNAL(valueChanged(int)), this, SLOT(Moveimage(int)));
    QObject::connect(TransSlider, SIGNAL(valueChanged(int)), this, SLOT(Trans_Changed(int)));
    QObject::connect(MinSlider, SIGNAL(valueChanged(int)), this, SLOT(Min_Changed(int)));
    QObject::connect(MaxSlider, SIGNAL(valueChanged(int)), this, SLOT(Max_Changed(int)));
    QObject::connect(BrushSize, SIGNAL(valueChanged(int)), this, SLOT(BrushChanged(int)));
    QObject::connect(SpinDown, SIGNAL(valueChanged(int)), this, SLOT(BrightDownChanged(int)));
    QObject::connect(SpinUp, SIGNAL(valueChanged(int)), this, SLOT(BrightUpChanged(int)));

    QObject::connect(BoostSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostSpinBoxChanged(int)));
    QObject::connect(BoostRadiusSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostRadiusSpinBoxChanged(int)));
    QObject::connect(BoostAdjustSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostAdjustSpinBoxChanged(int)));

    QObject::connect(SpinSoft, SIGNAL(valueChanged(int)), this, SLOT(SoftChanged(int)));
    QObject::connect(MaskBoxLeft, SIGNAL(currentIndexChanged(int)), this, SLOT(LeftMaskChanged(int)));
    QObject::connect(MaskBoxRight, SIGNAL(currentIndexChanged(int)), this, SLOT(RightMaskChanged(int)));
    QObject::connect(SegBoxLeft, SIGNAL(currentIndexChanged(int)), this, SLOT(LeftSegChanged(int)));
    QObject::connect(SegBoxRight, SIGNAL(currentIndexChanged(int)), this, SLOT(RightSegChanged(int)));

    QActionGroup *myActionGroup = new QActionGroup(this);
    // These actions were created via qt designer
    myActionGroup->addAction(actionBright);
    myActionGroup->addAction(actionLock);
    myActionGroup->addAction(actionCurve);
    myActionGroup->addAction(actionMask);
    myActionGroup->addAction(actionSegment);
    myActionGroup->addAction(actionRecalc);

    QObject::connect(myActionGroup, SIGNAL(triggered(QAction *)), this, SLOT(Mode_Changed(QAction *)));

    QAction *shortcutq = new QAction("q_pressed", this);
    shortcutq->setShortcut(tr("q"));
    QAction *shortcuta = new QAction("q_pressed", this);
    shortcuta->setShortcut(tr("a"));
    shortcutright  = new QAction("right_pressed", this);
    shortcutright->setShortcut(tr("."));
    shortcutleft = new QAction("left_pressed", this);
    shortcutleft->setShortcut(tr(","));
    shortcutright2  = new QAction("right_pressed", this);
    shortcutright2->setShortcut(tr("ctrl+."));
    shortcutleft2 = new QAction("left_pressed", this);
    shortcutleft2->setShortcut(tr("ctrl+,"));
    shortcutspace = new QAction("space_pressed", this);
    shortcutspace->setShortcut(tr("space"));

    QObject::connect(shortcutq, SIGNAL(triggered()), this, SLOT(q_pressed()));
    QObject::connect(shortcuta, SIGNAL(triggered()), this, SLOT(a_pressed()));
    QObject::connect(shortcutright, SIGNAL(triggered()), this, SLOT(right_pressed()));
    QObject::connect(shortcutleft, SIGNAL(triggered()), this, SLOT(left_pressed()));
    QObject::connect(shortcutright2, SIGNAL(triggered()), this, SLOT(right_pressed()));
    QObject::connect(shortcutleft2, SIGNAL(triggered()), this, SLOT(left_pressed()));
    QObject::connect(shortcutspace, SIGNAL(triggered()), this, SLOT(TransToggled()));

    addAction(shortcutq);
    addAction(shortcuta);
    addAction(shortcutright);
    addAction(shortcutleft);
    addAction(shortcutleft2);
    addAction(shortcutright2);
    addAction(shortcutspace);

    // --- 3D Preview dock controls ---
    // Mode dropdown: index 0 = None, index 1 = Segments, index 2 = Outputs
    connect(preview3DModeCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx)
    {
        PreviewWidget::RenderMode mode = PreviewWidget::RenderMode::NoneMode;
        if      (idx == 1) mode = PreviewWidget::RenderMode::SegmentMode;
        else if (idx == 2) mode = PreviewWidget::RenderMode::OutputMode;
        previewWidget3D->setRenderMode(mode);
    });

    // Zoom and reset buttons
    connect(preview3DZoomInBtn,  &QToolButton::clicked, previewWidget3D, &PreviewWidget::zoomIn);
    connect(preview3DZoomOutBtn, &QToolButton::clicked, previewWidget3D, &PreviewWidget::zoomOut);
    connect(preview3DResetBtn,   &QToolButton::clicked, previewWidget3D, &PreviewWidget::resetView);

    // Z-range spinboxes — only fire a rebuild when both values form a valid range.
    // Also refresh the XY-step combo so VRAM estimates update for the new depth.
    connect(preview3DZMinSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            [this](int /*val*/)
    {
        int lo = preview3DZMinSpin->value();
        int hi = preview3DZMaxSpin->value();
        if (lo <= hi)
        {
            updatePreview3DStepCombos();
            previewWidget3D->setZRange(lo, hi);
        }
    });
    connect(preview3DZMaxSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            [this](int /*val*/)
    {
        int lo = preview3DZMinSpin->value();
        int hi = preview3DZMaxSpin->value();
        if (lo <= hi)
        {
            updatePreview3DStepCombos();
            previewWidget3D->setZRange(lo, hi);
        }
    });

    // XY resolution combo: index maps to stride 1, 2, 4, 8.
    // Also refresh Z combo so its enabled/disabled state reflects the new XY constraint.
    connect(preview3DXYStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx)
    {
        static const int steps[] = {1, 2, 4, 8};
        previewWidget3D->setXYStep(steps[idx]);
        updatePreview3DStepCombos();
    });

    // Z slice stride combo: index maps to stride 1, 2, 4, 8.
    // Also refresh XY combo so its enabled/disabled state reflects the new Z constraint.
    connect(preview3DZStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx)
    {
        static const int steps[] = {1, 2, 4, 8};
        previewWidget3D->setZStep(steps[idx]);
        updatePreview3DStepCombos();
    });

    // Auto-render toggle and manual refresh
    connect(preview3DAutoRenderChk, &QCheckBox::toggled,
            previewWidget3D, &PreviewWidget::setAutoRender);
    connect(preview3DRefreshBtn, &QToolButton::clicked,
            previewWidget3D, &PreviewWidget::forceRebuild);

    connect(preview3DPositionChk, &QCheckBox::toggled,
            previewWidget3D, &PreviewWidget::setShowPositionIndicator);

    // Window menu toggle — show/hide dock and persist flag.
    // Follow the same pattern as other docks (showHistogram, showInfo, etc.):
    // update the project's show3DPreview ONLY when the user explicitly toggles the action,
    // never from visibilityChanged (which fires during restoreState() and would
    // corrupt the flag before SetUpGUIFromSettings() can apply the saved value).
    connect(action3DPreview, &QAction::toggled, DockPreview3D, &QDockWidget::setVisible);
    connect(action3DPreview, &QAction::toggled, [](bool checked)
    {
        if (ProjectPtr project = currentProject())
        {
            project->updatePanelSettings([checked](ProjectPanelSettings &panels)
            {
                panels.show3DPreview = checked;
            });
        }
    });


    QObject::connect(action1_x_1, SIGNAL(triggered()), this, SLOT(Preset1()));
    QObject::connect(action2_x_2, SIGNAL(triggered()), this, SLOT(Preset2()));
    QObject::connect(action3_x_3, SIGNAL(triggered()), this, SLOT(Preset3()));
    QObject::connect(action4_x_4, SIGNAL(triggered()), this, SLOT(Preset4()));
    QObject::connect(action5_x_5, SIGNAL(triggered()), this, SLOT(Preset5()));
    QObject::connect(action8_x_8, SIGNAL(triggered()), this, SLOT(Preset6()));
    QObject::connect(action15_x_15, SIGNAL(triggered()), this, SLOT(Preset7()));
    QObject::connect(action30_x_30, SIGNAL(triggered()), this, SLOT(Preset8()));
    QObject::connect(action50_x_50, SIGNAL(triggered()), this, SLOT(Preset9()));
    QObject::connect(action200_x_200, SIGNAL(triggered()), this, SLOT(Preset0()));
    QObject::connect(actionMore, SIGNAL(triggered()), this, SLOT(openMore()));

    QTimer *timer = new QTimer(this); //Set up timer to do the screenupdates
    connect(timer, SIGNAL(timeout()), this, SLOT(ScreenUpdate()));
    guiState().setActive(false);
    timer->start(50); //whenever I get a chance!

    // Resize the XY-step combo to fit its widest item (labels gain VRAM annotations).
    preview3DXYStepCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    // Disable all 3D preview controls until a project is successfully loaded.
    preview3DModeCombo->setEnabled(false);
    preview3DZoomInBtn->setEnabled(false);
    preview3DZoomOutBtn->setEnabled(false);
    preview3DResetBtn->setEnabled(false);
    preview3DZMinSpin->setEnabled(false);
    preview3DZMaxSpin->setEnabled(false);
    preview3DXYStepCombo->setEnabled(false);
    preview3DZStepCombo->setEnabled(false);
    preview3DAutoRenderChk->setEnabled(false);
    preview3DRefreshBtn->setEnabled(false);

    preview3DZStepCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    timer2 = new QTimer(this);
    connect(timer2, SIGNAL(timeout()), this, SLOT(UndoTimer()));
    timer2->start(appSettings().undoTimerSeconds() * 1000);

    //and the autosave timer
    QTimer *timer3 = new QTimer(this); //Set up timer to do the screenupdates
    connect(timer3, SIGNAL(timeout()), this, SLOT(autosave()));
    timer3->start(appSettings().autoSaveMinutes() * 1000 * 60); //convert mins to ms

    BuildRecentFiles();  //do the menus
    InitStates();

    //set up key combo for outputitems
    QStringList items;
    items << "[-]" << "A" << "B" << "C" << "D" << "E" << "F" << "G" << "H" << "I" << "J" << "K" << "L" << "M" << "N" << "O" << "P" << "Q" << "R" << "S" << "T" << "U" << "V" << "W" << "X" << "Y" << "Z";
    items << "0" << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";

    NextKey->clear();
    NextKey->addItems(items);
    NextKey->setCurrentIndex(1);

    actionBright->setIcon(QIcon(":/icons/bulb.bmp"));
    actionSegment->setIcon(QIcon(":/icons/segment.bmp"));
    actionRecalc->setIcon(QIcon(":/icons/Recalc.bmp"));
    actionCurve->setIcon(QIcon(":/icons/Curves.bmp"));
    actionLock->setIcon(QIcon(":/icons/Lock.bmp"));
    actionMask->setIcon(QIcon(":/icons/Masks.bmp"));
    actionUndo->setIcon(QIcon(":/icons/undo.bmp"));
    actionRedo->setIcon(QIcon(":/icons/redo.bmp"));

    //sort out mask headings issue
    MasksTreeWidget->headerItem()->setText(0, "Btn.");
    MasksTreeWidget->headerItem()->setText(1, "Mask Name");
    MasksTreeWidget->headerItem()->setText(2, "Col A");
    MasksTreeWidget->setColumnWidth(2, 20);
    MasksTreeWidget->headerItem()->setText(3, "Col B");
    MasksTreeWidget->setColumnWidth(3, 20);
    MasksTreeWidget->headerItem()->setText(4, "Show");
    MasksTreeWidget->headerItem()->setText(5, "Lock");
    MasksTreeWidget->headerItem()->setText(6, "");

    SegmentsTreeWidget->headerItem()->setText(0, "");
    SegmentsTreeWidget->headerItem()->setText(1, "Segment Name");
    SegmentsTreeWidget->headerItem()->setText(2, "Col");
    SegmentsTreeWidget->headerItem()->setText(3, "");
    SegmentsTreeWidget->headerItem()->setText(4, "");

    OOTreeWidget->headerItem()->setText(0, "Object Name");
    OOTreeWidget->headerItem()->setText(1, "Col");
    OOTreeWidget->headerItem()->setText(2, "Key");
    OOTreeWidget->headerItem()->setText(3, "Fidelity");
    OOTreeWidget->headerItem()->setText(4, "");
    OOTreeWidget->headerItem()->setText(5, "Merge");

    CurvesTreeWidget->headerItem()->setText(0, "Curve Name");
    CurvesTreeWidget->headerItem()->setText(1, "Col.");
    CurvesTreeWidget->headerItem()->setText(2, "Mode");
    CurvesTreeWidget->headerItem()->setText(3, "Segment");
    CurvesTreeWidget->headerItem()->setText(4, "Start");
    CurvesTreeWidget->headerItem()->setText(5, "End");
    CurvesTreeWidget->headerItem()->setText(6, "Auto");

    MasksTreeWidget->header()->setSectionsMovable(false);
    CurvesTreeWidget->header()->setSectionsMovable(false);
    OOTreeWidget->header()->setSectionsMovable(false);
    SegmentsTreeWidget->header()->setSectionsMovable(false);

    MasksTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    CurvesTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    OOTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    SegmentsTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);

    //now set up the range graphics scene
    //RangeGraphicsView=(QGraphicsView *) new RangeHistogramView;
    RangeHistogramView *n = new RangeHistogramView;
    RangeGraphicsView = (QGraphicsView *) n;
    verticalLayoutRange->addWidget(RangeGraphicsView);
    guiState().setRangeScene(new RangeHistogramScene);
    QGraphicsRectItem *rect = new QGraphicsRectItem(0, 0, 255, 255);
    rect->setPen(Qt::NoPen);
    QLinearGradient g(0, 0, 255, 0);
    g.setColorAt(0, Qt::black);
    g.setColorAt(1, Qt::white);
    rect->setBrush(QBrush(g));
    guiState().rangeScene()->addItem(rect);
    RangeGraphicsView->setScene(guiState().rangeScene());
    guiState().rangeScene()->Refresh();
    RangeGraphicsView->fitInView(0, 0, 255, 255);

    // Makes sure you can see tab labels when docked with decent size font
    g_mainWindow->setTabPosition(Qt::LeftDockWidgetArea, QTabWidget::West);
    g_mainWindow->setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - No files loaded");

    guiState().setTimersPaused(false);

    //Disable copy segments
    actionCopy_segment_from_previous_slice->setVisible(false);
    actionCopy_segment_from_next_slice->setVisible(false);
    DirectCurves->setVisible(false);

    //Install event handler at application level - this catches all wheel events and
    //sends them to the graphics view
    qApp->installEventFilter(graphicsView);

    ExportingImages = false;
    DoubleClickTimer.start();

    centerIcon = new BeamHardeningCenterIcon();

    dockWidget_Generate->setEnabled(false);
}



// ============================================================================
// 3D Preview — VRAM-aware XY and Z step combo updater
// ============================================================================

/**
 * Refresh both step combo boxes (XY and Z) with mutual VRAM constraints:
 *
 *  • XY combo: disable items whose texture exceeds VRAM given the *current* Z step.
 *  • Z  combo: disable items whose texture exceeds VRAM given the *current* XY step.
 *  • The ⅛/⅛ combination is always kept enabled as the minimum fallback.
 *  • If either currently-selected mode becomes disabled, it falls back to ⅛.
 *  • Plain labels only — no MB annotations.
 *
 * Call after project open and whenever the Z-range spinboxes change.
 */
void MainWindow::updatePreview3DStepCombos()
{
    static const int   steps[]  = {1, 2, 4, 8};
    static const char *labels[] = {"Full", "½", "¼", "⅛"};

    const int    physD = preview3DZMaxSpin->value() - preview3DZMinSpin->value() + 1;
    const qint64 avail = previewWidget3D->availableVRAMBytes();

    // Helper: update one combo, disabling items that exceed VRAM when combined
    // with the *fixed* step value from the other combo.
    auto refreshCombo = [&](QComboBox *combo, bool isXY, int fixedOtherStep)
    {
        QStandardItemModel *model =
            qobject_cast<QStandardItemModel *>(combo->model());
        if (!model) return;

        while (model->rowCount() < 4)
            model->appendRow(new QStandardItem());

        for (int i = 0; i < 4; i++)
        {
            QStandardItem *item = model->item(i);
            if (!item) continue;

            const int xyS = isXY ? steps[i] : fixedOtherStep;
            const int zS  = isXY ? fixedOtherStep : steps[i];
            const qint64 bytes = previewWidget3D->estimatedVRAMBytes(xyS, physD, zS);

            // ⅛ (index 3) is always enabled — guaranteed minimum fallback
            const bool fits = (i == 3) || (avail <= 0) || (bytes <= avail);
            item->setText(labels[i]);
            item->setEnabled(fits);
            item->setForeground(
                fits ? QApplication::palette().color(QPalette::Normal,   QPalette::Text)
                : QApplication::palette().color(QPalette::Disabled, QPalette::Text));
        }

        // Fall back to ⅛ if current selection is now disabled
        const int cur = combo->currentIndex();
        if (cur >= 0 && cur < 4)
        {
            if (QStandardItem *curItem = model->item(cur); curItem && !curItem->isEnabled())
            {
                QSignalBlocker blk(combo);
                combo->setCurrentIndex(3);
                if (isXY) previewWidget3D->setXYStep(8);
                else      previewWidget3D->setZStep(8);
            }
        }
    };

    // Read current selections *before* either combo is modified
    const int curZIdx  = preview3DZStepCombo->currentIndex();
    const int curZStep  = (curZIdx  >= 0 && curZIdx  < 4) ? steps[curZIdx]  : 8;

    // Update XY combo constrained by current Z step, then Z combo constrained
    // by the (possibly just-fallen-back) XY step.
    refreshCombo(preview3DXYStepCombo, true,  curZStep);

    const int effectiveXYIdx  = preview3DXYStepCombo->currentIndex();
    const int effectiveXYStep = (effectiveXYIdx >= 0 && effectiveXYIdx < 4) ? steps[effectiveXYIdx] : 8;
    refreshCombo(preview3DZStepCombo,  false, effectiveXYStep);
}

void MainWindow::autosave()
{
    if (guiState().timersPaused()) return;
    if (guiState().active())
    {
        WriteSettings();
    }
}

void MainWindow::MakeUndo(QString type)
//type is type of curve operation. If its empty, not a curve undo
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    bool allcurves = false;
    if (type.length() != 0) allcurves = true; //
    bool OK = false;
    if (guiState().active())
    {
        if (allcurves) requireProject()->setCurvesUndoDirty(true);
        //anything dirty?
        if (requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty()) OK = true;
        else for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) OK = true;

        //if so, add a new undo event, and kill all the redo events
        ProjectUndoHistory &history = requireProject()->undoHistory();
        if (OK)
        {
            history.clearRedo();
            if (allcurves)
            {
                UndoEvent *u = new UndoEvent(-1, -2);
                u->Type = type;
                StoreUndoEvent(u);
            }
            else
                StoreUndoEvent(new UndoEvent(-1, -1));
        }

        //cull undo list if it gets too long
        while (history.totalSize() > (appSettings().undoMemoryMB() * 1024 * 1024)) //as many times as necessary to free the memory
            history.deleteOldestUndo(); //remove last from list and delete

        if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
    }
    if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
    else actionRedo->setEnabled(false);
    if (allcurves) requireProject()->setCurvesUndoDirty(true);
}

void MainWindow::UndoTimer()
{
    //The Undo timer has fired.
    if (guiState().timersPaused()) return;
    MakeUndo("");
}

void MainWindow::Undo()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    bool OK = false;
    if (guiState().active())
    {
        //Back to last or one before? Depends if any changes since last...
        if (requireProject()->masksUndoDirty() || requireProject()->locksUndoDirty() || requireProject()->curvesUndoDirty()) OK = true;
        else for (int i = 0; i < segmentCount; i++) if (segments[i]->UndoDirty) OK = true;

        ProjectUndoHistory &history = requireProject()->undoHistory();
        if (OK) StoreUndoEvent(new UndoEvent(-1, -1)); //Store changes as an undo event

        // Undo restores the second newest step. Check only after unsaved changes have been
        // stored above: with one event plus edits there is something to undo. If
        // there is still nothing, do nothing (this used to call Error(), which quits).
        if (history.undoSteps().count() < 2)
        {
            actionUndo->setEnabled(false);
            if (history.redoSteps().count() > 0) actionRedo->setEnabled(true);
            else actionRedo->setEnabled(false);
            return;
        }

        //if it's a curve operation, ask!
        // Keep the step alive while it restores (restoring can move the slice)
        const ProjectUndoHistory::Step restoring = history.undoSteps()[1];
        bool proceed = false;
        if (restoring->Type.length() == 0) proceed = true;
        if (proceed == false) if (QMessageBox::question(this, "Undo", "Undo curve command operation (" + restoring->Type + ")? There is no Redo!",
                                                            QMessageBox::Yes | QMessageBox::No)
                                      == QMessageBox::Yes) proceed = true;
        if (proceed == true)
        {
            restoring->Undo(this);

            bool flag = false;
            if (history.undoSteps()[1]->Type.length() > 0) flag = true;
            history.moveNewestUndoToRedo(); //remove first from list - put it on redo list
            if (history.undoSteps()[0]->FileNumber >= 0) history.moveNewestUndoToRedo(); //remove first from list - put it on redo list

            if (flag)
            {
                history.clearRedo();
            }

            ShowImage(graphicsView);
            if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
            else actionUndo->setEnabled(false);
        }
    }
    if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
    else actionRedo->setEnabled(false);
}

void MainWindow::Redo()
{
    if (guiState().active())
    {
        ProjectUndoHistory &history = requireProject()->undoHistory();
        if (history.redoSteps().count() < 1)
        {
            // Nothing to redo: do nothing (this used to call Error(), which quits).
            actionRedo->setEnabled(false);
            return;
        }

        //Ignore dirtyness

        // Keep each step alive while it restores (restoring can move the slice)
        ProjectUndoHistory::Step restoring = history.redoSteps()[0];
        restoring->Redo(this);
        history.moveNewestRedoToUndo(); //remove first from list - put it on undo list
        if (history.undoSteps()[0]->FileNumber >= 0 && history.redoSteps().count() > 0 ) // we just did a move event - redo next too
            //second condition is just a sanity check
        {
            restoring = history.redoSteps()[0];
            restoring->Redo(this);
            history.moveNewestRedoToUndo(); //remove first from list - put it on undo list
        }

        ShowImage(graphicsView);
        if (history.undoSteps().count() > 1) actionUndo->setEnabled(true);
        else actionUndo->setEnabled(false);
        if (history.redoSteps().count() > 0) actionRedo->setEnabled(true);
        else actionRedo->setEnabled(false);
    }
}

void MainWindow::SaveSettings()
{
    WriteAllData(requireProject()->currentFile());
    WriteSettings();
    WriteSuperGlobals();
    Message("Settings saved");
}
void MainWindow::LeftMaskChanged(int index)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->selectedMask();
        requireProject()->setSelectedMask((MaskBoxLeft->itemData(index)).toInt());

        RefreshOneMaskItem(maskSettings[old]->widgetitem,  old);
        RefreshOneMaskItem(maskSettings[requireProject()->selectedMask()]->widgetitem,  requireProject()->selectedMask());
    }
    return;
}

void MainWindow::RightMaskChanged(int index)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->selectedRightMask();
        requireProject()->setSelectedRightMask((MaskBoxRight->itemData(index)).toInt());
        RefreshOneMaskItem(maskSettings[old]->widgetitem,  old);
        RefreshOneMaskItem(maskSettings[requireProject()->selectedRightMask()]->widgetitem,  requireProject()->selectedRightMask());
        return;
    }
}

bool MainWindow::ApplyMaskFloodFill(int x, int y, int maskId)
{
    if (m_mlInterface == nullptr)
    {
        Message(QStringLiteral("Mask flood fill is unavailable"));
        return false;
    }

    MakeUndo(QString());

    QString errorMessage;
    const bool changed = m_mlInterface->FloodFillMask(
                             x,
                             y,
                             maskId,
                             requireProject()->brushSettings().size,
                             maskFloodFillSegmentationInfluenceSpinBox->value(),
                             maskFloodFillGrabCutIterationsSpinBox->value(),
                             maskFloodFillFillHolesCheckBox->isChecked(),
                             &errorMessage);
    if (!changed && !errorMessage.isEmpty())
    {
        Message(errorMessage);
    }
    return changed;
}

bool MainWindow::MaskFloodFillForAllClicks() const
{
    return maskFloodFillAllClicksAction != nullptr
           && maskFloodFillAllClicksAction->isChecked();
}


void MainWindow::LeftSegChanged(int index)
{
    const QList<Segment *> segments = requireProject()->segments();
    if (m_refillingBoxes == false)
    {
        int old = requireProject()->currentSegment();
        requireProject()->setCurrentSegment((SegBoxLeft->itemData(index)).toInt());
        if (old >= 0) RefreshOneSegmentItem(segments[old]->widgetitem,  old);
        if (requireProject()->currentSegment() >= 0) RefreshOneSegmentItem(segments[requireProject()->currentSegment()]->widgetitem,  requireProject()->currentSegment());
        SetUpGenerationToolbox(requireProject()->currentSegment());
        ShowImage(graphicsView); //might update if grey mode
        guiState().rangeScene()->Refresh();
    }
}
void MainWindow::RightSegChanged(int index)
{
    const QList<Segment *> segments = requireProject()->segments();

    if (m_refillingBoxes == false)
    {
        int old = requireProject()->currentRightSegment();
        requireProject()->setCurrentRightSegment((SegBoxRight->itemData(index)).toInt());
        if (old >= 0)RefreshOneSegmentItem(segments[old]->widgetitem,  old);
        if (requireProject()->currentRightSegment() >= 0) RefreshOneSegmentItem(segments[requireProject()->currentRightSegment()]->widgetitem,  requireProject()->currentRightSegment());
        ShowImage(graphicsView); //might update if grey mode
    }
}

void MainWindow::ScreenUpdate()
{
    if (guiState().timersPaused()) return;
    if (guiState().active())
    {
        if (guiState().mouseMoved()) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
        if (guiState().redrawNeeded()) ShowImage(graphicsView);
        bool wasEdited = guiState().mouseMoved();
        guiState().setMouseMoved(false);
        guiState().setRedrawNeeded(false); //reset flags

        // Notify 3D preview that the current slice may have changed
        if (wasEdited)
            previewWidget3D->markSliceDirty(requireProject()->currentFile());
    }
    else
    {
        //this is the initial startup check - was a command line parameter passed?
        QString launchFile = guiState().launchFile();
        if (launchFile.length() >= 2)
        {
            QFile f(launchFile);
            if (f.exists() == false)
            {
                Message("File " + launchFile + " does not exist");
                guiState().setLaunchFile(""); //once only: this runs on every screen update tick
                return;
            }
            if (!CheckSettingsFile(launchFile))
            {
                guiState().setLaunchFile("");
                return;
            }
            launchFile.replace("\\", "/");
            guiState().setLaunchFile(launchFile);
            ReplaceWithFreshProject();
            requireProject()->setFullSettingsFileName(launchFile);
            ReadSettings();

            SetUpGUIFromSettings();
            RecentFile(launchFile);

            Start();

            guiState().setCurrentOpenFileName(launchFile);
            guiState().setLaunchFile("");
        }
    }
}

void MainWindow::q_pressed()
{
    ZoomSlider->setValue(ZoomSlider->value() + 20);
}

void MainWindow::a_pressed()
{
    ZoomSlider->setValue(ZoomSlider->value() - 20);
}

void MainWindow::right_pressed()
{
    SliderPos->setValue(requireProject()->currentFile() + 2);
}

void MainWindow::left_pressed()
{
    SliderPos->setValue(requireProject()->currentFile());
}

void MainWindow:: MouseZoom(int delta)
{
    if ( QGuiApplication::keyboardModifiers() == Qt::CTRL)
    {
        QList<QListWidgetItem *> selected = SliceSelectorList->selectedItems();
        int selectedRow = SliceSelectorList->row(selected[0]);
        int newRow = selectedRow - (delta / 10);
        if (newRow < 0) newRow = 0;
        if (newRow > SliceSelectorList->count() - 1) newRow = SliceSelectorList->count() - 1;
        SliceSelectorList->setCurrentRow(newRow, QItemSelectionModel::ClearAndSelect);
    }
    else if (QGuiApplication::keyboardModifiers() == Qt::SHIFT)
    {
        requireProject()->setCurrentFile(requireProject()->currentFile() + delta / 10);
        SliderPos->setValue(requireProject()->currentFile());
    }
    else ZoomSlider->setValue(ZoomSlider->value() + delta / 5);
}



void MainWindow::SetMasksFlag()
{
    const bool show = actionShowMasks->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showMasks = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::SetSegsFlag()
{
    const bool show = actionShowSegs->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showSegments = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::BrightUpChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = trans;
    });
}

void MainWindow::BrightDownChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = trans;
    });
}
void MainWindow::SoftChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenSoft = trans;
    });
}

void MainWindow::BoostSpinBoxChanged(int v)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = v;
    });
}

void MainWindow::BoostRadiusSpinBoxChanged(int v)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = v;
    });
}

void MainWindow::BoostAdjustSpinBoxChanged(int v)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = v;
    });
}


void MainWindow::BrushChanged(int trans)
//Brush setting changed - store it in the project
{
    requireProject()->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = trans;
    });
    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    if (brushSettings.threeD)
    {
        if (brushSettings.square) guiState().brush().resize(brushSettings.size, 2, 0);
        else guiState().brush().resize(brushSettings.size, 3, 0);
        if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
    }
    else
    {
        if (brushSettings.square) guiState().brush().resize(brushSettings.size, 0, 0);
        else guiState().brush().resize(brushSettings.size, 1, 0);
        if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
    }
}

void MainWindow::Mode_Changed(QAction *temp2)
{
    Q_UNUSED(temp2);
    if (actionBright->isChecked()) requireProject()->setCurrentMode(0);
    if (actionMask->isChecked()) requireProject()->setCurrentMode(1);
    if (actionCurve->isChecked()) requireProject()->setCurrentMode(2);
    if (actionLock->isChecked()) requireProject()->setCurrentMode(3);
    if (actionSegment->isChecked()) requireProject()->setCurrentMode(4);
    if (actionRecalc->isChecked()) requireProject()->setCurrentMode(5);
    //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
    ShowImage(graphicsView);
}

MLInterface *MainWindow::mlInterface() const
{
    return m_mlInterface.get();
}

MainWindow::~MainWindow()
{
//  qDebug()<<"In destructor";
//  qDebug()<<"In destructor1";
    if (guiState().active()) WriteSettings();
//  qDebug()<<"In destructor2";
    WriteSuperGlobals();
//  qDebug()<<"In destructor3";
    WriteAllData(requireProject()->currentFile());
//  qDebug()<<"In destructor4";

//  qDebug()<<"In destructor5";
    //Free all 'newed' items in Lists
    qDeleteAll(requireProject()->takeSegments());
//  qDebug()<<"In destructor6";
    qDeleteAll(requireProject()->takeMaskSettings());
//  qDebug()<<"In destructor7";
    qDeleteAll(requireProject()->takeCurves());
//  qDebug()<<"In destructor8";
    qDeleteAll(requireProject()->takeOutputObjects());
//  qDebug()<<"In destructor9";
    requireProject()->undoHistory().clear();

//  qDebug()<<"Exited successfully";
    return;
}


void MainWindow::Preset1()
{
    BrushSize->setValue(1);
}
void MainWindow::Preset2()
{
    BrushSize->setValue(2);
}
void MainWindow::Preset3()
{
    BrushSize->setValue(3);
}
void MainWindow::Preset4()
{
    BrushSize->setValue(4);
}
void MainWindow::Preset5()
{
    BrushSize->setValue(5);
}
void MainWindow::Preset6()
{
    BrushSize->setValue(8);
}
void MainWindow::Preset7()
{
    BrushSize->setValue(15);
}
void MainWindow::Preset8()
{
    BrushSize->setValue(30);
}
void MainWindow::Preset9()
{
    BrushSize->setValue(50);
}
void MainWindow::Preset0()
{
    BrushSize->setValue(200);
}
void MainWindow::cmac()
{
    const bool crosses = actionCurve_markers_as_crosses->isChecked();
    requireProject()->updateEditingOptions([crosses](ProjectEditingOptions &options)
    {
        options.curveMarkersAsCrosses = crosses;
    });
    ShowImage(graphicsView);
}
void MainWindow::LockShape()
{
    const bool locked = actionLock_curve_shape->isChecked();
    requireProject()->updateEditingOptions([locked](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = locked;
    });
}


void MainWindow::Zoom_Slider_Changed(int zoom)
//Zoom slider changed - convert to real zoom, set zoom box
{
    if (DontRedoZoom) return;
    const double newZoom = (pow(10.0, (static_cast<double>(zoom)) / 500 + 1)) / 100;
    requireProject()->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
    {
        display.zoom = newZoom;
    });
    DontRedoZoom = true;
    ZoomSpinBox->setValue(static_cast<int>(newZoom * 100));
    DontRedoZoom = false;
    ShowImage(graphicsView);
}


void MainWindow::on_ZoomSpinBox_valueChanged(int zoom)
{
    if (DontRedoZoom) return;
    //handle converting the slider to the value typed
    double t = log10(static_cast<double>(zoom));
    int slider = static_cast<int>((t - 1.00) * 500.00);
    const double newZoom = zoom / 100.0; //a percentage, not whole multiples
    requireProject()->updateDisplaySettings([newZoom](ProjectDisplaySettings &display)
    {
        display.zoom = newZoom;
    });
    DontRedoZoom = true;
    ZoomSpinBox->setValue(static_cast<int>(newZoom * 100.00));
    ZoomSlider->setValue(slider);
    DontRedoZoom = false;
    ShowImage(graphicsView);
}

void MainWindow::Trans_Changed(int trans)
//Transparency setting changed - store it in the project
{
    requireProject()->updateDisplaySettings([trans](ProjectDisplaySettings &display)
    {
        display.transparency = trans;
    });
    ShowImage(graphicsView);
}

void MainWindow::Min_Changed(int val)
//Min/max slider handlers
{
    requireProject()->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMin = val;
    });
    if (MaxSlider->value() < (val))
    {
        MaxSlider->setValue(val);
        MaxSlider->update();
    }
    ShowImage(graphicsView);
}

void MainWindow::Max_Changed(int val)
//Min/max slider handlers
{
    requireProject()->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMax = val;
    });
    if (MinSlider->value() > val)
    {
        MinSlider->setValue(val);
        MinSlider->update();
    }
    ShowImage(graphicsView);
}


void MainWindow::InitStates()
//set up window/menu states in accord with default show/hide status.
{
    actionMain_Toolbox->setChecked(true);
    actionGeneration->setChecked(true);
    m_refillingBoxes = false;
    //Do other inits
}

void MainWindow::SquareToggled()
{
    const bool square = actionSquare->isChecked();
    requireProject()->updateBrushSettings([square](ProjectBrushSettings &brushSettings)
    {
        brushSettings.square = square;
    });

    const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
    if (brushSettings.threeD)
    {
        if (brushSettings.square) guiState().brush().resize(brushSettings.size, 2, 0);
        else guiState().brush().resize(brushSettings.size, 3, 0);
        if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
    }
    else
    {
        if (brushSettings.square) guiState().brush().resize(brushSettings.size, 0, 0);
        else guiState().brush().resize(brushSettings.size, 1, 0);
        if (guiState().lastMouseX() > 0) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
    }
}


void MainWindow::TransToggled()
{
    // if it's not full - make it full, save last value. OTHERWISE - revert to last value
    requireProject()->updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        if (display.transparency < 15)
        {
            display.lastTransparency = display.transparency;
            display.transparency = 15;
        }
        else display.transparency = display.lastTransparency;
    });
    TransSlider->setValue(requireProject()->displaySettings().transparency);
}

void MainWindow::ThresholdFlag()
{
    const bool show = actionThreshold->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showThreshold = show;
    });
    ShowImage(graphicsView);
}

void MainWindow::Menu_Window_MainToolbox()
{
    if (actionMain_Toolbox->isChecked()) // show the toolbox
        dockWidget_Main->setVisible(true);
    else                                // hide it
        dockWidget_Main->setVisible(false);

    const bool show = actionMain_Toolbox->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showToolbox = show;
    });
}

void MainWindow::Menu_Window_Masks()
{
    if (actionMasks->isChecked()) // show the toolbox
        DockMasksSettings->setVisible(true);
    else                                // hide it
        DockMasksSettings->setVisible(false);

    const bool show = actionMasks->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showMasks = show;
    });

}

void MainWindow::Menu_Window_SliceSelector()
{
    if (actionSlice_Selector->isChecked()) // show the toolbox
        SliceSelector->setVisible(true);
    else                                // hide it
        SliceSelector->setVisible(false);

    const bool show = actionSlice_Selector->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showSliceSelector = show;
    });
}

void MainWindow::Menu_Window_Segments()
{
    if (actionSegments->isChecked()) // show the toolbox
        DockSegmentsSettings->setVisible(true);
    else                                // hide it
        DockSegmentsSettings->setVisible(false);

    const bool show = actionSegments->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showSegments = show;
    });
}

void MainWindow::Menu_Window_Output()
{
    if (actionOutput->isChecked()) // show the toolbox
        DockOutputSettings->setVisible(true);
    else                                // hide it
        DockOutputSettings->setVisible(false);
    const bool show = actionOutput->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showOutput = show;
    });
}

void MainWindow::Menu_Window_Curves()
{
    if (actionCurves->isChecked()) // show the toolbox
        DockCurvesSettings->setVisible(true);
    else                                // hide it
        DockCurvesSettings->setVisible(false);

    const bool show = actionCurves->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showCurves = show;
    });
}


void MainWindow::Menu_Window_Generate()
{
    if (actionGeneration->isChecked()) // show the toolbox
        dockWidget_Generate->setVisible(true);
    else                                // hide it
        dockWidget_Generate->setVisible(false);
    const bool show = actionGeneration->isChecked();
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showGeneration = show;
    });
}

void MainWindow::Menu_Window_GenerateTestData()
{
    if (actionGenerateTestData->isChecked()) // show the dock
        DockGenerateTestData->setVisible(true);
    else                                     // hide it
        DockGenerateTestData->setVisible(false);
}

void MainWindow::SetWindowMenuState(bool enabled)
{
    // Enable/disable all window menu items except actionGenerateTestData
    actionMain_Toolbox->setEnabled(enabled);
    actionSlice_Selector->setEnabled(enabled);
    actionGeneration->setEnabled(enabled);
    actionMasks->setEnabled(enabled);
    actionSegments->setEnabled(enabled);
    actionCurves->setEnabled(enabled);
    actionOutput->setEnabled(enabled);
    actionHistorgram->setEnabled(enabled);
    actionInfo->setEnabled(enabled);
    action3DPreview->setEnabled(enabled);
    maskFloodFillDockAction->setEnabled(enabled && m_mlInterface != nullptr);
    maskFloodFillAllClicksAction->setEnabled(enabled && m_mlInterface != nullptr);
    // actionGenerateTestData is always enabled
}

void MainWindow::FileOpen()
{


    QString file = QFileDialog::getOpenFileName(
                       this,
                       "Select SPIERSedit settings file",
                       QDir::homePath(),
                       "SPIERSedit files (*.spe)");


    //Now we do a whole load of initialisation!
    if (file.isNull()) return; //if nothing there, cancel
    if (!CheckSettingsFile(file)) return; //refused: keep the open project as it is
    if (guiState().active()) WriteSettings();
    ReplaceWithFreshProject();
    requireProject()->setFullSettingsFileName(file);
    ReadSettings();

    //Now do set up - same as for
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().Brush_Flag_Restart();
        ClearImages();
    }

    SetUpGUIFromSettings();
    RecentFile(file);

    Start();

}

void MainWindow::openRecentFile()
{
    QAction *action = qobject_cast<QAction *>(sender());

    QString fname = action->statusTip(); //bit of a bodge to extract name!
    //Got filename - go as per file open (code copied!)

    QFileInfo fi (fname);
    if (fi.exists())
    {
        if (!CheckSettingsFile(fname)) return; //refused: keep the open project as it is
        if (guiState().active()) WriteSettings();
        ReplaceWithFreshProject();
        requireProject()->setFullSettingsFileName(fname);
        ReadSettings();

        if (guiState().active())
        {
            guiState().setActive(false);
            guiState().brush().Brush_Flag_Restart();
            ClearImages();
        }

        SetUpGUIFromSettings();
        RecentFile(fname);

        Start();
    }
    else
    {
        Message("File " + fname + " not found");
        if (appSettings().removeRecentFile(fname)) BuildRecentFiles();
    }
}

void MainWindow::openMore()
{
    MoreDialog mdialog;
    mdialog.exec();

    //do some error checking and ways out!
    if (mdialog.Cancelled == true) return;
    if (!CheckSettingsFile(mdialog.fname)) return; //refused: keep the open project as it is

    //Got filename - go as per file open (code copied!)

    ReplaceWithFreshProject();
    requireProject()->setFullSettingsFileName(mdialog.fname);
    ReadSettings();
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().Brush_Flag_Restart();
        ClearImages();
    }

    SetUpGUIFromSettings();
    RecentFile(mdialog.fname);

    Start();
}

/**
 *
 * Replaces the open project with a fresh, empty one for File > New, Open or
 * Import to fill, so nothing from the previous project carries over. Call it on
 * the GUI thread once every dialog has returned and the previous project has
 * been saved (a 3D preview build of the old project stops by itself once it
 * sees its project is no longer current). Resample keeps its project and does
 * not call this.
 *
 * The previous project's segments, masks, curves and output objects are deleted
 * here (Project does not own them). Its grey arrays and slice cache go with it:
 * Project owns them, and a preview build still holding the old project keeps
 * them alive until it lets go.
 *
 **/
void MainWindow::ReplaceWithFreshProject()
{
    // The old project's queued writes go to its own files: finish them first
    requireProject()->sliceWriter().flush();
    ProjectPtr previous = requireProject();
    qDeleteAll(previous->takeSegments());
    qDeleteAll(previous->takeMaskSettings());
    qDeleteAll(previous->takeCurves());
    qDeleteAll(previous->takeOutputObjects());
    m_projectManager->newProject(QStringList());
}

void MainWindow::Start()
//runs after new dataset loaded
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &dirtyBuffer = requireProject()->dirtyPixels();
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    //Make sure undo and redo are cleared
    requireProject()->undoHistory().clear();
    actionUndo->setEnabled(false);
    actionRedo->setEnabled(false);

    //remove any marker pointers

    guiState().curveMarkers().clear();

    InitImage(graphicsView);

    const int sourceWidth = guiState().mainImage()->pixmap().width();
    const int sourceHeight = guiState().mainImage()->pixmap().height();
    requireProject()->updateGeometry([sourceWidth, sourceHeight](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.fwidth = sourceWidth / geometry.colMonoScale;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
        geometry.fheight = sourceHeight / geometry.colMonoScale;
    });

    LoadAllData(requireProject()->currentFile());
    SliceSelectorList->setCurrentRow(requireProject()->currentFile());

    requireProject()->updateGeometry([sourceWidth](ProjectGeometry &geometry)
    {
        geometry.cwidth4 = geometry.greyImage ? ProjectGeometry::paddedWidth(sourceWidth) : sourceWidth;
    });

    BuildRecentFiles();
    const ProjectGeometry geometry = requireProject()->geometry();
    dirtyBuffer.fill(0, geometry.fheight * geometry.fwidth); // resize() leaves new bytes uninitialised; the brush reads this before the first stroke ends

    setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + requireProject()->settingsFileName() + " - " + slices.files[requireProject()->currentFile()]);
    guiState().setActive(true); //flag that we are GO
    SetWindowMenuState(true);  // Enable window menu items now that a project has been loaded

    // Enable all 3D preview controls now that a project has been loaded.
    preview3DModeCombo->setEnabled(true);
    preview3DZoomInBtn->setEnabled(true);
    preview3DZoomOutBtn->setEnabled(true);
    preview3DResetBtn->setEnabled(true);
    preview3DZMinSpin->setEnabled(true);
    preview3DZMaxSpin->setEnabled(true);
    preview3DXYStepCombo->setEnabled(true);
    preview3DZStepCombo->setEnabled(true);
    preview3DAutoRenderChk->setEnabled(true);
    preview3DRefreshBtn->setEnabled(true);

    ShowImage(graphicsView);

    // Reset 3D preview ROI controls to full dataset on project open.
    // Block signals while resetting spinboxes so they don't each trigger a
    // partial rebuild; resetPreviewBounds() then fires a single clean rebuild.
    {
        const QSignalBlocker b1(preview3DZMinSpin);
        const QSignalBlocker b2(preview3DZMaxSpin);
        const QSignalBlocker b3(preview3DXYStepCombo);
        const QSignalBlocker b4(preview3DZStepCombo);
        const QSignalBlocker b5(preview3DModeCombo);
        preview3DZMinSpin->setMaximum(slices.fileCount - 1);
        preview3DZMaxSpin->setMaximum(slices.fileCount - 1);
        preview3DZMinSpin->setValue(0);
        preview3DZMaxSpin->setValue(slices.fileCount - 1);
        preview3DXYStepCombo->setCurrentIndex(3);   // "⅛" — fast default
        preview3DZStepCombo->setCurrentIndex(3);    // "⅛" Z default — fast initial load
        preview3DModeCombo->setCurrentIndex(1);     // "Segments" — default render mode
        preview3DAutoRenderChk->setChecked(true);   // auto-render on by default
    }
    // Label combo items with VRAM estimates; disable modes that exceed GPU memory.
    updatePreview3DStepCombos();
    previewWidget3D->resetPreviewBounds();  // sets m_zMin/zMax/xyStep=8, then rebuilds

    //set initial undo point
    requireProject()->setMasksUndoDirty(true);
    requireProject()->setLocksUndoDirty(true);
    requireProject()->setCurvesUndoDirty(true);
    for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;
    StoreUndoEvent(new UndoEvent(-1, -1));
    guiState().rangeScene()->Refresh();

    ResetFilesDirty();

    //ML stuff
    if (m_mlInterface)
    {
        m_mlInterface->Initialise(this, lblMLStatus);
        m_mlInterface->SetMinSampleCount(spinBoxMinSampleCount->value());
        m_mlInterface->SetSamplePercent(spinBoxMLSampling->value());
        m_mlInterface->SetTreeCount(spinBoxMLTrees->value());
        m_mlInterface->SetTreeDepth(spinBoxMLDepth->value());
        QByteArray features = requireProject()->mlFeatureList();
        m_mlInterface->RetrieveFeaturesFromByteArray(features);
    }

    dockWidget_Generate->setEnabled(true);
}

void MainWindow::BuildRecentFiles()
{
//  QAction *recentFileAction;
    int lastsep;
    QString name;
    int count = 0;
    //first delete any current menu items under recent

    QList <QAction *> currentactions = menuOpen_Recent->actions();

    menuOpen_Recent->actions();

    foreach (QAction *thisact, currentactions)
    {
        //remove from menu
        menuOpen_Recent->removeAction(thisact);
        if (thisact->text() != "More...")
        {
            //disconnect
            thisact->disconnect();
            //delete object
            delete thisact;
        }
    }


    //now add all
    const QList<RecentFiles> recentFiles = appSettings().recentFiles();
    for (const RecentFiles &rf : recentFiles)
    {
        count++;
        if (count > 9)
        {
            menuOpen_Recent->addAction(actionMore);
            break;
        }

        lastsep = qMax(rf.File.lastIndexOf("\\"), rf.File.lastIndexOf("/")); //this is last separator in path
        name = rf.File.mid(lastsep + 1);
        name = name.left(name.length() - 4);
        QAction *recentFileAction = new QAction(name, this);
        //recentFileAction->setVisible(true);
        recentFileAction->setStatusTip(rf.File);
        //recentFileAction
        connect(recentFileAction, SIGNAL(triggered()),
                this, SLOT(openRecentFile()));
        menuOpen_Recent->addAction(recentFileAction);
    }


}


void MainWindow::SaveAs()
//Makes a copy
{
    // Copies the working folder: queued writes first
    requireProject()->sliceWriter().flush();

    const ProjectSlices slices = requireProject()->slices();
    bool ok;
    QString file = QInputDialog::getText(this, tr("Save As"),
                                         tr("Enter new filename:"), QLineEdit::Normal,
                                         "", &ok);
    if (!ok || file.isEmpty()) return;

    if (QString::compare(".spe", file.right(4), Qt::CaseInsensitive) == 0) file = file.left(file.length() - 4);


    const QString oldFullSettingsFileName = requireProject()->fullSettingsFileName();
    int lastsep = qMax(oldFullSettingsFileName.lastIndexOf("\\"), oldFullSettingsFileName.lastIndexOf("/"));
    QString newdirname = oldFullSettingsFileName.left(lastsep + 1) + file;
    QString newfilename = oldFullSettingsFileName.left(lastsep + 1) + file + ".spe";
    QString olddirname = oldFullSettingsFileName.left(oldFullSettingsFileName.length() - 4);
    QString rootdirname = oldFullSettingsFileName.left(lastsep);

    //watch for sneaky stuff
    if (file.contains(".") || file.contains("/") || file.contains("\\"))
    {
        Message("Illegal Filename - try again");
        return;
    }

    //now see if it exists -  just test the file, not the directory
    QFile testfile(newfilename);
    if (testfile.exists())
    {
        //no overwrite facility
        Message("SPIERSedit file " + file + ".spe already exists. SPIERSedit will not overwrite existing files - delete the old one manually before proceeding if you really want to do this.");
        return;
    }

    //now check we can create it OK
    if (!testfile.open(QIODevice::WriteOnly))
    {
        Message("ERROR - can't create SPIERSedit settings file " + file + ".spe - filename probably invalid");
        return;
    }

    testfile.close();
    testfile.remove(); //delete test version

    //OK, now we are go! Just copy the files, set the settings, call writesettings. Done!
    WriteSettings(); //have to save current one first...
    QDir fromdir(olddirname);
    QDir todir(newdirname);
    QDir rootdir(rootdirname);

    QDir newdir(rootdirname);
    if (newdir.mkdir(file) == false)
    {
        QString outstring = "ERROR - can't create SPIERSedit subdirectory ";
        outstring.append(todir.canonicalPath());
        outstring.append(" - please check directory permiossions");
        Message(outstring);
        return;
    }

    ProgressDialog cop;
    cop.Copy(fromdir, todir);
    RefreshCurves(); //Copy may have reset the curves

    requireProject()->setSettingsFileName(file);
    requireProject()->setFullSettingsFileName(newfilename);

    WriteSettings();
    RecentFile(requireProject()->fullSettingsFileName());
    BuildRecentFiles();
    WriteSuperGlobals();
    setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + requireProject()->settingsFileName() + " - " + slices.files[requireProject()->currentFile()]);
}

void MainWindow::Menu_File_Import()
{

    //Select files
    if (guiState().active())
        WriteSettings();

    QStringList files = QFileDialog::getOpenFileNames(
                            this,
                            "Select source images for SPIERS 1.1 dataset",
                            "D:/Research/3dFiles/Grinding/Acaen/5-2/Cut",
                            "Images (*.bmp)");

    // If nothing there, cancel
    if (files.isEmpty() || files.count() == 0)
        return;

    // Now we do a whole load of initialisation!
    std::sort(files.begin(), files.end());

    // Show the 2nd stage dialog
    NewProjectDialog impdialog;
    impdialog.exec();

    // Do some error checking and ways out!
    if (impdialog.Cancelled == true)
        return;

    //check to see if dataset actually exists - look for settings.dat
    QString Fname = files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString setname = Fname.left(lastsep);
    setname.append("/imed/settings.dat");
    QFile settings(setname);
    if (!(settings.exists()))
    {
        Message("ERROR - couldn't find a SPIERS 1.1 dataset here (imed/settings.dat missing)");
        return;
    }

    setname = Fname.left(lastsep);
    setname.append("/");
    setname.append(impdialog.fname);
    setname.append(".spe");

    QFile settings2(setname);
    if (settings2.exists())
    {
        QString outstring = "";
        outstring.append("ERROR - SPIERS edit file ");
        outstring.append(setname);
        outstring.append(" already exists!");
        Message(outstring);
        return;
    }

    //Finally check the filename is legal
    //How? Just check

    if (!settings2.open(QIODevice::WriteOnly))
    {
        QString outstring = "ERROR - can't create SPIERS edit settings file ";
        outstring.append(setname);
        outstring.append(" - filename probably invalid");
        Message(outstring);
        return;
    }

    //looks OK
    settings2.close();
    settings2.remove(); //delete test version
    // The names are the open project's until the new project's folder exists
    const QString newFullSettingsFileName = Fname.left(lastsep) + "/" + impdialog.fname + ".spe";
    const QString newSettingsFileName = impdialog.fname;

    setname = Fname.left(lastsep) + "/imed";
    QDir fromdir(setname);
    setname = Fname.left(lastsep) + "/" + impdialog.fname;
    QDir todir(setname);
    QDir newdir(Fname.left(lastsep));
    if (newdir.mkdir(impdialog.fname) == false)
    {
        QString outstring = "ERROR - can't create SPIERS edit subdirectory ";
        outstring.append(todir.canonicalPath());
        outstring.append(" - please check directory permiossions");
        Message(outstring);
        return;
    }

    //Now do set up
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().Brush_Flag_Restart();
        ClearImages();
    }
    ReplaceWithFreshProject();
    requireProject()->setFullSettingsFileName(newFullSettingsFileName);
    requireProject()->setSettingsFileName(newSettingsFileName);
    requireProject()->setFileNotes(impdialog.notes);
    requireProject()->updateSlices([&files](ProjectSlices &slices)
    {
        slices.files = files; //best make a copy I think
        slices.fileCount = slices.files.count();
    });

    GetSettings(fromdir); //applies defaults, tries to load. Need to do this here to get curves ready to read in!


    ProgressDialog cop;
    cop.Copy(fromdir, todir); //move files, import the curves


    SetUpGUIFromSettings();


    RecentFile(requireProject()->fullSettingsFileName());
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files;
    });

    // Almostly certainly could be cleaned up here!
    guiState().setCurrentOpenFileName(requireProject()->fullSettingsFileName());

    Start();


    WriteSuperGlobals();
    Message("SPIERS 1.1 dataset successfully converted to new format!");
}

void MainWindow::Menu_File_New()  //create from scratch

{
    if (guiState().active())
        WriteSettings();

    // Show the dialog - file selection is now done within it
    NewProjectDialog impdialog;
    impdialog.HideCopy();
    impdialog.exec();

    // Do some error checking and ways out!
    if (impdialog.Cancelled == true)
        return;

    QStringList files = impdialog.getFiles();

    // Should not happen (dialog validates), but guard anyway
    if (files.isEmpty())
        return;

    // Warn about tiff files
    for (const QString &f : files)
    {
        if (f.endsWith(".tif", Qt::CaseInsensitive) || f.endsWith(".tiff", Qt::CaseInsensitive))
        {
            Message("Tiff support is a relatively recent addition to SPIERSedit, and has not been extensively tested. Please can you submit an issue on the Palaeoware SPIERS GitHub repository should you encounter any issues.");
            break;
        }
    }

    QString Fname = files.at(0);
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
    QString setname = Fname.left(lastsep);
    setname.append("\\");
    setname.append(impdialog.fname);
    setname.append(".spe");

    QFile settings2(setname);
    if (settings2.exists())
    {
        QString outstring = "";
        outstring.append("ERROR - SPIERS edit file ");
        outstring.append(setname);
        outstring.append(" already exists!");
        Message(outstring);
        return;
    }

    //Finally check the filename is legal
    //How? Just try creating

    if (!settings2.open(QIODevice::WriteOnly))
    {
        QString outstring = "ERROR - can't create SPIERS edit settings file ";
        outstring.append(setname);
        outstring.append(" - filename probably invalid");
        Message(outstring);
        return;
    }

    //looks OK
    settings2.close();
    settings2.remove(); //delete test version

    // The names are the open project's until the new project's folder exists
    const QString newFullSettingsFileName = Fname.left(lastsep) + "/" + impdialog.fname + ".spe";
    const QString newSettingsFileName = impdialog.fname;

    QDir temp(Fname.left(lastsep)); //root directory
    if (temp.mkdir(newSettingsFileName) == false)   //make my new subdirectory, check worked OK
    {
        QString outstring = "ERROR - can't create SPIERS edit data subdirectory ";
        outstring.append(Fname.left(lastsep) + "/" + newSettingsFileName);
        outstring.append(" - filename probably invalid");
        Message(outstring);
        return;
    };

    //Now do set up
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().Brush_Flag_Restart();
        ClearImages();
    }
    ReplaceWithFreshProject();
    requireProject()->setFullSettingsFileName(newFullSettingsFileName);
    requireProject()->setSettingsFileName(newSettingsFileName);
    requireProject()->setFileNotes(impdialog.notes);
    requireProject()->updateSlices([&files](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files = files; //best make a copy I think
        slices.fileCount = slices.files.count();
    });
    ResetFilesDirty();


    ApplyDefaultSettings(); //applies defaults, tries to load

    // Apply user-specified pixel spacing
    requireProject()->setPixPerMM(impdialog.pixPerMM());
    requireProject()->setSlicePerMM(impdialog.slicePerMM());

    const int colMonoScale = impdialog.spinBox->value();
    requireProject()->updateGeometry([colMonoScale](ProjectGeometry &geometry)
    {
        geometry.colMonoScale = colMonoScale;
    });
    const int zsparsity = impdialog.spinBoxZ->value();
    const bool mirrored = impdialog.CheckMirrored->isChecked();
    requireProject()->updateOutputSettings([mirrored](ProjectOutputSettings &output)
    {
        output.mirroring = mirrored;
    });
    requireProject()->updateSlices([zsparsity](ProjectSlices &slices)
    {
        slices.zsparsity = zsparsity;
        if (slices.zsparsity > 1)
        {
            slices.files.clear();
            for (int i = 0; i < slices.fullFiles.count(); i += slices.zsparsity)
            {
                slices.files.append(slices.fullFiles[i]);
            }
            slices.fileCount = slices.files.count();
        }
    });
    //ApplyDefaultSettings ran before the sampling, so it set the last output file from the full stack
    const int lastOutputFile = requireProject()->slices().fileCount - 1;
    requireProject()->updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
    {
        output.lastOutputFile = lastOutputFile;
    });

    SetUpGUIFromSettings();
    //Raise the slice selector so it is clear this is tabbed but present
    g_mainWindow->SliceSelector->raise();
    DockOutputSettings->setVisible(true);

    //Set up a single output object
    OutputObject *o = new OutputObject("");

    QString sname = "Object";
    o->ComponentSegments.append(0);
    o->ComponentMasks.append(0);
    o->Name = "Object";
    o->Key = 0;
    o->Parent = -1;
    requireProject()->addOutputObject(o);
    requireProject()->adjustOutputObjectsCount(1);

    RefreshOO();

    //set up greyscale files - use progress bar window
    ProgressDialog cop;
    cop.GenerateAllBlank();

    RecentFile(requireProject()->fullSettingsFileName());

    Start();
}

void MainWindow::on_Slices_Per_MM_valueChanged(double value)
{
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setSlicePerMM(value);
    if (guiState().active())
        for (int i = 0; i < slices.fileCount; i++)
            SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}

void MainWindow::on_Pixels_Per_MM_valueChanged(double value)
{
    requireProject()->setPixPerMM(value);
}

void MainWindow::on_Edge_Down_MM_valueChanged(double value)
{
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewDown = value;
    });
}

void MainWindow::on_Edge_Left_MM_valueChanged(double value )
{
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewLeft = value;
    });
}

void MainWindow::on_CheckMirror_toggled(bool checked)
{
    ResetFilesDirty();
    requireProject()->updateOutputSettings([checked](ProjectOutputSettings &output)
    {
        output.mirroring = checked;
    });
}

void MainWindow::on_FirstFile_valueChanged(int value)
{
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.firstOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.firstOutputFile > output.lastOutputFile) LastFile->setValue(output.firstOutputFile + 1);
}

void MainWindow::on_LastFile_valueChanged(int value)
{
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.lastOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.lastOutputFile < output.firstOutputFile) FirstFile->setValue(output.lastOutputFile + 1);
}

void MainWindow::on_DownsampleXY_valueChanged(int value)
{
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.xyDownsample = value;
    });
}

void MainWindow::on_DownsampleZ_valueChanged(int value)
{
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.zDownsample = value;
    });
}

void MainWindow::on_PixelSensitivity_valueChanged(int value)
{
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = value;
    });
}

void MainWindow::on_MasksTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    //invert a yes/no
    for (int i = 0; i <= maxUsedMask; i++)
        if (item == maskSettings[i]->widgetitem)   //found it
        {
            //if (column==4)    MasksSettings[i]->Write=!(MasksSettings[i]->Write);
            if (column == 4)  maskSettings[i]->Show = !(maskSettings[i]->Show);
            if (column == 5)  maskSettings[i]->Lock = !(maskSettings[i]->Lock);
            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, maskSettings[i]->Name);

                if (temp != "") maskSettings[i]->Name = temp;
                RefreshOO();
            }

            if (column == 3)   //foreground
            {
                QColor newcol;

                newcol = QColorDialog::getColor(QColor(maskSettings[i]->ForeColour[0], maskSettings[i]->ForeColour[1], maskSettings[i]->ForeColour[2]));
                if (newcol.isValid())
                {
                    maskSettings[i]->ForeColour[0] = newcol.red();
                    maskSettings[i]->ForeColour[1] = newcol.green();
                    maskSettings[i]->ForeColour[2] = newcol.blue();

                    int c = maskSettings[i]->Contrast + 1;
                    if (c == 6) c = 20000; //big value, want 0's!
                    maskSettings[i]->BackColour[0] = maskSettings[i]->ForeColour[0] / c;
                    maskSettings[i]->BackColour[1] = maskSettings[i]->ForeColour[1] / c;
                    maskSettings[i]->BackColour[2] = maskSettings[i]->ForeColour[2] / c;
                }
            }


            if (column == 2)   //background - custom dialog
            {
                ContrastDialog cdialog(i);
                cdialog.exec();
            }
            RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            MasksTreeWidget->resizeColumnToContents(1); //resize text column
            ShowImage(graphicsView);
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_MasksTreeWidget_itemChanged(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(item);
    Q_UNUSED(column);
    return;
}


void MainWindow::on_actionLock_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Lock = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnlock_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Lock = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionShow_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Show = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionUnShow_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Show = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
}

void MainWindow::on_actionWrite_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Write = true;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnWrite_Selected_Masks_triggered()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                maskSettings[i]->Write = false;
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_MaskMoveUp_pressed()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Move selected mask up
    MasksTreeWidget->setUpdatesEnabled(false);
    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if ((maskSettings[i]->widgetitem) != nullptr)
                if ((maskSettings[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemAbove(maskSettings[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if ((maskSettings[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = maskSettings[i]->widgetitem;
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                maskSettings[i]->widgetitem = maskSettings[j]->widgetitem;

                                maskSettings[j]->ListOrder = temp;
                                maskSettings[j]->widgetitem = temp2;

                                /*                  int index=MasksTreeWidget->indexOfTopLevelItem(maskSettings[i]->widgetitem);
                                                    QTreeWidgetItem *temp1=MasksTreeWidget->takeTopLevelItem(index);
                                                    MasksTreeWidget->insertTopLevelItem(index-1,temp1);
                                */

                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                maskSettings[i]->widgetitem->setSelected(true);
                                maskSettings[j]->widgetitem->setSelected(false);
                                MasksTreeWidget->scrollToItem(maskSettings[j]->widgetitem);
                                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                                RefreshOneMaskItem(maskSettings[j]->widgetitem, j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                RefreshMasksBoxes();
                                return;

                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MainWindow::on_MaskMoveDown_pressed()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Move selected mask down
//  QTime t;
//  t.start();
    MasksTreeWidget->setUpdatesEnabled(false);

    if ((MasksTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE mask");
    else
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if ((maskSettings[i]->widgetitem) != nullptr)
                if ((maskSettings[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = MasksTreeWidget->itemBelow(maskSettings[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j <= maxUsedMask; j++)
                            if ((maskSettings[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = maskSettings[i]->ListOrder;
                                QTreeWidgetItem *temp2 = maskSettings[i]->widgetitem;
                                maskSettings[i]->ListOrder = maskSettings[j]->ListOrder;
                                maskSettings[i]->widgetitem = maskSettings[j]->widgetitem;

                                maskSettings[j]->ListOrder = temp;
                                maskSettings[j]->widgetitem = temp2;

                                //now do it in the widget
                                //find index
                                //int index=MasksTreeWidget->indexOfTopLevelItem(MasksSettings[i]->widgetitem);
                                //QTreeWidgetItem *temp1=MasksTreeWidget->takeTopLevelItem(index);
                                //MasksTreeWidget->insertTopLevelItem(index+1,temp1);
                                MasksTreeWidget->setFocus(Qt::OtherFocusReason);
                                maskSettings[i]->widgetitem->setSelected(true);
                                maskSettings[j]->widgetitem->setSelected(false);
                                MasksTreeWidget->scrollToItem(maskSettings[j]->widgetitem);
                                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                                RefreshOneMaskItem(maskSettings[j]->widgetitem, j);
                                MasksTreeWidget->setUpdatesEnabled(true);
                                RefreshMasksBoxes();
                                return;
                            }
                }
        }
    }
    MasksTreeWidget->setUpdatesEnabled(true);
}

void MainWindow::on_MaskAdd_pressed()
{
    QString s;
    QTextStream(&s) << "Mask " << requireProject()->maxUsedMask() + 1;
    Mask *m = new Mask(s);
    requireProject()->addMaskSetting(m);

    QStringList strings;
    strings.append("");
    strings.append(requireProject()->maskSettings()[requireProject()->maxUsedMask() + 1]->Name);
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled);
    MasksTreeWidget->addTopLevelItem(item);

    requireProject()->maskSettings()[requireProject()->maxUsedMask() + 1]->widgetitem = item; //store pointer
    RefreshOneMaskItem(item, requireProject()->maxUsedMask() + 1);
    requireProject()->adjustMaxUsedMask(1);
    RefreshMasksBoxes();

    //create colours, BG first

}

void MainWindow::on_MaskDelete_pressed()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (maxUsedMask == 0)
    {
        Message("Can't delete the last mask!");
        return;
    }
    QList <int> list;
    for (int i = 0;  i <= maxUsedMask; i++)
    {
        if ((maskSettings[i]->widgetitem) != nullptr)
            if ((maskSettings[i]->widgetitem)->isSelected())
            {
                list.append(i);
            }
    }
    if (list.count() > 0)
    {
        DeleteMaskDialog dialog(list);
        dialog.exec();

        CleanseOO();
        ShowImage(graphicsView);
        RefreshMasks();
        RefreshMasksBoxes();
        ResetUndo();
    }
}

void MainWindow::on_SegmentsTreeWidget_pressed(QModelIndex index)
{
    Q_UNUSED(index);
    return; //not used
}

void MainWindow::on_SegmentsTreeWidget_doubleClicked(QModelIndex index)
{
    Q_UNUSED(index);
    return; //not used
}


void MainWindow::on_actionLock_selected_segments_triggered()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr)
            if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Locked = true;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionUnlock_selected_segments_triggered()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Locked = false;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
}

void MainWindow::on_actionActivate_selected_segments_triggered()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Activated = true;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
    previewWidget3D->rebuildAll();
}


void MainWindow::on_actionDeactivate_selected_segments_triggered()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr) if ((segments[i]->widgetitem)->isSelected())
            {
                segments[i]->Activated = false;
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
            }
    }
    ShowImage(graphicsView);
    previewWidget3D->rebuildAll();
}



void MainWindow::on_SegmentMoveUp_pressed()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //Move selected segment up list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if ((segments[i]->widgetitem) != nullptr)
                if ((segments[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemAbove(segments[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if ((segments[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = segments[i]->widgetitem;
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                segments[i]->widgetitem = segments[j]->widgetitem;

                                segments[j]->ListOrder = temp;
                                segments[j]->widgetitem = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                segments[i]->widgetitem->setSelected(true);
                                segments[j]->widgetitem->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(segments[j]->widgetitem);
                                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                                RefreshOneSegmentItem(segments[j]->widgetitem, j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                RefreshSegmentsBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(false);
}

void MainWindow::on_SegmentMoveDown_pressed()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //Move selected segment down list - code from masks equivalent
    SegmentsTreeWidget->setUpdatesEnabled(false);

    if ((SegmentsTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE segment");
    else
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if ((segments[i]->widgetitem) != nullptr)
                if ((segments[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = SegmentsTreeWidget->itemBelow(segments[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < segmentCount; j++)
                            if ((segments[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = segments[i]->ListOrder;
                                QTreeWidgetItem *temp2 = segments[i]->widgetitem;
                                segments[i]->ListOrder = segments[j]->ListOrder;
                                segments[i]->widgetitem = segments[j]->widgetitem;

                                segments[j]->ListOrder = temp;
                                segments[j]->widgetitem = temp2;

                                //now do it in the widget
                                SegmentsTreeWidget->setFocus(Qt::OtherFocusReason);
                                segments[i]->widgetitem->setSelected(true);
                                segments[j]->widgetitem->setSelected(false);
                                SegmentsTreeWidget->scrollToItem(segments[j]->widgetitem);
                                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                                RefreshOneSegmentItem(segments[j]->widgetitem, j);
                                SegmentsTreeWidget->setUpdatesEnabled(true);
                                RefreshSegmentsBoxes();
                                return;
                            }
                }
        }
    }
    SegmentsTreeWidget->setUpdatesEnabled(false);
}


//These are menu equivs to my buttons in mask/seg toolboxes - passthrough slots
void MainWindow::on_actionNew_mask_triggered()
{
    on_MaskAdd_pressed();
}
void MainWindow::on_actionDelete_selected_mask_s_triggered()
{
    on_MaskDelete_pressed();
}
void MainWindow::on_actionCreate_new_segment_triggered()
{
    on_SegmentAdd_pressed();
}
void MainWindow::on_actionDelete_selected_segments_triggered()
{
    on_SegmentDelete_pressed();
}

void MainWindow::on_actionSettings_triggered()
{
    SettingsDialog Dialog;
    Dialog.exec();
    BuildRecentFiles();
    previewWidget3D->applyBuildPriority();
}

void MainWindow::on_actionHistorgram_triggered(bool checked)
{
    if (checked) // show the toolbox
        DockHist->setVisible(true);
    else                                // hide it
        DockHist->setVisible(false);

    const bool show = checked;
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showHistogram = show;
    });
}

void MainWindow::on_actionHistogram_shows_selected_triggered(bool checked)
{
    const bool show = checked;
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.histogramSelectedOnly = show;
    });
    ShowImage(graphicsView);
}


void MainWindow::on_actionCurve_markers_as_crosses_triggered()
{
    cmac();
}




void MainWindow::on_actionLock_curve_shape_triggered(bool checked)
{
    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = checked;
    });
}




void MainWindow::on_actionNew_Output_Object_triggered()
{
    on_OONew_clicked();
}

void MainWindow::on_actionNew_Output_Object_Group_triggered()
{
    on_OOGroup_clicked();
}

void MainWindow::on_actionDelete_Output_Object_triggered()
{
    on_OODelete_clicked();
}



void MainWindow::on_actionInfo_triggered(bool checked)
{
    if (checked) // show the toolbox
        DockInfo->setVisible(true);
    else                                // hide it
        DockInfo->setVisible(false);

    const bool show = checked;
    requireProject()->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showInfo = show;
    });
}


void MainWindow::on_actionHidden_masks_locked_for_generation_triggered()
{
    const bool locked = actionHidden_masks_locked_for_generation->isChecked();
    requireProject()->updateGenerationSettings([locked](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = locked;
    });
}

void MainWindow::on_actionSegment_brush_applies_masks_triggered()
{
    const bool applies = actionSegment_brush_applies_masks->isChecked();
    requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesMasks = applies;
    });
}



void MainWindow::on_CheckBoxRangeSelectedOnly_toggled(bool checked)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = checked;
    });
}

void MainWindow::on_CheckBoxRangeHardFill_toggled(bool checked)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = checked;
    });
}



void MainWindow::on_tabWidget_currentChanged(int index)
{
    GenInvert->setVisible(true);
    GenerateAuto->setVisible(true);

    if (index == 1 || index == 2 || index == 3 || index == 4 || index == 5) GenInvert->setVisible(false);
    if (index == 1 || index == 3 || index == 4 || index == 5)
    {
        GenerateAuto->setCheckState(Qt::CheckState::Unchecked);
        GenerateAuto->setVisible(false);
    }
    if (index != 5)
    {
        if (chkGradientsPreview->isChecked())
        {
            chkGradientsPreview->setChecked(false);
            DoGradientsUpdate();
        }
    }
}

void MainWindow::on_actionChange_downsampling_triggered()
{
    if (!guiState().active()) return;
    ResampleDialog dialog;
    dialog.exec();
}

void MainWindow::on_actionAb_out_triggered()
{
    AboutDialog d;
    d.exec();
}

/**
 * @brief MainWindow::on_actionCheck_for_Updates_triggered
 */
void MainWindow::on_actionCheck_for_Updates_triggered()
{
    NetModule *netModule = new NetModule(this);
    netModule->checkForNewManual();
}

/**
 * @brief MainWindow::on_actionTestCrashHandler_triggered
 * Tests the crash handler by triggering an intentional crash.
 */
void MainWindow::on_actionTestCrashHandler_triggered()
{
    if (QMessageBox::question(this, QStringLiteral("Test Crash Handler"),
                              QStringLiteral("This will intentionally crash the application to test the crash handler.\n\n"
                                             "Continue?"))
            == QMessageBox::Yes)
    {
        CrashDetector::testCrash(QStringLiteral("SPIERSedit"));
    }
}

/**
 * @brief MainWindow::onConnectivityChanged
 * Enables or disables network-dependent menu items as internet access changes.
 */
void MainWindow::onConnectivityChanged(bool online)
{
    actionCheck_for_Updates->setEnabled(online);
}



void MainWindow::on_actionTEST_triggered()
{
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();

    foreach (OutputObject *o, outputObjects)
    {
        o->ComponentSegments.append(1);
    }
    RefreshOO();
}









void MainWindow::on_actionThreshold_triggered()
{

}








void MainWindow::on_actionCycle_Bright_Segment_Mask_triggered()
{
    if (actionBright->isChecked())
    {
        actionSegment->setChecked(true);
        requireProject()->setCurrentMode(4);
        ShowImage(graphicsView);
        return;
    }
    if (actionSegment->isChecked())
    {
        actionMask->setChecked(true);
        requireProject()->setCurrentMode(1);
        ShowImage(graphicsView);
        return;
    }

    if (actionMask->isChecked())
    {
        actionBright->setChecked(true);
        requireProject()->setCurrentMode(0);
        ShowImage(graphicsView);
        return;
    }

}


void MainWindow::on_action1_x_1_triggered()
{

}


void MainWindow::on_actionIncrease_Size_triggered()
{
    BrushSize->setValue(BrushSize->value() + 1);
}


void MainWindow::on_actionDecrease_Size_triggered()
{
    BrushSize->setValue(BrushSize->value() - 1);
}


void MainWindow::on_trainML_clicked()
{
    m_mlInterface->SampleAndTrain();
}


void MainWindow::on_actionSegment_brush_applies_locks_triggered()
{
    const bool applies = actionSegment_brush_applies_locks->isChecked();
    requireProject()->updateBrushSettings([applies](ProjectBrushSettings &brushSettings)
    {
        brushSettings.segmentAppliesLocks = applies;
    });
}


void MainWindow::on_btnMLActivateFeature_clicked()
{
    m_mlInterface->UIActivateSelectedFeatures(true);
}


void MainWindow::on_btnMLDeactivateFeature_clicked()
{
    m_mlInterface->UIActivateSelectedFeatures(false);
}


void MainWindow::on_btnMLAddFeature_clicked()
{
    m_mlInterface->UIAddFeature();
}


void MainWindow::on_btnMLRemoveFeature_clicked()
{
    m_mlInterface->UIDeleteSelectedFeatures();
}


void MainWindow::on_spinBoxMinSampleCount_valueChanged(int arg1)
{
    m_mlInterface->SetMinSampleCount(arg1);
}


void MainWindow::on_spinBoxMLTrees_valueChanged(int arg1)
{
    m_mlInterface->SetTreeCount(arg1);
}


void MainWindow::on_spinBoxMLDepth_valueChanged(int arg1)
{
    m_mlInterface->SetTreeDepth(arg1);
}


void MainWindow::on_spinBoxMLSampling_valueChanged(int arg1)
{
    m_mlInterface->SetSamplePercent(arg1);
}




void MainWindow::on_actionCalculate_Features_triggered()
{
    m_mlInterface->CalculateFeatureData();
}


void MainWindow::on_actionSave_feature_set_triggered()
{
    m_mlInterface->SaveFeaturesToFile();
}


void MainWindow::on_actionLoad_feature_set_triggered()
{
    m_mlInterface->LoadFeaturesFromFile();
}


void MainWindow::on_actionRemove_feature_files_triggered()
{
    m_mlInterface->RemoveAllCacheFiles(false);
}


void MainWindow::on_actionClear_sample_triggered()
{
    m_mlInterface->ResetRFAndSample();
}



void MainWindow::on_actionCT_simpl_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::CT_Simple);
}


void MainWindow::on_actionCT_complex_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::CT_Complex);
}


void MainWindow::on_actionColour_simple_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::Colour_Simple);
}


void MainWindow::on_actionColour_complex_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::Colour_Complex);
}


void MainWindow::on_actionMLAuto_Update_triggered()
{
    m_mlInterface->SampleAndTrain(true);
}


