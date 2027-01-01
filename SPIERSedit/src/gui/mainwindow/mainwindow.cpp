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
#include "gui/mainwindow/livelink.h"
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
#include <QLabel>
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
    // Made first, as it was before the window existed (main() runs MLInterface::testML() beforehand)
    if (MLInterface::enabled)
    {
        m_mlInterface = std::make_unique<MLInterface>();
    }
    bh = new BeamHardening();
    dontRedoZoom = false;
    g_mainWindow = this;
    m_projectManager = new ProjectManager(this);  // Owns the project data
    // An empty Project (no files) until the first New, Open or Import, each of
    // which replaces it with a fresh one (see replaceWithFreshProject()).
    m_projectManager->newProject(QStringList());
    if (m_mlInterface) m_mlInterface->setProject(requireProject());
    loadAppSettings();
    // A file that cannot be read: the user chooses to retry, or to go on without it
    setReadFailureHandler([this](const QString &message)
    {
        return showReadFailure(message);
    });
    // A cache file that cannot be used is computed again; the user is told
    setCacheFailureHandler([this](const QString &message)
    {
        showCacheFailure(message);
    });
    // A file that cannot be written: the user chooses to retry now, later, or give it up
    setWriteFailureHandler([this](const QString &message, bool canRetryLater)
    {
        return showWriteFailure(message, canRetryLater);
    });
    // A program bug is reported to the user, who chooses whether to carry on
    setProgramErrorHandler([this](const QString &message)
    {
        showProgramError(message);
    });
    // Machine-learning work shows its progress in the ML dialog
    MLProgress::setListener(MLUpdateBlockingDialog::progressListener());
    // Generation inside a command records the other slices it changes for the command's undo step
    setGenerationRecorderFactory(&makeGenerationUndoRecorder);
    // Saving the .spe takes what only the window holds into the project first
    setSettingsWriteHandler([this]()
    {
        captureSettingsForSaving();
    });
    // The ML code's features are saved; the project keeps the list read from the file
    if (m_mlInterface)
    {
        setMlFeaturesForSaving([this]()
        {
            return m_mlInterface->dumpFeaturesToByteArray();
        });
    }
    setupUi(this);
    m_healthChecksLabel = new QLabel(dockWidgetContents9);
    m_healthChecksLabel->setObjectName(QStringLiteral("healthChecksLabel"));
    m_healthChecksLabel->setWordWrap(true);
    verticalLayout3->insertWidget(1, m_healthChecksLabel);
    m_liveLink = new LiveLink(this);
    mainToolboxPanel->setMainWindow(this);
    masksPanel->setMainWindow(this);
    segmentsPanel->setMainWindow(this);
    curvesPanel->setMainWindow(this);
    outputObjectsPanel->setMainWindow(this);
    outputSettingsPanel->setMainWindow(this);
    generationPanel->setMainWindow(this);
    if (m_mlInterface)
    {
        // The Generation panel shows the ML model: its feature table, status line and the slice it generates
        m_mlInterface->setListener(generationPanel);
    }
    // The radial correction starts from its controls' values (the project's defaults); showRadialSettings() keeps it in step
    bh->setParams(generationPanel->centreX->value(), generationPanel->centreY->value(), generationPanel->hardeningRadiusSpinBox->value(), generationPanel->adjustRadialSpinBox->value());
    // Every dialog, message box and progress box takes its title bar icon from the application
    qApp->setWindowIcon(windowIcon());
    setStatusBar(nullptr);
    guiState().setCurrentOpenFileName("");

    showMaximized();

    setUpDocks();

    // Disable window menu items by default (no project loaded yet)
    setWindowMenuState(false);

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
    actionMainToolbox->setShortcuts(shortcuts);
    connect(actionMainToolbox, &QAction::triggered, this, &MainWindow::toggleMainToolboxDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F2));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_2));
    actionSliceSelector->setShortcuts(shortcuts);
    connect(actionSliceSelector, &QAction::triggered, this, &MainWindow::toggleSliceSelectorDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F3));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_3));
    actionGeneration->setShortcuts(shortcuts);
    connect(actionGeneration, &QAction::triggered, this, &MainWindow::toggleGenerateDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F4));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_4));
    actionMasks->setShortcuts(shortcuts);
    connect(actionMasks, &QAction::triggered, this, &MainWindow::toggleMasksDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F5));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_5));
    actionSegments->setShortcuts(shortcuts);
    connect(actionSegments, &QAction::triggered, this, &MainWindow::toggleSegmentsDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F6));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_6));
    actionCurves->setShortcuts(shortcuts);
    connect(actionCurves, &QAction::triggered, this, &MainWindow::toggleCurvesDock);

    shortcuts.clear();
    shortcuts.append(QKeySequence(Qt::Key_F7));
    shortcuts.append(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_7));
    actionOutput->setShortcuts(shortcuts);
    connect(actionOutput, &QAction::triggered, this, &MainWindow::toggleOutputDock);

    connect(actionGenerateTestData, &QAction::triggered, this, &MainWindow::toggleGenerateTestDataDock);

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
    actionViewInSPIERSview->setShortcuts(shortcuts);

    connect(actionImport, &QAction::triggered, this, &MainWindow::fileImport);
    connect(actionExit, &QAction::triggered, qApp, &QCoreApplication::quit);
    connect(actionToggleSource, &QAction::triggered, this, &MainWindow::transToggled);
    connect(actionSquare, &QAction::triggered, this, &MainWindow::squareToggled);
    connect(actionThreshold, &QAction::triggered, this, &MainWindow::thresholdFlag);
    connect(actionShowMasks, &QAction::triggered, this, &MainWindow::setMasksFlag);
    connect(actionShowSegs, &QAction::triggered, this, &MainWindow::setSegsFlag);
    connect(actionSaveSettings, &QAction::triggered, this, &MainWindow::saveSettings);
    connect(actionSaveAs, &QAction::triggered, this, &MainWindow::saveAs);
    connect(actionOpen, &QAction::triggered, this, &MainWindow::fileOpen);
    connect(actionNew, &QAction::triggered, this, &MainWindow::fileNew);
    connect(actionUndo, &QAction::triggered, this, &MainWindow::undo);
    connect(actionRedo, &QAction::triggered, this, &MainWindow::redo);

    //connect other stuff
    connect(zoomSlider, &QSlider::valueChanged, this, &MainWindow::zoomSliderChanged);
    connect(sliderPos, &QSlider::valueChanged, this, &MainWindow::moveImage);
    connect(brushSize, &QSpinBox::valueChanged, this, &MainWindow::brushChanged);

    connect(generationPanel->boostSpinBox, &QSpinBox::valueChanged, this, &MainWindow::boostSpinBoxChanged);
    connect(generationPanel->boostRadiusSpinBox, &QSpinBox::valueChanged, this, &MainWindow::boostRadiusSpinBoxChanged);
    connect(generationPanel->boostAdjustSpinBox, &QSpinBox::valueChanged, this, &MainWindow::boostAdjustSpinBoxChanged);


    QActionGroup *myActionGroup = new QActionGroup(this);
    // These actions were created via qt designer
    myActionGroup->addAction(actionBright);
    myActionGroup->addAction(actionLock);
    myActionGroup->addAction(actionCurve);
    myActionGroup->addAction(actionMask);
    myActionGroup->addAction(actionSegment);
    myActionGroup->addAction(actionRecalc);

    connect(myActionGroup, &QActionGroup::triggered, this, &MainWindow::modeChanged);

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

    connect(shortcutq, &QAction::triggered, this, &MainWindow::q_pressed);
    connect(shortcuta, &QAction::triggered, this, &MainWindow::a_pressed);
    connect(shortcutright, &QAction::triggered, this, &MainWindow::right_pressed);
    connect(shortcutleft, &QAction::triggered, this, &MainWindow::left_pressed);
    connect(shortcutright2, &QAction::triggered, this, &MainWindow::right_pressed);
    connect(shortcutleft2, &QAction::triggered, this, &MainWindow::left_pressed);
    connect(shortcutspace, &QAction::triggered, this, &MainWindow::transToggled);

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
    // corrupt the flag before setUpGUIFromSettings() can apply the saved value).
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


    connect(action1X1, &QAction::triggered, this, &MainWindow::preset1);
    connect(action2X2, &QAction::triggered, this, &MainWindow::preset2);
    connect(action3X3, &QAction::triggered, this, &MainWindow::preset3);
    connect(action4X4, &QAction::triggered, this, &MainWindow::preset4);
    connect(action5X5, &QAction::triggered, this, &MainWindow::preset5);
    connect(action8X8, &QAction::triggered, this, &MainWindow::preset6);
    connect(action15X15, &QAction::triggered, this, &MainWindow::preset7);
    connect(action30X30, &QAction::triggered, this, &MainWindow::preset8);
    connect(action50X50, &QAction::triggered, this, &MainWindow::preset9);
    connect(action200X200, &QAction::triggered, this, &MainWindow::preset0);
    connect(actionMore, &QAction::triggered, this, &MainWindow::openMore);

    QTimer *timer = new QTimer(this); //Set up timer to do the screenupdates
    connect(timer, &QTimer::timeout, this, &MainWindow::screenUpdate);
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
    connect(timer2, &QTimer::timeout, this, &MainWindow::undoTimer);
    timer2->start(appSettings().undoTimerSeconds() * 1000);

    //and the autosave timer
    QTimer *timer3 = new QTimer(this); //Set up timer to do the screenupdates
    connect(timer3, &QTimer::timeout, this, &MainWindow::autosave);
    timer3->start(appSettings().autoSaveMinutes() * 1000 * 60); //convert mins to ms

    buildRecentFiles();  //do the menus
    initStates();

    setThemedActionIcons();




    //now set up the range graphics scene
    RangeHistogramView *n = new RangeHistogramView;
    rangeGraphicsView = (QGraphicsView *) n;
    generationPanel->verticalLayoutRange->addWidget(rangeGraphicsView);
    guiState().setRangeScene(new RangeHistogramScene);
    QGraphicsRectItem *rect = new QGraphicsRectItem(0, 0, 255, 255);
    rect->setPen(Qt::NoPen);
    QLinearGradient g(0, 0, 255, 0);
    g.setColorAt(0, Qt::black);
    g.setColorAt(1, Qt::white);
    rect->setBrush(QBrush(g));
    guiState().rangeScene()->addItem(rect);
    rangeGraphicsView->setScene(guiState().rangeScene());
    guiState().rangeScene()->refresh();
    rangeGraphicsView->fitInView(0, 0, 255, 255);

    // Makes sure you can see tab labels when docked with decent size font
    g_mainWindow->setTabPosition(Qt::LeftDockWidgetArea, QTabWidget::West);
    g_mainWindow->setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - No files loaded");

    guiState().setTimersPaused(false);

    //Disable copy segments
    actionCopySegmentFromPreviousSlice->setVisible(false);
    actionCopySegmentFromNextSlice->setVisible(false);

    //Install event handler at application level - this catches all wheel events and
    //sends them to the graphics view
    qApp->installEventFilter(graphicsView);

    exportingImages = false;
    guiState().listDoubleClickTimer().start();

    centerIcon = new BeamHardeningCenterIcon();

    // The panels that work on a project wait for one: start() enables them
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
    const ProjectPtr project = requireProject();
    if (guiState().timersPaused()) return;
    if (guiState().active())
    {
        writeProjectFile(*project);
    }
}

