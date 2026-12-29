/**
 * @file
 * Source: Main Window: construction, docks, menus, timers and help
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

#include "project/curve.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/commandstep.h"
#include "../../../../SPIERScommon/src/crashdetector.h"
#include "../../../../SPIERScommon/src/netmodule.h"
#include "gui/dialogs/aboutdialog.h"
#include "gui/widgets/actionicons.h"
#include "app/appsettings.h"
#include "app/failurereport.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "io/fileio.h"
#include "io/slices/greyfiles.h"
#include "io/slices/slicefiles.h"
#include "gui/dialogs/generatetestdata.h"
#include "app/guistate.h"
#include "gui/views/histogramview.h"
#include "project/outputobject.h"
#include "gui/views/paintbrush.h"
#include "gui/panels/panelscrollarea.h"
#include "gui/views/rangehistogramscene.h"
#include "gui/views/rangehistogramview.h"
#include "gui/dialogs/settingsdialog.h"
#include "project/slicewriter.h"
#include "undo/slicechangerecorder.h"
#include "gui/panels/undohistorypanel.h"
#include "ml/mlinterface.h"
#include "ml/mlprogress.h"
#include "gui/dialogs/mlupdateblockingdialog.h"

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFormLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QImageWriter>
#include <QSpinBox>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTimer>
#include <QMessageBox>
#include <QPushButton>

static constexpr int PANEL_MINIMUM_HEIGHT = 30; /// Smallest height of a panel's scrolling contents (below its title bar)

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
    // A file that cannot be read: the user chooses to retry, or to go on without it
    setReadFailureHandler([this](const QString &message)
    {
        return ShowReadFailure(message);
    });
    // A cache file that cannot be used is computed again; the user is told
    setCacheFailureHandler([this](const QString &message)
    {
        ShowCacheFailure(message);
    });
    // A file that cannot be written: the user chooses to retry now, later, or give it up
    setWriteFailureHandler([this](const QString &message, bool canRetryLater)
    {
        return ShowWriteFailure(message, canRetryLater);
    });
    // A program bug is reported to the user, who chooses whether to carry on
    setProgramErrorHandler([this](const QString &message)
    {
        ShowProgramError(message);
    });
    // Machine-learning work shows its progress in the ML dialog
    MLProgress::setListener(MLUpdateBlockingDialog::progressListener());
    // Generation inside a command records the other slices it changes for the command's undo step
    setGenerationRecorderFactory(&makeGenerationUndoRecorder);
    // Saving the .spe takes what only the window holds into the project first
    setSettingsWriteHandler([this]()
    {
        CaptureSettingsForSaving();
    });
    // The ML code's features are saved; the project keeps the list read from the file
    if (m_mlInterface)
    {
        setMlFeaturesForSaving([this]()
        {
            return m_mlInterface->DumpFeaturesToByteArray();
        });
    }
    // A segment image that cannot be read: the user may fix the file before it is read again
    setSegmentImageLoadFailedHandler([this](const QString &file)
    {
        QMessageBox::warning(this, "Problem opening file", "Couldn't load segment image, oh dear!  " + file + "\nWill try again - perhaps you can fix the file?");
    });
    setupUi(this);
    masksPanel->setMainWindow(this);
    segmentsPanel->setMainWindow(this);
    curvesPanel->setMainWindow(this);
    outputObjectsPanel->setMainWindow(this);
    outputSettingsPanel->setMainWindow(this);
    generationPanel->setMainWindow(this);
    if (m_mlInterface)
    {
        // The Generation panel shows the ML model: its feature table, status line and the slice it generates
        m_mlInterface->SetListener(generationPanel);
    }
    // The radial correction starts from its controls' values (the project's defaults); ShowRadialSettings() keeps it in step
    bh->SetParams(generationPanel->CentreX->value(), generationPanel->CentreY->value(), generationPanel->HardeningRadiusSpinBox->value(), generationPanel->AdjustRadialSpinBox->value());
    // Every dialog, message box and progress box takes its title bar icon from the application
    qApp->setWindowIcon(windowIcon());
    setStatusBar(nullptr);
    guiState().setCurrentOpenFileName("");

    showMaximized();

    SetUpDocks();

    // Disable window menu items by default (no project loaded yet)
    SetWindowMenuState(false);

    // The Test menu is for developers: hide it in release builds (hiding the QMenu itself
    // leaves its title in the menu bar, so hide its menu action) and disable its actions
#ifndef QT_DEBUG
    menuTest->menuAction()->setVisible(false);
    actionTestCrashHandler->setEnabled(false);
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

    QObject::connect(generationPanel->BoostSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostSpinBoxChanged(int)));
    QObject::connect(generationPanel->BoostRadiusSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostRadiusSpinBoxChanged(int)));
    QObject::connect(generationPanel->BoostAdjustSpinBox, SIGNAL(valueChanged(int)), this, SLOT(BoostAdjustSpinBoxChanged(int)));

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

    SetThemedActionIcons();




    //now set up the range graphics scene
    //RangeGraphicsView=(QGraphicsView *) new RangeHistogramView;
    RangeHistogramView *n = new RangeHistogramView;
    RangeGraphicsView = (QGraphicsView *) n;
    generationPanel->verticalLayoutRange->addWidget(RangeGraphicsView);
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

    //Install event handler at application level - this catches all wheel events and
    //sends them to the graphics view
    qApp->installEventFilter(graphicsView);

    ExportingImages = false;
    guiState().listDoubleClickTimer().start();

    centerIcon = new BeamHardeningCenterIcon();

    // The panels that work on a project wait for one: Start() enables them
    dockWidget_Main->setEnabled(false);
    dockWidget_Generate->setEnabled(false);
    SliceSelector->setEnabled(false);
    DockMasksSettings->setEnabled(false);
    DockSegmentsSettings->setEnabled(false);
    DockCurvesSettings->setEnabled(false);
    DockOutputSettings->setEnabled(false);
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

MLInterface *MainWindow::mlInterface() const
{
    return m_mlInterface.get();
}

void MainWindow::ShowProgramError(const QString &message)
{
    QMessageBox box(QMessageBox::Critical, QStringLiteral("Program error"),
                    QStringLiteral("SPIERSedit has found an internal error:\n\n%1\n\n"
                                   "This is a bug in SPIERSedit; please report it. What was being done has been left undone "
                                   "or finished with a safe default. Saving keeps your work, but check it afterwards.").arg(message),
                    QMessageBox::NoButton, this);
    QPushButton *carryOn = box.addButton(QStringLiteral("Carry on"), QMessageBox::AcceptRole);
    QPushButton *carryOnAndSave = box.addButton(QStringLiteral("Carry on and save"), QMessageBox::AcceptRole);
    QPushButton *saveAndQuit = box.addButton(QStringLiteral("Save and quit"), QMessageBox::DestructiveRole);
    QPushButton *quitWithoutSaving = box.addButton(QStringLiteral("Quit without saving"), QMessageBox::DestructiveRole);
    box.setDefaultButton(carryOn);
    box.setEscapeButton(carryOn);
    box.exec();
    if (box.clickedButton() == carryOnAndSave || box.clickedButton() == saveAndQuit)
    {
        SaveProject();
        requireProject()->sliceWriter().flush();
    }
    if (box.clickedButton() == saveAndQuit || box.clickedButton() == quitWithoutSaving)
    {
        exit(EXIT_FAILURE); // as a fatal error always has: a failure code for whoever started the program
    }
}

WriteFailureChoice MainWindow::ShowWriteFailure(const QString &message, bool canRetryLater)
{
    static bool showing = false; /// A box is open: another failure meanwhile waits for its answer
    if (showing)
    {
        return canRetryLater ? WriteFailureChoice::RetryLater : WriteFailureChoice::StopTrying;
    }
    showing = true;
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true); // no autosave or undo step while the box is open

    QString text = message + QStringLiteral("\n\nRetry now: try again at once.");
    if (canRetryLater)
    {
        text += QStringLiteral("\nKeep trying later: keep the changes and try again each time the project is saved.");
    }
    text += QStringLiteral("\nStop trying: give up; the changes that were to be written are lost.");
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Could not save a working file"), text, QMessageBox::NoButton, this);
    QPushButton *retryNow = box.addButton(QStringLiteral("Retry now"), QMessageBox::AcceptRole);
    QPushButton *retryLater = nullptr;
    if (canRetryLater)
    {
        retryLater = box.addButton(QStringLiteral("Keep trying later"), QMessageBox::RejectRole);
    }
    QPushButton *stopTrying = box.addButton(QStringLiteral("Stop trying"), QMessageBox::DestructiveRole);
    box.setDefaultButton(retryNow);
    box.setEscapeButton(canRetryLater ? retryLater : stopTrying);
    box.exec();

    guiState().setTimersPaused(timersWerePaused);
    showing = false;
    if (box.clickedButton() == retryNow)
    {
        return WriteFailureChoice::RetryNow;
    }
    if (canRetryLater && box.clickedButton() == retryLater)
    {
        return WriteFailureChoice::RetryLater;
    }
    Q_UNUSED(stopTrying);
    return WriteFailureChoice::StopTrying;
}

ReadFailureChoice MainWindow::ShowReadFailure(const QString &message)
{
    static bool showing = false; /// A box is open: another failure meanwhile goes on without its file this time
    if (showing)
    {
        return ReadFailureChoice::NotAsked;
    }
    showing = true;
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true); // no autosave or undo step while the box is open

    QMessageBox box(QMessageBox::Warning, QStringLiteral("Could not read a file"), message, QMessageBox::NoButton, this);
    QPushButton *retryNow = box.addButton(QStringLiteral("Retry now"), QMessageBox::AcceptRole);
    QPushButton *continueWithout = box.addButton(QStringLiteral("Continue without it"), QMessageBox::RejectRole);
    box.setDefaultButton(retryNow);
    box.setEscapeButton(continueWithout);
    box.exec();

    guiState().setTimersPaused(timersWerePaused);
    showing = false;
    return box.clickedButton() == retryNow ? ReadFailureChoice::RetryNow : ReadFailureChoice::ContinueWithout;
}

void MainWindow::ShowCacheFailure(const QString &message)
{
    static bool showing = false; /// A box is open: another failure meanwhile is only logged
    if (m_cacheWarningsOff || showing)
    {
        return;
    }
    showing = true;
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);

    QMessageBox box(QMessageBox::Warning, QStringLiteral("Machine-learning cache"), message, QMessageBox::Ok, this);
    QCheckBox *dontWarn = new QCheckBox(QStringLiteral("Don't warn me again"), &box);
    box.setCheckBox(dontWarn);
    box.exec();
    m_cacheWarningsOff = dontWarn->isChecked();

    guiState().setTimersPaused(timersWerePaused);
    showing = false;
}

void MainWindow::ResolveHeldWrites()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    writer.flush();
    while (writer.heldCount() > 0)
    {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("Could not save working files"),
                        QStringLiteral("%1 working file(s) of the project being closed could not be written. Retry, or close "
                                       "without them (their changes are lost)?").arg(writer.heldCount()),
                        QMessageBox::NoButton, this);
        QPushButton *retry = box.addButton(QStringLiteral("Retry"), QMessageBox::AcceptRole);
        box.addButton(QStringLiteral("Close without them"), QMessageBox::DestructiveRole);
        box.setDefaultButton(retry);
        box.exec();
        if (box.clickedButton() != retry)
        {
            writer.dropHeld();
            return;
        }
        writer.flush();
    }
}

MainWindow::~MainWindow()
{
//  qDebug()<<"In destructor";
//  qDebug()<<"In destructor1";
    if (guiState().active()) WriteSettings();
//  qDebug()<<"In destructor2";
    WriteSuperGlobals();
//  qDebug()<<"In destructor3";
    saveChangedSliceData(requireProject()->currentFile());
//  qDebug()<<"In destructor4";
    ResolveHeldWrites();

    //The project deletes its segments, masks, curves and output objects
    requireProject()->undoHistory().clear();

//  qDebug()<<"Exited successfully";
    return;
}

void MainWindow::InitStates()
//set up window/menu states in accord with default show/hide status.
{
    actionMain_Toolbox->setChecked(true);
    actionGeneration->setChecked(true);
    m_refillingBoxes = false;
    //Do other inits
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
    outputObjectsPanel->refresh();
}

/**
 *
 * Copies what only the window holds into the project, for WriteSettings():
 * the notes, the window layout and the ML settings.
 *
 **/
