/**
 * @file
 * Header: Main Window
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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QAction>
#include <QEvent>
#include <QHash>
#include <QTime>
#include <QList>
#include <QTreeWidgetItem>
#include <QSpinBox>
#include <QGraphicsView>

#include "ui_mainwindow.h"
#include "gui/views/beamhardeningcentericon.h"
#include "io/datasetcheck.h"
#include "processing/beamhardening.h"
#include "project/projectmanager.h"
#include "undo/threedstroke.h"
#include "qelapsedtimer.h"
#include "ml/mlfeaturepresets.h"

#include <memory>

class LiveLink;
class MLInterface;
class UndoEvent;
class UndoHistoryPanel;
enum class ReadFailureChoice;
enum class WriteFailureChoice;

/**
 * @brief The MainWindow class
 *
 * Central controller for the SPIERSedit application. Inherits QMainWindow and
 * the Qt Designer-generated Ui::MainWindow to provide the full editing
 * environment for tomographic image stacks.
 *
 * Responsibilities:
 *  - Loading, saving, and managing image-stack datasets.
 *  - Painting and managing segment masks on individual slices.
 *  - Creating and editing output objects and curve annotations.
 *  - Driving the generation toolbox (threshold, linear, gradient, ML modes).
 *  - Hosting dock widgets for the slice selector, masks, segments, curves,
 *    and output-object panels.
 *  - Exporting to SPIERSview (.spv), DXF, and image sets.
 *  - Undo/redo management and autosave.
 *  - Beam-hardening correction controls.
 *  - Machine-learning feature extraction and random-forest classification.
 */
class MainWindow : public QMainWindow, public Ui::MainWindow
{
    Q_OBJECT
    friend class SliceScene;

public:
    /**
     *
     * Constructs the main window, wires up all dock widgets, toolbars, timers,
     * and keyboard shortcuts, and installs the initial application state.
     *
     **/
    MainWindow( QWidget *parent = nullptr, Qt::WindowFlags f = {} );

    /**
     *
     * Destructor — saves window geometry and tears down owned resources.
     *
     **/
    ~MainWindow();

    QTimer *timer2; /// Secondary timer used for autosave and deferred UI updates

    /// Machine-learning generation (features, training, flood fill); null only if OpenCV failed MLInterface::testML()
    /**
     *
     * Empties the undo and redo history, keeping the slice as it is now as
     * its start: after a 3D stroke stored without undo, undoing past it would
     * restore only the slice it was drawn on (or Generate stored without undo).
     *
     **/
    void clearUndoHistory(const QString &reason = QStringLiteral("3D stroke without undo"));

    /**
     *
     * Pixel work done inside a CommandStep on slices other than the current
     * one (Generate over a slice range): the outermost CommandStep takes it
     * when it ends and stores it in its step, or clears the history if the
     * user chose no undo. Kept here, not in the step, because the work runs
     * in functions that do not know which step is open.
     *
     **/
    struct CommandSliceWork
    {
        bool currentSliceChanged = false;       /// The current slice's buffers were changed (the step compares them with the baseline)
        bool discardUndo = false;               /// The user chose no undo: the history is cleared when the command ends
        QString label;                          /// The open step's label (for the run's large undo answer)
        bool answered = false;                  /// The large undo question was answered (or its answer reused) in this step
        bool keep = true;                       /// That answer: keep undo
        QList<ThreeDStrokeSlice> otherSlices;   /// What changed on each other slice, as a 3D stroke keeps it
    };
    /// The pixel work of the CommandStep that is open (empty when none is)
    CommandSliceWork &commandSliceWork();
    MLInterface *mlInterface() const;
    /// The live link to SPIERSview (F12)
    LiveLink *liveLink() const;

    bool applyMaskFloodFill(int x, int y, int maskId);
    bool maskFloodFillForAllClicks() const;

    // Used by the panels too
    /**
     *
     * Triggers a recalculation and redisplay of the gradient generation overlay.
     *
     **/
    void doGradientsUpdate();