void MainWindow::screenUpdate()
{
    if (guiState().timersPaused()) return;
    if (guiState().active())
    {
        if (guiState().mouseMoved()) guiState().brush().draw(guiState().lastMouseX(), guiState().lastMouseY());
        if (guiState().redrawNeeded()) showImage(graphicsView);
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
                showMessageBox("File " + launchFile + " does not exist");
                guiState().setLaunchFile(""); //once only: this runs on every screen update tick
                return;
            }
            if (!checkSettingsFile(launchFile))
            {
                guiState().setLaunchFile("");
                return;
            }
            guiState().setLaunchFile(""); //the check below shows dialogs, and this runs on every tick
            DatasetFix datasetFix;
            if (!checkDatasetBeforeOpening(launchFile, datasetFix)) return; //stopped: open nothing
            launchFile.replace("\\", "/");
            guiState().setLaunchFile(launchFile);
            replaceWithFreshProject();
            const ProjectPtr project = requireProject(); //the fresh project: take it only now
            project->setFullSettingsFileName(launchFile);
            readProjectFile(*project);
            applyDatasetFixWhileOpening(datasetFix); //before any slice is loaded

            setUpGUIFromSettings();
            addRecentFile(*project, launchFile);

            start();
            saveDatasetCheckAfterOpening(datasetFix);

            guiState().setCurrentOpenFileName(launchFile);
            guiState().setLaunchFile("");
        }
    }
}