void MainWindow::CaptureSettingsForSaving()
{
    requireProject()->setNotes(plainTextEdit->toPlainText());
    requireProject()->setWindowLayout(saveState(SPEFILEVERSION));
    ProjectMLSettings mlSettings;
    mlSettings.incrementalSampling = actionIncremental_sampling->isChecked();
    mlSettings.samplePercent = generationPanel->spinBoxMLSampling->value();
    mlSettings.treeDepth = generationPanel->spinBoxMLDepth->value();
    mlSettings.treeCount = generationPanel->spinBoxMLTrees->value();
    mlSettings.minSampleCount = generationPanel->spinBoxMinSampleCount->value();
    requireProject()->setMlSettings(mlSettings);
}

/**
 *
 * Shows the window layout and the ML settings read from the .spe; a new
 * project has none, and the window keeps what it shows.
 *
 **/
void MainWindow::ShowSavedLayoutAndMLSettings()
{
    const QByteArray layout = requireProject()->windowLayout();
    if (!layout.isEmpty())
    {
        restoreState(layout, SPEFILEVERSION);
    }
    // Setting a box runs its slot, which passes the value to the ML code
    const ProjectMLSettings mlSettings = requireProject()->mlSettings();
    if (mlSettings.incrementalSampling)
    {
        actionIncremental_sampling->setChecked(*mlSettings.incrementalSampling);
    }
    if (mlSettings.samplePercent)
    {
        generationPanel->spinBoxMLSampling->setValue(*mlSettings.samplePercent);
    }
    if (mlSettings.treeDepth)
    {
        generationPanel->spinBoxMLDepth->setValue(*mlSettings.treeDepth);
    }
    if (mlSettings.treeCount)
    {
        generationPanel->spinBoxMLTrees->setValue(*mlSettings.treeCount);
    }
    if (mlSettings.minSampleCount)
    {
        generationPanel->spinBoxMinSampleCount->setValue(*mlSettings.minSampleCount);
    }
}