    BeamHardeningCenterIcon *centerIcon; /// Overlay icon marking the beam-hardening correction centre on the slice view.
    BeamHardening *bh;                   /// Beam-hardening correction processing object.

    /**
     *
     * Repopulates the left/right mask combo boxes from the current mask list.
     *
     **/

    /**
     *
     * Removes output objects that no longer have any associated segment data.
     *
     **/
    void cleanseOutputObjects();

    /**
     *
     * Repopulates the left/right segment combo boxes from the current segment list.
     *
     **/

    /**
     *
     * Configures the generation toolbox UI for the given generation mode @p s.
     *
     **/
    void setUpGenerationToolbox(int s);

    /**
     *
     * Triggers the currently active generation mode to produce mask output.
     *
     **/
    void genButton();

    /**
     *
     * Populates all GUI controls from the currently loaded dataset settings.
     *
     **/
    void setUpGUIFromSettings();
    /// Saves the project as File > Save does (the shown slice, the .spe, the preferences), without its message
    void saveProject();





    /// Before the open project closes: writes still held after failing are tried again or, if the user says so, given up
    void resolveHeldWrites();

    /**
     *
     * Performs full application startup after a dataset has been opened:
     * rebuilds all tree widgets, refreshes the display, and enables editing
     * commands.
     *
     **/
    void start();
    void replaceWithFreshProject();
    /// While @p blocked, the commands that replace the project (New, Open, Open Recent, More, Import) are disabled and do
    /// nothing: for work that lets the user use the window meanwhile (Output visible image set). Restores their states after
    void blockProjectReplacement(bool blocked);
    /// Before a project opens: asks to check its files if a check is due, and checks them; false: stop opening (see mainwindowfile.cpp)
    bool checkDatasetBeforeOpening(const QString &speFile, DatasetFix &fix);
    /// checkDatasetBeforeOpening() for a project already read into @p scratch
    bool checkDatasetOf(const Project &scratch, DatasetFix &fix);
    /// Applies a fix checkDatasetBeforeOpening() chose to the project just read, before any slice is loaded
    void applyDatasetFixWhileOpening(const DatasetFix &fix);
    /// Saves the project once open if a check ran while opening it
    void saveDatasetCheckAfterOpening(const DatasetFix &fix);
    /// Shows in the Info panel which checks of the project's files have run
    void showHealthChecks();

    /**
     *
     * Applies a zoom delta triggered by the mouse wheel.
     *
     **/
    void mouseZoom(int delta);

    /**
     *
     * Shows the project's radial correction values (ProjectGenerationSettings)
     * in the Radial tab's controls, with their signals blocked, and passes them
     * to the centre marker and the correction.
     *
     **/
    void showRadialSettings();

    /**
     *
     * Rewrites the label of every slice in the slice selector list
     * (textForSliceSelectorBox()), for a change to what the labels show.
     *
     **/
    void refreshSliceSelectorLabels();
    /// The slices selected in the slice list, ascending
    QList<int> selectedSlices() const;
    /// Replaces the ML features with @p preset's, asking first if there are features already
    void applyMLPreset(MLFeaturePresets::Preset preset);

    /** @name Gradient generation controls
     *  Relay values between the gradient-mode spin boxes and the generation
     *  subsystem.
     * @{ */
    void setGradientDensity(int v);        /// Sets the sample point density for gradient generation.
    void setGradientMinDist(int v);        /// Sets the minimum distance threshold for gradient generation.
    void setGradientMaxDist(int v);        /// Sets the maximum distance threshold for gradient generation.
    void setGradientMinDistValue(int v);   /// Sets the value mapped to the minimum gradient distance.
    void setGradientMaxDistValue(int v);   /// Sets the value mapped to the maximum gradient distance.
    /** @} */