MLInterface *MainWindow::mlInterface() const
{
    return m_mlInterface.get();
}

void MainWindow::showProgramError(const QString &message)
{
    const ProjectPtr project = requireProject();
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
        saveProject();
        project->sliceWriter().flush();
    }
    if (box.clickedButton() == saveAndQuit || box.clickedButton() == quitWithoutSaving)
    {
        exit(EXIT_FAILURE); // as a fatal error always has: a failure code for whoever started the program
    }
}

WriteFailureChoice MainWindow::showWriteFailure(const QString &message, bool canRetryLater)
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

ReadFailureChoice MainWindow::showReadFailure(const QString &message)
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

void MainWindow::showCacheFailure(const QString &message)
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

void MainWindow::resolveHeldWrites()
{
    const ProjectPtr project = requireProject();
    SliceWriter &writer = project->sliceWriter();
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
    const ProjectPtr project = requireProject();
    if (guiState().active()) writeProjectFile(*project);
    delete m_liveLink; //its timer and thread stop before the project goes
    m_liveLink = nullptr;
    saveAppSettings();
    saveChangedSliceData(*project, project->currentFile());
    resolveHeldWrites();

    //The project deletes its segments, masks, curves and output objects
    project->undoHistory().clear();

    return;
}

void MainWindow::initStates()
//set up window/menu states in accord with default show/hide status.
{
    actionMainToolbox->setChecked(true);
    actionGeneration->setChecked(true);
    //Do other inits
}