void MainWindow::SetUpGUIFromSettings()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    // The curve selected in the .spe. Rebuilding the curve list below starts
    // with no row selected and records that, so keep the saved value to select
    // its row afterwards.
    const int savedCurve = requireProject()->selectedCurve();
    ShowSavedLayoutAndMLSettings(); // before the panels are shown or hidden, as when ReadSettings() restored it
    //qDebug()<<QImageReader::supportedImageFormats ();
    //qDebug()<<QImageWriter::supportedImageFormats ();
    clearSliceCache(); //make sure cache is empty
    bool t = guiState().active();
    guiState().setActive(false); //turn off updates while I do this

    plainTextEdit->setPlainText(requireProject()->notes());
    //set up stretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.fullStretches.count() != slices.fullFiles.count())
        {
            slices.fullStretches.clear();
            for (int i = 0; i < slices.fullFiles.count(); i++)
                slices.fullStretches.append(i + 1);
        }
    });

    //do similar for stretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else slices.stretches = slices.fullStretches;
    });

    SliderPos->setMaximum(slices.fileCount);
    PosSpinBox->setMaximum(slices.fileCount);
    SliderPos->setMinimum(1);
    PosSpinBox->setMinimum(1);
    SliderPos->setValue(requireProject()->currentFile() + 1);
    PosSpinBox->setValue(requireProject()->currentFile() + 1);

    //SliderPos->setValue(CurrentFile);
    //work out slider etc settings from currentzoom

    DontRedoZoom = true; //avoid cascades on updating controls
    const double zoom = requireProject()->displaySettings().zoom;
    double t2 = log10(zoom * 100);
    int slider = static_cast<int>((t2 - 1.0) * 500.00);
    ZoomSpinBox->setValue(static_cast<int>(zoom * 100));
    ZoomSlider->setValue(slider);
    DontRedoZoom = false;

    // Setting a control can change the settings (its slot), so each value is read just before
    MinSlider->setValue(requireProject()->displaySettings().contrastMin);
    MaxSlider->setValue(requireProject()->displaySettings().contrastMax);

    if (timer2) timer2->start(appSettings().undoTimerSeconds() * 1000);

    //Set from mode
    //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
    if (requireProject()->currentMode() == EditMode::Brighten) actionBright->setChecked(true);
    if (requireProject()->currentMode() == EditMode::Mask) actionMask->setChecked(true);
    if (requireProject()->currentMode() == EditMode::Curve) actionCurve->setChecked(true);
    if (requireProject()->currentMode() == EditMode::Lock) actionLock->setChecked(true);
    if (requireProject()->currentMode() == EditMode::Segment) actionSegment->setChecked(true);
    if (requireProject()->currentMode() == EditMode::Recalc) actionRecalc->setChecked(true);


    BrushSize->setValue(requireProject()->brushSettings().size);

    SpinUp->setValue(requireProject()->brushSettings().brightenUp);
    SpinDown->setValue(requireProject()->brushSettings().brightenDown);
    SpinSoft->setValue(requireProject()->brushSettings().brightenSoft);

    generationPanel->BoostRadiusSpinBox->setValue(requireProject()->generationSettings().lceRadius);
    generationPanel->BoostSpinBox->setValue(requireProject()->generationSettings().lceBoost);
    generationPanel->BoostAdjustSpinBox->setValue(requireProject()->generationSettings().lceAdjust);
    TransSlider->setValue(requireProject()->displaySettings().transparency);

    actionThreshold->setChecked(requireProject()->displaySettings().showThreshold);
    actionShowMasks->setChecked(requireProject()->displaySettings().showMasks);
    actionShowSegs->setChecked(requireProject()->displaySettings().showSegments);
    actionSquare->setChecked(requireProject()->brushSettings().square);

    actionHidden_masks_locked_for_generation->setChecked(requireProject()->generationSettings().hiddenMasksLocked);
    actionSegment_brush_applies_masks->setChecked(requireProject()->brushSettings().segmentAppliesMasks);
    actionSegment_brush_applies_locks->setChecked(requireProject()->brushSettings().segmentAppliesLocks);

    actionSquare->setChecked(requireProject()->brushSettings().square);
    actionCurve_markers_as_crosses->setChecked(requireProject()->editingOptions().curveMarkersAsCrosses);
    actionLock_curve_shape->setChecked(requireProject()->editingOptions().curveShapeLocked);
    action3D_Brush->setChecked(requireProject()->brushSettings().threeD);
    RefreshMasksBoxes();
    RefreshSegmentsBoxes();
    masksPanel->refresh();
    masksPanel->applyColumnWidths();

    segmentsPanel->refresh();
    segmentsPanel->applyColumnWidths();

    curvesPanel->refresh();
    curvesPanel->applyColumnWidths();


    outputObjectsPanel->refresh();
    outputObjectsPanel->applyColumnWidths();

    outputSettingsPanel->showProjectSettings();

    //GUI elements for generation toolbox
    // The gradient boxes and preview tick follow the project (File > New resets them; Open reads them)
    SetGradientDensity(requireProject()->generationSettings().gradientDensity);
    SetGradientMaxDist(requireProject()->generationSettings().gradientMaxDist);
    SetGradientMaxDistValue(requireProject()->generationSettings().gradientMaxDistValue);
    SetGradientMinDist(requireProject()->generationSettings().gradientMinDist);
    SetGradientMinDistValue(requireProject()->generationSettings().gradientMinDistValue);
    generationPanel->chkGradientsPreview->setChecked(guiState().gradientPreview());
    ShowRadialSettings(); //likewise the radial correction's

    //Enable Everything
    actionSave_Settings->setEnabled(true);
    actionChange_downsampling->setEnabled(true);
    actionSave_As->setEnabled(true);
    actionOutput_and_Render->setEnabled(true);
    menuMode->setEnabled(true);
    menuSlice_Spacing->setEnabled(true);
    menuOutput->setEnabled(true);
    menuUndo->setEnabled(true);
    menuBrush->setEnabled(true);
    menuMasks->setEnabled(true);
    menuSegments->setEnabled(true);
    menuCurves->setEnabled(true);
    menuWindow->setEnabled(true);
    SetWindowMenuState(true);  // Enable window menu items when project is opened
    dockWidget_Main->setEnabled(true);
    dockWidget_Generate->setEnabled(true);
    SliceSelector->setEnabled(true);
    DockMasksSettings->setEnabled(true);
    DockCurvesSettings->setEnabled(true);
    DockOutputSettings->setEnabled(true);
    DockSegmentsSettings->setEnabled(true);
    menuML->setEnabled(true);

    //qDebug()<<"MG3";
    SliceSelector->setVisible(requireProject()->panelSettings().showSliceSelector);
    actionSlice_Selector->setChecked(requireProject()->panelSettings().showSliceSelector);
    DockMasksSettings->setVisible(requireProject()->panelSettings().showMasks);
    actionMasks->setChecked(requireProject()->panelSettings().showMasks);
    DockCurvesSettings->setVisible(requireProject()->panelSettings().showCurves);
    actionCurves->setChecked(requireProject()->panelSettings().showCurves);
    DockSegmentsSettings->setVisible(requireProject()->panelSettings().showSegments);
    actionSegments->setChecked(requireProject()->panelSettings().showSegments);
    dockWidget_Generate->setVisible(requireProject()->panelSettings().showGeneration);
    actionGeneration->setChecked(requireProject()->panelSettings().showGeneration);
    DockOutputSettings->setVisible(requireProject()->panelSettings().showOutput);
    actionOutput->setChecked(requireProject()->panelSettings().showOutput);
    dockWidget_Main->setVisible(requireProject()->panelSettings().showToolbox);
    actionMain_Toolbox->setChecked(requireProject()->panelSettings().showToolbox);
    DockHist->setVisible(requireProject()->panelSettings().showHistogram);
    actionHistorgram->setChecked(requireProject()->panelSettings().showHistogram);
    DockInfo->setVisible(requireProject()->panelSettings().showInfo);
    actionInfo->setChecked(requireProject()->panelSettings().showInfo);
    DockPreview3D->setVisible(requireProject()->panelSettings().show3DPreview);
    action3DPreview->setChecked(requireProject()->panelSettings().show3DPreview);
    actionHistogram_shows_selected->setChecked(requireProject()->panelSettings().histogramSelectedOnly);

    //Do the generation stuff
    SetUpGenerationToolbox(requireProject()->currentSegment());

    SliderPos->setEnabled(true);
    PosSpinBox->setEnabled(true);
    toolBar->setEnabled(true);

    //qDebug()<<"MG4";

    SliceSelectorList->clear();
    //Now populate the slice list
    //qDebug()<<"MG5"<<Files.count();
    for (int i = 0; i < slices.files.count(); i++)
    {

        QString Fname = TextForSliceSelectorBox(i);

        QListWidgetItem *item = new QListWidgetItem;

        QFont f;
        item->setText(Fname);

        f.setBold(true);
        if ((i + 1) % 10 == 0) item->setFont(f); // font.setBold(true);
        if ((i + 1) % 50 == 0)
        {
            item->setForeground(QColor(100, 149, 237));
        }
        if ((i + 1) % 100 == 0)
        {
            item->setForeground(QColor("blue"));
        }

        SliceSelectorList->addItem(item);


    }
    //qDebug()<<"MG6";

    SliceSelectorList->item(requireProject()->currentFile())->setSelected(true);
    //qDebug()<<"MG7";

    //set the selected curve (if there is one)
    //qDebug()<<"MG5";
    if (savedCurve >= 0 && savedCurve < curves.count() && curvesPanel->item(savedCurve) != nullptr)
    {
        // Selecting the row records the selection (on_CurvesTreeWidget_itemSelectionChanged)
        curvesPanel->CurvesTreeWidget->clearSelection();
        curvesPanel->item(savedCurve)->setSelected(true);
    }

    //qDebug()<<"MG6";
    guiState().setActive(t);
    //work out cwidth and cheight and fwidth, fheight
    QImage f(slices.files[0]);
    const int sourceWidth = f.width();
    const int sourceHeight = f.height();

    requireProject()->updateGeometry([sourceWidth, sourceHeight](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.fwidth = sourceWidth / geometry.colMonoScale;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
        geometry.fheight = sourceHeight / geometry.colMonoScale;
    });
    //qDebug()<<"MG7";

    requireProject()->updateGeometry([sourceWidth](ProjectGeometry &geometry)
    {
        geometry.cwidth4 = geometry.greyImage ? ProjectGeometry::paddedWidth(sourceWidth) : sourceWidth;
    });

    actionMask_Advance_slice_after_copy_operation->setChecked(requireProject()->editingOptions().masksMoveForward);
    actionMaskGo_back_one_slice_after_copy->setChecked(requireProject()->editingOptions().masksMoveBack);

    InfoLabel->setText("");

    actionShow_position_slice_selector->setChecked(requireProject()->displaySettings().showSlicePosition);

    generationPanel->CheckBoxRangeSelectedOnly->setChecked(requireProject()->generationSettings().rangeSelectedOnly);
    generationPanel->CheckBoxRangeHardFill->setChecked(requireProject()->generationSettings().rangeHardFill);