    /**
     *
     * Stores the edits not yet stored (anything undo-dirty) as an undo step,
     * labelled @p description if one is given. Nothing is stored if nothing
     * is undo-dirty. @p addToStep, if given, adds to the step before it is
     * stored. Curve and output object commands use CommandStep (undo.h).
     *
     **/
    void makeUndo(const QString &description = QString(), const std::function<void(UndoEvent &)> &addToStep = nullptr);

    /**
     *
     * Clears the undo and redo stacks and resets the undo-state counter.
     *
     **/
    void resetUndo();

    /**
     *
     * Undoes or redoes, as many steps as it takes, until @p target is the
     * current undo step (what the undo history panel's Restore does). Edits
     * not yet stored become a step first. If the way back passes curve
     * operations, which cannot be redone, asks once for all of them.
     * Returns whether @p target was reached.
     *
     **/
    bool restoreUndoHistoryTo(const UndoEvent *target);

    UndoHistoryPanel *undoHistoryPanel() const; /// The Undo History panel's contents
    QDockWidget *undoHistoryDock() const;       /// The Undo History panel

public slots:
    /**
     *
     * Responds to network connectivity changes, enabling or disabling the
     * update-check action accordingly.
     *
     **/
    void onConnectivityChanged(bool online);

private slots:

    // ── Slice navigation ──────────────────────────────────────────────────
    void moveImage(int);                /// Loads and displays the slice at the given index.

    // ── 3D preview ────────────────────────────────────────────────────────
    /**
     * @brief updatePreview3DStepCombos
     * Refreshes both 3D-preview step combos (XY and Z): disables step
     * combinations whose texture would exceed available GPU VRAM given the
     * other combo's current selection. ⅛/⅛ is always kept enabled as the
     * minimum fallback.
     */
    void updatePreview3DStepCombos();

    // ── File menu actions ─────────────────────────────────────────────────
    void fileImport();                              /// Opens the import dialog for adding image files to the dataset.
    void fileNew();                                 /// Starts a new empty dataset, prompting to save if needed.
    void fileOpen();                                      /// Opens the file-chooser dialog and loads a dataset.
    void saveSettings();                                  /// Saves the current dataset settings to disk.
    void saveAs();                                        /// Saves the current dataset to a new location.
    void buildRecentFiles();                              /// Rebuilds the Recent Files submenu from the stored list.
    void openRecentFile();                                /// Opens the dataset identified by the triggering recent-file action.
    void openMore();                                      /// Opens additional image files and appends them to the current dataset.
    void on_actionExportSPIERSviewAndLaunch_triggered(); /// Exports the dataset to an SPV file and launches SPIERSview.
    void on_actionOutputSPIERSview_triggered();          /// Exports the dataset to an SPV file without launching the viewer.
    void on_actionExportDXF_triggered();                 /// Exports the current output objects as a DXF file.
    void on_actionOutputVisibleImageSet_triggered();   /// Exports the currently visible slice set as an image sequence.
    void on_actionViewInSPIERSview_triggered();         /// Launches SPIERSview with the most recently exported SPV file.
    void on_actionExportCurvesAsCSV_triggered();       /// Exports all curve annotations to a CSV file.
    void on_actionImportCurvesAsCSV_triggered();       /// Imports curve annotations from a CSV file.

    // ── Edit / undo ───────────────────────────────────────────────────────
    void undo();                                          /// Steps back one undo state.
    void redo();                                          /// Steps forward one undo state.
    void undoTimer();                                     /// Timer callback that commits the current slice state as an undo step.
    void autosave();                                      /// Autosave timer callback; writes the dataset if it has been modified.