void MainWindow::toggleMainToolboxDock()
{
    const ProjectPtr project = requireProject();
    if (actionMainToolbox->isChecked()) // show the toolbox
        dockWidget_Main->setVisible(true);
    else                                // hide it
        dockWidget_Main->setVisible(false);

    const bool show = actionMainToolbox->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showToolbox = show;
    });
}

void MainWindow::toggleMasksDock()
{
    const ProjectPtr project = requireProject();
    if (actionMasks->isChecked()) // show the toolbox
        DockMasksSettings->setVisible(true);
    else                                // hide it
        DockMasksSettings->setVisible(false);

    const bool show = actionMasks->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showMasks = show;
    });

}

void MainWindow::toggleSliceSelectorDock()
{
    const ProjectPtr project = requireProject();
    if (actionSliceSelector->isChecked()) // show the toolbox
        SliceSelector->setVisible(true);
    else                                // hide it
        SliceSelector->setVisible(false);

    const bool show = actionSliceSelector->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showSliceSelector = show;
    });
}

void MainWindow::toggleSegmentsDock()
{
    const ProjectPtr project = requireProject();
    if (actionSegments->isChecked()) // show the toolbox
        DockSegmentsSettings->setVisible(true);
    else                                // hide it
        DockSegmentsSettings->setVisible(false);

    const bool show = actionSegments->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showSegments = show;
    });
}