//  BrushSizeY->setValue(BrushY);
//  BrushSizeZ->setValue(BrushZ);
//  Yaw->setValue(yaw);
//  Pitch->setValue(pitch);
//  Roll->setValue(roll);
    SetUpBrushEnabling();

    //qDebug()<<"Done mgui";
}

/**
 *
 * Gives the editing modes, Undo and Redo their icons in the colours of the
 * current theme (see themedActionIcon()).
 *
 **/
void MainWindow::SetThemedActionIcons()
{
    const ThemeMode mode = CustomStyleTheme::currentApplicationMode();
    actionBright->setIcon(themedActionIcon(ActionIcon::Brighten, mode));
    actionSegment->setIcon(themedActionIcon(ActionIcon::Segment, mode));
    actionRecalc->setIcon(themedActionIcon(ActionIcon::Recalc, mode));
    actionCurve->setIcon(themedActionIcon(ActionIcon::Curve, mode));
    actionLock->setIcon(themedActionIcon(ActionIcon::Lock, mode));
    actionMask->setIcon(themedActionIcon(ActionIcon::Mask, mode));
    actionUndo->setIcon(themedActionIcon(ActionIcon::Undo, mode));
    actionRedo->setIcon(themedActionIcon(ActionIcon::Redo, mode));
}