    // ── View / window menu actions ────────────────────────────────────────
    void toggleMainToolboxDock();                       /// Toggles visibility of the main toolbox dock.
    void toggleGenerateDock();                          /// Toggles visibility of the generation toolbox dock.
    void toggleSliceSelectorDock();                     /// Toggles visibility of the slice-selector dock.
    void toggleMasksDock();                             /// Toggles visibility of the masks dock.
    void toggleCurvesDock();                            /// Toggles visibility of the curves dock.
    void toggleSegmentsDock();                          /// Toggles visibility of the segments dock.
    void toggleOutputDock();                            /// Toggles visibility of the output objects dock.
    void toggleGenerateTestDataDock();                  /// Toggles visibility of the generate test data dock.
    void screenUpdate();                                  /// Forces a full repaint of the current slice view.
    void initStates();                                    /// Resets all tool-state flags to their default values.

    // ── Zoom and display controls ─────────────────────────────────────────
    void zoomSliderChanged(int);                        /// Responds to the zoom slider changing value.
    void on_zoomSpinBox_valueChanged(int);                /// Responds to direct zoom spin box edits.
    void on_posSpinBox_valueChanged(int);                 /// Responds to the slice-position spin box changing value.
    void on_actionChangeDownsampling_triggered();        /// Opens the downsampling change dialog.
    void on_actionCheckDatasetFiles_triggered();          /// Checks every file of the open project, and fixes what the user chooses.
    void on_actionRefresh_triggered();                    /// Reloads and redraws the current slice from disk.

    // ── Brightness / contrast presets ────────────────────────────────────
    void preset1();   /// Applies brightness/contrast preset 1.
    void preset2();   /// Applies brightness/contrast preset 2.
    void preset3();   /// Applies brightness/contrast preset 3.
    void preset4();   /// Applies brightness/contrast preset 4.
    void preset5();   /// Applies brightness/contrast preset 5.
    void preset6();   /// Applies brightness/contrast preset 6.
    void preset7();   /// Applies brightness/contrast preset 7.
    void preset8();   /// Applies brightness/contrast preset 8.
    void preset9();   /// Applies brightness/contrast preset 9.
    void preset0();   /// Applies brightness/contrast preset 0 (reset to defaults).

    // ── Drawing mode and brush controls ──────────────────────────────────
    void modeChanged(QAction *);                         /// Responds to a drawing-mode action being toggled.
    void brushChanged(int);                               /// Responds to the brush-shape selector changing.
    void boostSpinBoxChanged(int);                        /// Responds to the boost-strength spin box changing.
    void boostRadiusSpinBoxChanged(int);                  /// Responds to the boost-radius spin box changing.
    void boostAdjustSpinBoxChanged(int);                  /// Responds to the boost-adjust spin box changing.
    void transToggled();                                  /// Toggles transparency display on/off.
    void squareToggled();                                 /// Toggles square-brush mode on/off.
    void thresholdFlag();                                 /// Toggles threshold-assist flag for mask painting.
    void setMasksFlag();                                  /// Toggles the "set masks" paint mode flag.
    void setSegsFlag();                                   /// Toggles the "set segments" paint mode flag.
    void lockShape();                                     /// Locks the current curve shape against further edits.
    void cmac();                                          /// Applies the current mask to all slices in the selected range.
    void on_action3DBrush_toggled(bool);                 /// Toggles 3D-brush (interpolating) paint mode.
    void on_actionThreshold_triggered();                  /// Opens the threshold-generation dialog.
    void on_action1X1_triggered();                      /// Resets the brush size to 1×1.
    void on_actionIncreaseSize_triggered();              /// Increases the current brush size by one step.
    void on_actionDecreaseSize_triggered();              /// Decreases the current brush size by one step.
    void on_actionCycleBrightSegmentMask_triggered();  /// Cycles through the brightness-segment-mask display modes.

    // ── Keyboard shortcut slots ───────────────────────────────────────────
    void q_pressed();       /// Keyboard shortcut: step one slice forward.
    void a_pressed();       /// Keyboard shortcut: step one slice backward.
    void right_pressed();   /// Keyboard shortcut: nudge selection right.
    void left_pressed();    /// Keyboard shortcut: nudge selection left.