void MainWindow::toggleOutputDock()
{
    const ProjectPtr project = requireProject();
    if (actionOutput->isChecked()) // show the toolbox
        DockOutputSettings->setVisible(true);
    else                                // hide it
        DockOutputSettings->setVisible(false);
    const bool show = actionOutput->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showOutput = show;
    });
}

void MainWindow::toggleCurvesDock()
{
    const ProjectPtr project = requireProject();
    if (actionCurves->isChecked()) // show the toolbox
        DockCurvesSettings->setVisible(true);
    else                                // hide it
        DockCurvesSettings->setVisible(false);

    const bool show = actionCurves->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showCurves = show;
    });
}

void MainWindow::toggleGenerateDock()
{
    const ProjectPtr project = requireProject();
    if (actionGeneration->isChecked()) // show the toolbox
        dockWidget_Generate->setVisible(true);
    else                                // hide it
        dockWidget_Generate->setVisible(false);
    const bool show = actionGeneration->isChecked();
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showGeneration = show;
    });
}

void MainWindow::toggleGenerateTestDataDock()
{
    if (actionGenerateTestData->isChecked()) // show the dock
        DockGenerateTestData->setVisible(true);
    else                                     // hide it
        DockGenerateTestData->setVisible(false);
}

void MainWindow::setWindowMenuState(bool enabled)
{
    // Enable/disable all window menu items except actionGenerateTestData
    actionMainToolbox->setEnabled(enabled);
    actionSliceSelector->setEnabled(enabled);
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
    SettingsDialog dialog;
    dialog.exec();
    buildRecentFiles();
    previewWidget3D->applyBuildPriority();
}

void MainWindow::on_actionHistorgram_triggered(bool checked)
{
    const ProjectPtr project = requireProject();
    if (checked) // show the toolbox
        DockHist->setVisible(true);
    else                                // hide it
        DockHist->setVisible(false);

    const bool show = checked;
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showHistogram = show;
    });
}

void MainWindow::on_actionHistogramShowsSelected_triggered(bool checked)
{
    const ProjectPtr project = requireProject();
    const bool show = checked;
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.histogramSelectedOnly = show;
    });
    showImage(graphicsView);
}

void MainWindow::on_actionInfo_triggered(bool checked)
{
    const ProjectPtr project = requireProject();
    if (checked) // show the toolbox
        DockInfo->setVisible(true);
    else                                // hide it
        DockInfo->setVisible(false);

    const bool show = checked;
    project->updatePanelSettings([show](ProjectPanelSettings &panels)
    {
        panels.showInfo = show;
    });
}

void MainWindow::on_actionAbout_triggered()
{
    AboutDialog d;
    d.exec();
}

/**
 * @brief MainWindow::on_actionCheckForUpdates_triggered
 */
void MainWindow::on_actionCheckForUpdates_triggered()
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
    actionCheckForUpdates->setEnabled(online);
}

void MainWindow::on_actionTEST_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<OutputObject *> outputObjects = project->outputObjects();

    foreach (OutputObject *o, outputObjects)
    {
        o->componentSegments.append(1);
    }
    outputObjectsPanel->refresh();
}

/**
 *
 * Copies what only the window holds into the project, for writeProjectFile():
 * the notes, the window layout and the ML settings.
 *
 **/
void MainWindow::captureSettingsForSaving()
{
    const ProjectPtr project = requireProject();
    project->setNotes(plainTextEdit->toPlainText());
    project->setWindowLayout(saveState(SPEFILEVERSION));
    ProjectMLSettings mlSettings;
    mlSettings.incrementalSampling = actionIncrementalSampling->isChecked();
    mlSettings.samplePercent = generationPanel->spinBoxMLSampling->value();
    mlSettings.treeDepth = generationPanel->spinBoxMLDepth->value();
    mlSettings.treeCount = generationPanel->spinBoxMLTrees->value();
    mlSettings.minSampleCount = generationPanel->spinBoxMinSampleCount->value();
    project->setMlSettings(mlSettings);
}

/**
 *
 * Shows the window layout and the ML settings read from the .spe; a new
 * project has none, and the window keeps what it shows.
 *
 **/