/**
 * @brief MainWindow::changeEvent
 * Catches QEvent::StyleChange (fired by QApplication::setStyle() during a live
 * theme switch): recolours the action icons, and rebuilds all tree widget rows
 * so their inline icon pixmaps reflect the newly active theme. The rows are
 * not rebuilt when no dataset is open, both to avoid operating on uninitialised
 * state and because there is nothing to update.
 */
void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::StyleChange)
    {
        SetThemedActionIcons();
    }
    if (event->type() == QEvent::StyleChange && guiState().active())
    {
        masksPanel->refresh();
        segmentsPanel->refresh();
        outputObjectsPanel->refresh();
    }
    QMainWindow::changeEvent(event);
}

/**
 * @brief MainWindow::SetUpDocks
 * Initializes and configures all dock widgets and the main toolbar.
 * Sets up dock positions, visibility states, and the brush size toolbar control.
 */
void MainWindow::SetUpDocks()
{
    addDockWidget (Qt::LeftDockWidgetArea, dockWidget_Main);
    addDockWidget (Qt::LeftDockWidgetArea, SliceSelector);
    addDockWidget (Qt::RightDockWidgetArea, DockPreview3D);
    addDockWidget (Qt::RightDockWidgetArea, DockInfo);
    addDockWidget (Qt::RightDockWidgetArea, dockWidget_Generate);
    addDockWidget (Qt::RightDockWidgetArea, DockSegmentsSettings);
    addDockWidget (Qt::RightDockWidgetArea, DockMasksSettings);
    addDockWidget (Qt::RightDockWidgetArea, DockCurvesSettings);
    addDockWidget (Qt::RightDockWidgetArea, DockOutputSettings);
    addDockWidget (Qt::RightDockWidgetArea, DockHist);
    addDockWidget (Qt::RightDockWidgetArea, DockGenerateTestData);

    maskFloodFillDock = new QDockWidget(QStringLiteral("Mask Flood Fill (F11)"), this);
    maskFloodFillDock->setObjectName(QStringLiteral("DockMLFloodFill"));
    maskFloodFillDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    maskFloodFillDock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetFloatable
        | QDockWidget::DockWidgetMovable);

    QWidget *maskFloodFillWidget = new QWidget(maskFloodFillDock);
    QFormLayout *maskFloodFillLayout = new QFormLayout(maskFloodFillWidget);

    maskFloodFillSegmentationInfluenceSpinBox = new KeysafeSpinBox(maskFloodFillWidget);
    maskFloodFillSegmentationInfluenceSpinBox->setRange(0, 100);
    maskFloodFillSegmentationInfluenceSpinBox->setSuffix(QStringLiteral("%"));
    maskFloodFillSegmentationInfluenceSpinBox->setValue(60);
    maskFloodFillSegmentationInfluenceSpinBox->setToolTip(
        QStringLiteral("Relative strength of the generated segment data, as against the source image"));
    maskFloodFillLayout->addRow(
        QStringLiteral("Segmentation influence"),
        maskFloodFillSegmentationInfluenceSpinBox);

    maskFloodFillGrabCutIterationsSpinBox = new KeysafeSpinBox(maskFloodFillWidget);
    maskFloodFillGrabCutIterationsSpinBox->setRange(1, 10);
    maskFloodFillGrabCutIterationsSpinBox->setValue(3);
    maskFloodFillGrabCutIterationsSpinBox->setToolTip(
        QStringLiteral("Number of refinement passes used to settle the fill boundary"));
    maskFloodFillLayout->addRow(
        QStringLiteral("Iterations"),
        maskFloodFillGrabCutIterationsSpinBox);

    maskFloodFillFillHolesCheckBox = new QCheckBox(QStringLiteral("Fill enclosed holes"), maskFloodFillWidget);
    maskFloodFillFillHolesCheckBox->setChecked(true);
    maskFloodFillLayout->addRow(maskFloodFillFillHolesCheckBox);

    maskFloodFillDock->setWidget(maskFloodFillWidget);
    addDockWidget(Qt::RightDockWidgetArea, maskFloodFillDock);

    maskFloodFillDockAction = maskFloodFillDock->toggleViewAction();
    maskFloodFillDockAction->setText(QStringLiteral("Mask Flood Fill"));
    maskFloodFillDockAction->setShortcut(QKeySequence(Qt::Key_F11));
    menuWindow->addAction(maskFloodFillDockAction);

    maskFloodFillAllClicksAction = new QAction(
        QStringLiteral("All mask clicks are flood fills"),
        this);
    maskFloodFillAllClicksAction->setCheckable(true);
    maskFloodFillAllClicksAction->setChecked(false);
    menuMasks->addSeparator();
    menuMasks->addAction(maskFloodFillAllClicksAction);

    // Undo History: below the main toolbox and slice selector, as wide as they are
    m_undoHistoryDock = new QDockWidget(QStringLiteral("Undo History"), this);
    m_undoHistoryDock->setObjectName(QStringLiteral("DockUndoHistory")); // restoreState() finds it by name
    m_undoHistoryDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_undoHistoryDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable);
    m_undoHistoryDock->setMinimumWidth(dockWidget_Main->minimumWidth());
    m_undoHistoryDock->setMaximumWidth(dockWidget_Main->maximumWidth());
    m_undoHistoryPanel = new UndoHistoryPanel(this, m_undoHistoryDock);
    m_undoHistoryDock->setWidget(m_undoHistoryPanel);
    addDockWidget(Qt::LeftDockWidgetArea, m_undoHistoryDock);
    QAction *undoHistoryAction = m_undoHistoryDock->toggleViewAction();
    undoHistoryAction->setText(QStringLiteral("Undo History"));
    const QList<QAction *> windowActions = menuWindow->actions();
    const int sliceSelectorIndex = windowActions.indexOf(actionSlice_Selector);
    menuWindow->insertAction(sliceSelectorIndex >= 0 && sliceSelectorIndex + 1 < windowActions.count() ? windowActions[sliceSelectorIndex + 1] : nullptr,
                             undoHistoryAction);

    tabifyDockWidget(dockWidget_Main, SliceSelector);
    splitDockWidget(dockWidget_Main, m_undoHistoryDock, Qt::Vertical);

    dockWidget_Main->setVisible(true);
    SliceSelector->setVisible(false);
    DockMasksSettings->setVisible(true);
    DockCurvesSettings->setVisible(false);
    DockSegmentsSettings->setVisible(false);
    DockOutputSettings->setVisible(false);
    DockHist->setVisible(false);
    DockInfo->setVisible(false);
    dockWidget_Generate->setVisible(true);
    DockGenerateTestData->setVisible(false);
    maskFloodFillDock->setVisible(false);
    m_undoHistoryDock->setVisible(true);

    SliceSelector->setFloating(false);
    DockMasksSettings->setFloating(false);
    DockCurvesSettings->setFloating(false);
    DockOutputSettings->setFloating(false);
    DockSegmentsSettings->setFloating(false);
    DockInfo->setFloating(false);
    DockHist->setFloating(false);
    DockPreview3D->setVisible(true);
    DockPreview3D->setFloating(false);
    dockWidget_Generate->setFloating(false);
    DockGenerateTestData->setFloating(false);
    maskFloodFillDock->setFloating(false);

    guiState().setHistogram(new HistogramView);
    DockHist->setWidget(guiState().histogram());

    GenerateTestData *generateTestDataWidget = new GenerateTestData;
    DockGenerateTestData->setWidget(generateTestDataWidget);

    //sort out toolbar too
    toolBar->addSeparator();
    QLabel *l1 = new QLabel(" Brush Size:");
    l1->setMargin(5);
    toolBar->addWidget(l1);

    BrushSize = new KeysafeSpinBox;
    BrushSize->setKeyboardTracking(true);
    BrushSize->setMinimum(1);
    BrushSize->setMaximum(2000);
    BrushSize->setValue(1);
    toolBar->addWidget(BrushSize);

    // A panel closed with its close button unticks its Window menu item (the flood fill panel's item is its toggleViewAction)
    m_panelMenuActions = {
        {dockWidget_Main, actionMain_Toolbox},
        {SliceSelector, actionSlice_Selector},
        {dockWidget_Generate, actionGeneration},
        {DockMasksSettings, actionMasks},
        {DockSegmentsSettings, actionSegments},
        {DockCurvesSettings, actionCurves},
        {DockOutputSettings, actionOutput},
        {DockHist, actionHistorgram},
        {DockInfo, actionInfo},
        {DockPreview3D, action3DPreview},
        {DockGenerateTestData, actionGenerateTestData},
    };
    for (auto panel = m_panelMenuActions.cbegin(); panel != m_panelMenuActions.cend(); ++panel)
    {
        panel.key()->installEventFilter(this);
    }

    // Every panel but the 3D preview scrolls rather than squashing its controls
    const QList<QDockWidget *> docks = findChildren<QDockWidget *>();
    for (QDockWidget *dock : docks)
    {
        if (dock != DockPreview3D)
        {
            MakeDockScrollable(dock);
        }
    }
}