    // ── Slice range controls ──────────────────────────────────────────────
    void on_actionDistributeOverRange_triggered();              /// Distributes the current mask state across the selected range.
    void on_actionInterpolateOverSelectedSlices_triggered();   /// Interpolates mask data across the selected slices.
    void on_actionChangeSliceSpacing_triggered();               /// Opens the slice-spacing adjustment dialog.
    void on_actionSetSlicePosition_triggered();                 /// Opens the slice absolute-position dialog.

    // ── Dataset / slice selector ──────────────────────────────────────────
    void on_sliceSelectorList_itemSelectionChanged();   /// Responds to the slice-selector list selection changing.
    void on_actionShowPositionSliceSelector_toggled(bool); /// Toggles display of position numbers in the slice selector.

    // ── Mask management ───────────────────────────────────────────────────
    void on_actionNewMask_triggered();                              /// Creates a new mask with default settings.
    void on_actionDeleteSelectedMaskS_triggered();               /// Deletes all currently selected masks.
    void on_actionLockSelectedMasks_triggered();                   /// Locks all selected masks against painting.
    void on_actionUnlockSelectedMasks_triggered();                 /// Unlocks all selected masks.
    void on_actionShowSelectedMasks_triggered();                   /// Makes all selected masks visible in the display.
    void on_actionUnShowSelectedMasks_triggered();                 /// Hides all selected masks from the display.
    void on_actionWriteSelectedMasks_triggered();                  /// Enables writing (painting) on all selected masks.
    void on_actionUnWriteSelectedMasks_triggered();                /// Disables writing on all selected masks.
    void on_actionHiddenMasksLockedForGeneration_triggered();    /// Toggles whether hidden masks are excluded from generation.
    void on_actionMaskCopySelectedFromPrevious_triggered();       /// Copies selected mask data from the previous slice.
    void on_actionMaskCopyAllFromPrevious_triggered();            /// Copies all mask data from the previous slice.
    void on_actionMaskCopySelectedFromNext_triggered();           /// Copies selected mask data from the next slice.
    void on_actionMaskCopyAllFromNext_triggered();                /// Copies all mask data from the next slice.
    void on_actionMaskAdvanceSliceAfterCopyOperation_toggled(bool); /// Toggles automatic slice advance after a mask copy.
    void on_actionMaskGoBackOneSliceAfterCopy_toggled(bool);   /// Toggles automatic slice step-back after a mask copy.

    // ── Segment management ────────────────────────────────────────────────
    void on_actionCreateNewSegment_triggered();                    /// Creates a new segment with default settings.
    void on_actionDeleteSelectedSegments_triggered();              /// Deletes all currently selected segments.
    void on_actionLockSelectedSegments_triggered();                /// Locks all selected segments against activation.
    void on_actionUnlockSelectedSegments_triggered();              /// Unlocks all selected segments.
    void on_actionActivateSelectedSegments_triggered();            /// Activates (shows in display) all selected segments.
    void on_actionDeactivateSelectedSegments_triggered();          /// Deactivates all selected segments from the display.
    void on_actionSegmentBrushAppliesMasks_triggered();           /// Toggles whether the segment brush also paints masks.
    void on_actionSegmentBrushAppliesLocks_triggered();           /// Toggles whether the segment brush also applies locks.

    // ── Output object management ──────────────────────────────────────────
    void on_actionNewOutputObject_triggered();                              /// Creates a new output object.
    void on_actionNewOutputObjectGroup_triggered();                        /// Creates a new output object group.
    void on_actionDeleteOutputObject_triggered();                           /// Deletes the selected output object(s).
    void on_actionMoveItemToGroup_triggered();                             /// Moves the selected output object into a group.
    void on_actionUngroup_triggered();                                        /// Removes the selected output object from its group.