void MainWindow::showSavedLayoutAndMLSettings()
{
    const ProjectPtr project = requireProject();
    const QByteArray layout = project->windowLayout();
    if (!layout.isEmpty())
    {
        restoreState(layout, SPEFILEVERSION);
    }
    // Setting a box runs its slot, which passes the value to the ML code
    const ProjectMLSettings mlSettings = project->mlSettings();
    if (mlSettings.incrementalSampling)
    {
        actionIncrementalSampling->setChecked(*mlSettings.incrementalSampling);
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

void MainWindow::setUpGUIFromSettings()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    // The curve selected in the .spe. Rebuilding the curve list below starts
    // with no row selected and records that, so keep the saved value to select
    // its row afterwards.
    const int savedCurve = project->selectedCurve();
    showSavedLayoutAndMLSettings(); // before the panels are shown or hidden, as when readProjectFile(*project) restored it
    clearSliceCache(*project); //make sure cache is empty
    bool t = guiState().active();
    guiState().setActive(false); //turn off updates while I do this

    plainTextEdit->setPlainText(project->notes());
    //set up stretches
    project->updateSlices([](ProjectSlices &slices)
    {
        if (slices.fullStretches.count() != slices.fullFiles.count())
        {
            slices.fullStretches.clear();
            for (int i = 0; i < slices.fullFiles.count(); i++)
                slices.fullStretches.append(i + 1);
        }
    });

    //do similar for stretches
    project->updateSlices([](ProjectSlices &slices)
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

    sliderPos->setMaximum(slices.fileCount);
    posSpinBox->setMaximum(slices.fileCount);
    sliderPos->setMinimum(1);
    posSpinBox->setMinimum(1);
    sliderPos->setValue(project->currentFile() + 1);
    posSpinBox->setValue(project->currentFile() + 1);

    //work out slider etc settings from currentzoom

    dontRedoZoom = true; //avoid cascades on updating controls
    const double zoom = project->displaySettings().zoom;
    double t2 = log10(zoom * 100);
    int slider = static_cast<int>((t2 - 1.0) * 500.00);
    zoomSpinBox->setValue(static_cast<int>(zoom * 100));
    zoomSlider->setValue(slider);
    dontRedoZoom = false;

    // Setting a control can change the settings (its slot), so each value is read just before
    mainToolboxPanel->minSlider->setValue(project->displaySettings().contrastMin);
    mainToolboxPanel->maxSlider->setValue(project->displaySettings().contrastMax);

    if (timer2) timer2->start(appSettings().undoTimerSeconds() * 1000);

    //Set from mode
    //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
    if (project->currentMode() == EditMode::Brighten) actionBright->setChecked(true);
    if (project->currentMode() == EditMode::Mask) actionMask->setChecked(true);
    if (project->currentMode() == EditMode::Curve) actionCurve->setChecked(true);
    if (project->currentMode() == EditMode::Lock) actionLock->setChecked(true);
    if (project->currentMode() == EditMode::Segment) actionSegment->setChecked(true);
    if (project->currentMode() == EditMode::Recalc) actionRecalc->setChecked(true);


    brushSize->setValue(project->brushSettings().size);

    mainToolboxPanel->spinUp->setValue(project->brushSettings().brightenUp);
    mainToolboxPanel->spinDown->setValue(project->brushSettings().brightenDown);
    mainToolboxPanel->spinSoft->setValue(project->brushSettings().brightenSoft);

    generationPanel->boostRadiusSpinBox->setValue(project->generationSettings().lceRadius);
    generationPanel->boostSpinBox->setValue(project->generationSettings().lceBoost);
    generationPanel->boostAdjustSpinBox->setValue(project->generationSettings().lceAdjust);
    mainToolboxPanel->transSlider->setValue(project->displaySettings().transparency);

    actionThreshold->setChecked(project->displaySettings().showThreshold);
    actionShowMasks->setChecked(project->displaySettings().showMasks);
    actionShowSegs->setChecked(project->displaySettings().showSegments);
    actionSquare->setChecked(project->brushSettings().square);

    actionHiddenMasksLockedForGeneration->setChecked(project->generationSettings().hiddenMasksLocked);
    actionSegmentBrushAppliesMasks->setChecked(project->brushSettings().segmentAppliesMasks);
    actionSegmentBrushAppliesLocks->setChecked(project->brushSettings().segmentAppliesLocks);

    actionSquare->setChecked(project->brushSettings().square);
    actionCurveMarkersAsCrosses->setChecked(project->editingOptions().curveMarkersAsCrosses);
    actionLockCurveShape->setChecked(project->editingOptions().curveShapeLocked);
    action3DBrush->setChecked(project->brushSettings().threeD);
    mainToolboxPanel->refreshMaskBoxes();
    mainToolboxPanel->refreshSegmentBoxes();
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
    setGradientDensity(project->generationSettings().gradientDensity);
    setGradientMaxDist(project->generationSettings().gradientMaxDist);
    setGradientMaxDistValue(project->generationSettings().gradientMaxDistValue);
    setGradientMinDist(project->generationSettings().gradientMinDist);
    setGradientMinDistValue(project->generationSettings().gradientMinDistValue);
    generationPanel->chkGradientsPreview->setChecked(guiState().gradientPreview());
    showRadialSettings(); //likewise the radial correction's

    //Enable Everything
    actionSaveSettings->setEnabled(true);
    actionChangeDownsampling->setEnabled(true);
    actionCheckDatasetFiles->setEnabled(true);
    actionSaveAs->setEnabled(true);
    actionOutputAndRender->setEnabled(true);
    menuMode->setEnabled(true);
    menuSliceSpacing->setEnabled(true);
    menuOutput->setEnabled(true);
    menuUndo->setEnabled(true);
    menuBrush->setEnabled(true);
    menuMasks->setEnabled(true);
    menuSegments->setEnabled(true);
    menuCurves->setEnabled(true);
    menuWindow->setEnabled(true);
    setWindowMenuState(true);  // Enable window menu items when project is opened
    showHealthChecks();
    dockWidget_Main->setEnabled(true);
    dockWidget_Generate->setEnabled(true);
    SliceSelector->setEnabled(true);
    DockMasksSettings->setEnabled(true);
    DockCurvesSettings->setEnabled(true);
    DockOutputSettings->setEnabled(true);
    DockSegmentsSettings->setEnabled(true);
    menuML->setEnabled(true);

    SliceSelector->setVisible(project->panelSettings().showSliceSelector);
    actionSliceSelector->setChecked(project->panelSettings().showSliceSelector);
    DockMasksSettings->setVisible(project->panelSettings().showMasks);
    actionMasks->setChecked(project->panelSettings().showMasks);
    DockCurvesSettings->setVisible(project->panelSettings().showCurves);
    actionCurves->setChecked(project->panelSettings().showCurves);
    DockSegmentsSettings->setVisible(project->panelSettings().showSegments);
    actionSegments->setChecked(project->panelSettings().showSegments);
    dockWidget_Generate->setVisible(project->panelSettings().showGeneration);
    actionGeneration->setChecked(project->panelSettings().showGeneration);
    DockOutputSettings->setVisible(project->panelSettings().showOutput);
    actionOutput->setChecked(project->panelSettings().showOutput);
    dockWidget_Main->setVisible(project->panelSettings().showToolbox);
    actionMainToolbox->setChecked(project->panelSettings().showToolbox);
    DockHist->setVisible(project->panelSettings().showHistogram);
    actionHistorgram->setChecked(project->panelSettings().showHistogram);
    DockInfo->setVisible(project->panelSettings().showInfo);
    actionInfo->setChecked(project->panelSettings().showInfo);
    DockPreview3D->setVisible(project->panelSettings().show3DPreview);
    action3DPreview->setChecked(project->panelSettings().show3DPreview);
    actionHistogramShowsSelected->setChecked(project->panelSettings().histogramSelectedOnly);

    //Do the generation stuff
    setUpGenerationToolbox(project->currentSegment());

    sliderPos->setEnabled(true);
    posSpinBox->setEnabled(true);
    toolBar->setEnabled(true);


    sliceSelectorList->clear();
    //Now populate the slice list
    for (int i = 0; i < slices.files.count(); i++)
    {

        QString fname = textForSliceSelectorBox(i);

        QListWidgetItem *item = new QListWidgetItem;

        QFont f;
        item->setText(fname);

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

        sliceSelectorList->addItem(item);


    }

    sliceSelectorList->item(project->currentFile())->setSelected(true);

    //set the selected curve (if there is one)
    if (savedCurve >= 0 && savedCurve < curves.count() && curvesPanel->item(savedCurve) != nullptr)
    {
        // Selecting the row records the selection (on_curvesTreeWidget_itemSelectionChanged)
        curvesPanel->curvesTreeWidget->clearSelection();
        curvesPanel->item(savedCurve)->setSelected(true);
    }

    guiState().setActive(t);
    //work out cwidth and cheight and fwidth, fheight
    QImage f(slices.files[0]);
    const int sourceWidth = f.width();
    const int sourceHeight = f.height();

    project->updateGeometry([sourceWidth, sourceHeight](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.fwidth = sourceWidth / geometry.colMonoScale;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
        geometry.fheight = sourceHeight / geometry.colMonoScale;
    });

    project->updateGeometry([sourceWidth](ProjectGeometry &geometry)
    {
        geometry.cwidth4 = geometry.greyImage ? ProjectGeometry::paddedWidth(sourceWidth) : sourceWidth;
    });

    actionMaskAdvanceSliceAfterCopyOperation->setChecked(project->editingOptions().masksMoveForward);
    actionMaskGoBackOneSliceAfterCopy->setChecked(project->editingOptions().masksMoveBack);

    infoLabel->setText("");

    actionShowPositionSliceSelector->setChecked(project->displaySettings().showSlicePosition);

    generationPanel->checkBoxRangeSelectedOnly->setChecked(project->generationSettings().rangeSelectedOnly);
    generationPanel->checkBoxRangeHardFill->setChecked(project->generationSettings().rangeHardFill);
    setUpBrushEnabling();

}

/**
 *
 * Gives the editing modes, Undo and Redo their icons in the colours of the
 * current theme (see themedActionIcon()).
 *
 **/
void MainWindow::setThemedActionIcons()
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
        setThemedActionIcons();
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
 * @brief MainWindow::setUpDocks
 * Initializes and configures all dock widgets and the main toolbar.
 * Sets up dock positions, visibility states, and the brush size toolbar control.
 */
void MainWindow::setUpDocks()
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
    m_undoHistoryDock = new QDockWidget(QStringLiteral("Undo History (Alt+F1)"), this);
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
    undoHistoryAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F1));
    const QList<QAction *> windowActions = menuWindow->actions();
    const int sliceSelectorIndex = windowActions.indexOf(actionSliceSelector);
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

    brushSize = new KeysafeSpinBox;
    brushSize->setKeyboardTracking(true);
    brushSize->setMinimum(1);
    brushSize->setMaximum(2000);
    brushSize->setValue(1);
    toolBar->addWidget(brushSize);

    // A panel closed with its close button unticks its Window menu item (the flood fill panel's item is its toggleViewAction)
    m_panelMenuActions =
    {
        {dockWidget_Main, actionMainToolbox},
        {SliceSelector, actionSliceSelector},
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
            makeDockScrollable(dock);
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
void MainWindow::makeDockScrollable(QDockWidget *dock)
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
    showImage(graphicsView);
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
 * @brief MainWindow::on_actionCodeOnGitHub_triggered
 * Slot called when the GitHub code action is triggered.
 * Opens the SPIERS repository main page in the default web browser.
 */
void MainWindow::on_actionCodeOnGitHub_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(GITURL) + QString(GITREPOSITORY)));
}