/**
 *
 * A panel's close button sends it a Close event (hiding it in code, tabbing
 * it or restoring a layout does not). Its Window menu item is then unticked
 * by triggering it, so the menu's own handler hides the panel and records it
 * as hidden in the project. With no project open the menu items are
 * disabled and only the tick is cleared.
 *
 **/
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Close)
    {
        QAction *menuAction = m_panelMenuActions.value(qobject_cast<QDockWidget *>(watched));
        if (menuAction && menuAction->isChecked())
        {
            if (menuAction->isEnabled())
            {
                menuAction->trigger();
            }
            else
            {
                menuAction->setChecked(false);
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

/**
 *
 * Puts a panel's contents in a scroll area and lets the panel shrink to its
 * title bar and PANEL_MINIMUM_HEIGHT. Qt fits every open panel of a side into the window
 * at its minimum height, and a panel's minimum (set in the form) could be
 * below what its controls need, so a crowded side squashed spin boxes and
 * buttons until they could not be read, and many open panels made the window
 * taller than the screen. Now the contents keep their own minimum size and
 * a short panel shows a scroll bar (vertical only: see PanelScrollArea). The
 * 3D preview is not wrapped: its view resizes to fit instead.
 *
 **/
void MainWindow::MakeDockScrollable(QDockWidget *dock)
{
    QWidget *contents = dock->widget();
    if (!contents || qobject_cast<PanelScrollArea *>(contents))
    {
        return;
    }
    PanelScrollArea *scrollArea = new PanelScrollArea(dock);
    scrollArea->setObjectName(dock->objectName() + QStringLiteral("ScrollArea"));
    dock->setWidget(scrollArea);
    // The contents' minimum height in the form can be less than their controls need; with none set,
    // the scroll area keeps them at the height their layout asks for
    contents->setMinimumHeight(0);
    if (dock->minimumWidth() == dock->maximumWidth())
    {
        // A panel with a fixed width in the form is at least that wide, its contents beside the vertical scroll bar
        scrollArea->ensurePolished(); // the style sheet's border sets frameWidth()
        const int besideContents = scrollArea->verticalScrollBar()->sizeHint().width() + 2 * scrollArea->frameWidth();
        // or wider if its controls need it: the theme's larger font on screens wider than 1920 px made spin boxes clip
        const int needed = contents->minimumSizeHint().width() + besideContents;
        dock->setMinimumWidth(qMax(dock->minimumWidth(), needed));
        const int roomForContents = dock->minimumWidth() - besideContents;
        contents->setMinimumWidth(qMin(contents->minimumWidth(), roomForContents));
        // but never capped: the panels of a side share its width (the widest panel's, or as the user drags it),
        // and each panel and its contents fill it rather than leaving a gap beside them
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        contents->setMaximumWidth(QWIDGETSIZE_MAX);
        QSizePolicy policy = contents->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::Preferred);
        contents->setSizePolicy(policy);
    }
    else
    {
        // Otherwise the panel is as wide as the scroll area needs (contents plus scroll bar), not the form's minimum
        dock->setMinimumWidth(0);
    }
    scrollArea->setWidget(contents);
    contents->show();
    // The panel itself may be smaller than in the form; its title bar is added to this
    scrollArea->setMinimumHeight(PANEL_MINIMUM_HEIGHT);
    dock->setMinimumHeight(0);
}

/**
 * @brief MainWindow::on_actionRefresh_triggered
 * Slot called when the refresh action is triggered. Redraws the current image view.
 */
void MainWindow::on_actionRefresh_triggered()
{
    ShowImage(graphicsView);
}

/**
 * @brief MainWindow::on_actionManual_triggered
 * Slot called when the manual/help action is triggered.
 * Opens the Read the Docs documentation page in the default web browser.
 */
void MainWindow::on_actionManual_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(READTHEDOCS)));
}

/**
 * @brief MainWindow::on_actionBugIssueFeatureRequest_triggered
 * Slot called when the bug/issue/feature request action is triggered.
 * Opens the GitHub issues page for the SPIERS repository in the default web browser.
 */
void MainWindow::on_actionBugIssueFeatureRequest_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(GITURL) + QString(GITREPOSITORY) + QString(GITISSUE)));
}

/**
 * @brief MainWindow::on_actionCode_on_GitHub_triggered
 * Slot called when the GitHub code action is triggered.
 * Opens the SPIERS repository main page in the default web browser.
 */
void MainWindow::on_actionCode_on_GitHub_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(GITURL) + QString(GITREPOSITORY)));
}