    // ── Curve management ──────────────────────────────────────────────────
    void on_actionCreateMaskFromCurve_triggered();                          /// Fills a mask region from the boundary of the selected curve.
    void on_actionResizeKeepingCurveShape_triggered();                      /// Resizes curve nodes while preserving the overall shape.
    void on_actionLockCurveShape_triggered(bool checked);                    /// Locks the selected curve against node edits.
    void on_actionAddNewPoint_triggered();                                   /// Adds a new node to the selected curve at the cursor position.
    void on_actionRemoveNodeUnderCursor_triggered();                        /// Removes the curve node nearest to the cursor.
    void on_actionCurveMarkersAsCrosses_triggered();                        /// Toggles curve node display between circles and crosses.
    void on_actionRemoveSelectedCurvesFromSelectedSlices_triggered();     /// Removes selected curves from all selected slices.
    void on_actionAutomateCurveOverSelectedSlices_triggered();             /// Initializes per-node automatic interpolation over the selected slice range.
    void on_actionStopAutomaticCurveInterpolation_triggered();              /// Converts the selected automatic curve back to a conventional curve.
    void on_actionMakeNodeUnderCursorCalculated_triggered();               /// Releases one automatic curve keyframe.
    void on_actionMakeCurrentSliceNodesCalculated_triggered();             /// Releases all automatic curve keyframes on the current slice.
    void on_actionCopyFromCurrentSliceToSelected_triggered();             /// Copies curves from the current slice to all selected slices.
    void on_actionCopyCurvesFromPrevious_triggered();                          /// Copies curves from the previous slice to the current slice.
    void on_actionCopyCurvesFromNext_triggered();                              /// Copies curves from the next slice to the current slice.
    void on_actionCopyCurvesToCurrent_triggered();                             /// Copies the clipboard curves to the current slice.
    void on_actionGreyOutCurvesNotNoCurrentSlice_triggered();            /// Toggles greying-out of curves that have no data on the current slice.

    // ── Generation controls ───────────────────────────────────────────────

    // ── Gradient generation ───────────────────────────────────────────────

    // ── Beam-hardening correction ─────────────────────────────────────────

    // ── Histogram ─────────────────────────────────────────────────────────
    void on_actionHistogramShowsSelected_triggered(bool checked); /// Toggles the histogram to show only selected-mask pixels.
    void on_actionHistorgram_triggered(bool checked);               /// Toggles visibility of the histogram dock.

    // ── Machine learning ──────────────────────────────────────────────────
    void on_actionCalculateFeatures_triggered();            /// Runs feature extraction across the entire image stack.
    void on_actionSaveFeatureSet_triggered();              /// Saves the current feature set configuration to disk.
    void on_actionLoadFeatureSet_triggered();              /// Loads a feature set configuration from disk.
    void on_actionRemoveFeatureFiles_triggered();          /// Deletes cached feature files from the working directory.
    void on_actionClearSample_triggered();                  /// Clears all collected training samples.
    void on_actionCtSimple_triggered();                      /// Loads the simple CT feature preset.
    void on_actionCtComplex_triggered();                    /// Loads the complex CT feature preset.
    void on_actionColourSimple_triggered();                 /// Loads the simple colour feature preset.
    void on_actionColourComplex_triggered();                /// Loads the complex colour feature preset.
    void on_actionMLAutoUpdate_triggered();                 /// Toggles automatic ML classification update on brush strokes.

    // ── Settings and help ─────────────────────────────────────────────────
    void on_actionSettings_triggered();                  /// Opens the global settings dialog.
    void on_actionAbout_triggered();                    /// Opens the About dialog.
    void on_actionCheckForUpdates_triggered();         /// Initiates an online update check.
    void on_actionManual_triggered();                    /// Opens the online documentation in the system browser.
    void on_actionCodeOnGitHub_triggered();            /// Opens the SPIERS GitHub repository in the system browser.
    void on_actionBugIssueFeatureRequest_triggered();    /// Opens the GitHub issue tracker in the system browser.
    void on_actionTestCrashHandler_triggered();          /// Tests the crash handler by triggering a controlled crash.
    void on_actionInfo_triggered(bool checked);          /// Toggles the information overlay on the slice display.

    // ── Extra Tools ─────────────────────────────────────────────────
    void on_actionMeasureVolumes_triggered();          /// Toggles the volume measuring.

    // ── Developer/test ────────────────────────────────────────────────────
    void on_actionTEST_triggered(); /// Developer test action — not exposed in release builds.



private:
    bool m_cacheWarningsOff = false; /// The user asked not to be warned about cache files again this session

    /**
     *
     * Stores a finished 3D stroke as one undo step: the current slice as it
     * is now, and @p otherSlices, the part of each other slice the stroke
     * changed (put back by Undo, painted again by Redo).
     *
     **/
    void makeThreeDStrokeUndo(const QList<ThreeDStrokeSlice> &otherSlices);


    /**
     *
     * Puts back the curves and output objects @p event added or deleted, as
     * they were before it (@p after false) or after it (@p after true), and
     * rebuilds their panels. The output objects are restored as stored only
     * if nothing has changed them since; otherwise they are kept and only
     * follow the curves to their new places. Returns whether anything changed.
     *
     **/
    bool applyUndoCurveListChanges(const UndoEvent &event, bool after);
    /**
     *
     * Puts back the output settings @p event changed, as they were before it
     * (@p after false) or after it (@p after true): the project's values and
     * the Output panel's controls (without firing them), then what changing
     * them does (slice list labels, slices marked for redrawing).
     *
     **/
    void applyUndoOutputSettings(const UndoEvent &event, bool after);
    /**
     *
     * Puts back the generation settings @p event changed, as they were before
     * it (@p after false) or after it, with their controls (signals blocked:
     * nothing is generated), as the controls' handlers would.
     *
     **/
    void applyUndoGenerationSettings(const UndoEvent &event, bool after);
    /**
     *
     * Puts back the mask and segment settings @p event changed, as they were
     * before it (@p after false) or after it (@p after true), and does what
     * changing them in the panels does (panels rebuilt, display redrawn;
     * activating a segment or changing its colour rebuilds the 3D preview).
     *
     **/
    void applyUndoMaskSegmentChanges(const UndoEvent &event, bool after);

    /**
     *
     * Copies curve data from slice @p fromfile to the current slice for all
     * selected curves.
     *
     **/
    void curveCopy(int fromfile);


    /**
     *
     * Watches the panels for their close button (a Close event): the panel's
     * Window menu item is unticked through the same path as the menu.
     *
     **/
    bool eventFilter(QObject *watched, QEvent *event) override;

    /**
     *
     * Catches all wheel events in the MainWindow.
     *
     **/
    void wheelEvent(QWheelEvent *event) override;

    /**
     *
     * Catches QEvent::StyleChange to recolour the action icons and rebuild tree
     * widget icon pixmaps when the application theme is switched live (the trees
     * only when a dataset is open).
     *
     **/
    void changeEvent(QEvent *event) override;

    void setThemedActionIcons(); /// Gives the editing modes, Undo and Redo their icons for the current theme

    /**
     *
     * Repairs dock-widget stretch factors after a layout change to prevent
     * docks from collapsing to zero height.
     *
     **/
    void fixUpStretches();

    /**
     *
     * Enables or disables the window menu items based on whether a project is active.
     * When @p enabled is false, all items except actionGenerateTestData are disabled.
     * When @p enabled is true, all items are enabled.
     *
     **/
    void setWindowMenuState(bool enabled);

    /**
     *
     * Returns the display text for slice @p i in the slice-selector list,
     * including position and optional annotation data.
     *
     **/
    QString textForSliceSelectorBox(int i);

    /**
     *
     * Creates and installs all dock widgets, connects their visibility actions,
     * and restores saved geometry.
     *
     **/
    void setUpDocks();
    void makeDockScrollable(QDockWidget *dock);

    /**
     *
     * Enables or disables individual brush tool actions based on the currently
     * active generation mode and dataset state.
     *
     **/
    void setUpBrushEnabling();


    QAction *shortcutright;   /// Keyboard shortcut action for moving one slice forward.
    QAction *shortcutleft;    /// Keyboard shortcut action for moving one slice backward.
    QAction *shortcutright2;  /// Secondary keyboard shortcut action for moving one slice forward.
    QAction *shortcutleft2;   /// Secondary keyboard shortcut action for moving one slice backward.
    QAction *shortcutspace;   /// Keyboard shortcut action for the spacebar paint toggle.

    QAction *maskFloodFillAllClicksAction;
    QAction *maskFloodFillDockAction;
    QCheckBox *maskFloodFillFillHolesCheckBox;
    QDockWidget *maskFloodFillDock;
    QSpinBox *maskFloodFillGrabCutIterationsSpinBox;
    QSpinBox *maskFloodFillSegmentationInfluenceSpinBox;

    QSpinBox *zoomBox;           /// Spin box embedded in the toolbar for direct zoom entry.
    QSpinBox *brushSize;         /// Spin box embedded in the toolbar for direct brush-size entry.
    QList<double> oldStretches;  /// Saved dock stretch factors used by fixUpStretches().
    QGraphicsView *rangeGraphicsView; /// Graphics view used to display the slice-range histogram.

    bool dontRedoZoom;           /// Guard flag that prevents recursive zoom-change handling.
    bool exportingImages;        /// True while an image-set export is in progress.
    bool m_projectReplacementBlocked = false;              /// See blockProjectReplacement()
    QList<QPair<QAction *, bool>> m_enabledBeforeBlocking; /// The replacing commands' enabled states when blocked

    QHash<QDockWidget *, QAction *> m_panelMenuActions; /// Each panel and its Window menu item (for the close buttons)
    QDockWidget *m_undoHistoryDock = nullptr;           /// The Undo History panel (its Window menu item is its toggleViewAction)
    UndoHistoryPanel *m_undoHistoryPanel = nullptr;     /// Its contents
    CommandSliceWork m_commandSliceWork;    /// Pixel work of the open CommandStep (see commandSliceWork())

    ProjectManager *m_projectManager;    /// Project manager singleton — owns current project data.
    LiveLink *m_liveLink = nullptr; /// See liveLink()
    std::unique_ptr<MLInterface> m_mlInterface; /// Machine-learning generation, made in the constructor if OpenCV works

private:
    /// Tells the user which files a dataset fix could not change
    void reportDatasetFixFailures(const QStringList &failed);
    QLabel *m_healthChecksLabel = nullptr; /// The Info panel's list of dataset checks run (showHealthChecks())
    /// Copies what only the window holds (notes, layout, ML settings) into the project; writeProjectFile() calls it first
    void captureSettingsForSaving();
    /**
     *
     * Tells the user about a program bug (reportProgramError()) and lets
     * them carry on, carry on and save, save and quit, or quit without
     * saving. Quitting ends the program with a failure code.
     *
     **/
    void showProgramError(const QString &message);
    /**
     *
     * Tells the user a file could not be written (reportWriteFailure()) and
     * asks: Retry now, Keep trying later (if @p canRetryLater) or Stop
     * trying. One box at a time; the timers wait while it is open.
     *
     **/
    WriteFailureChoice showWriteFailure(const QString &message, bool canRetryLater);
    /**
     *
     * Tells the user a file could not be read (reportReadFailure()) and
     * asks: Retry now, or Continue without it. One box at a time; the timers
     * wait while it is open.
     *
     **/
    ReadFailureChoice showReadFailure(const QString &message);
    /**
     *
     * Warns that a cache file could not be used (reportCacheFailure()), with
     * a "Don't warn me again" box for the rest of the session.
     *
     **/
    void showCacheFailure(const QString &message);
    /// Shows the window layout and ML settings read from the .spe, if any (setUpGUIFromSettings() calls it)
    void showSavedLayoutAndMLSettings();
};

extern MainWindow *g_mainWindow; /// The program's single main window, set in its constructor

#endif
