/**
 * @file
 * Header: State of the editor window for the current run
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

#ifndef GUISTATE_H
#define GUISTATE_H

#include <QElapsedTimer>
#include <QList>
#include <QString>
#include <QTime>

class PaintBrush;
class HistogramView;
class RangeHistogramScene;
class SliceScene;
class SlowWorkProgress;
class QGraphicsItem;
class QGraphicsPixmapItem;
class QTreeWidgetItem;

/**
 *
 * State of the editor's window and its interaction for the current run, used
 * from several files: not saved, and not part of a project. One instance,
 * from guiState(), lasts the whole run, and exists before the main window is
 * built (main() sets the file to open at launch).
 *
 * GUI thread only, without a lock.
 *
 **/
class GuiState
{
public:
    GuiState();

    /// The program's GUI state
    static GuiState &instance();

    /// .spe named at launch (command line or macOS file open event), opened by the first screen update; empty once handled
    QString launchFile() const;
    void setLaunchFile(const QString &file);
    /// .spe opened from the launch file or by File > Import; macOS starts another instance for a file opened while it is set
    QString currentOpenFileName() const;
    void setCurrentOpenFileName(const QString &file);

    /// A project is loaded and the editor is ready: painting, displays and the timers act only while set
    bool active() const;
    void setActive(bool active);
    /// Undo CommandSteps open now (undo.h): only the outermost one records, so one command calling another is one step
    int openCommandSteps() const;
    void setOpenCommandSteps(int count);
    /// The undo, autosave and screen update timers do nothing while set (3D brush, resample)
    bool timersPaused() const;
    void setTimersPaused(bool paused);

    /// Cursor position over the slice in working image pixels; x is -1 until the cursor has been over a loaded project
    int lastMouseX() const;
    void setLastMouseX(int x);
    int lastMouseY() const;
    void setLastMouseY(int y);
    /// A 3D brush stroke is being drawn (button held): the undo timer waits, so the stroke stays one step
    bool threeDStrokeActive() const;
    void setThreeDStrokeActive(bool active);

    /// What to do when a 3D stroke's undo data may need more than threeDUndoAskBytes()
    enum class ThreeDUndoChoice
    {
        Ask,        /// Ask the user
        Keep,       /// Keep undo (the user ticked "Don't ask again this session")
        Discard     /// No undo for the stroke (likewise)
    };
    static constexpr qint64 THREE_D_UNDO_ASK_BYTES = qint64(1024) * 1024 * 1024; /// 1 GB
    ThreeDUndoChoice threeDUndoChoice() const;
    void setThreeDUndoChoice(ThreeDUndoChoice choice);
    /// Estimated undo data above which a 3D stroke asks first (THREE_D_UNDO_ASK_BYTES; tests lower it)
    qint64 threeDUndoAskBytes() const;
    void setThreeDUndoAskBytes(qint64 bytes);

    /**
     *
     * The large undo answer given during a run of changes (a held arrow, a
     * range histogram drag, with Generate auto over several slices): the
     * label of the step, and the history revision once it was stored. A
     * change that continues the run (same label, revision unchanged) uses the
     * answer rather than asking again.
     *
     **/
    struct LargeUndoRunAnswer
    {
        QString label;          /// The step's label
        quint64 revision = 0;   /// ProjectUndoHistory::revision() after the step
        bool keep = true;       /// The answer: keep undo
        bool valid = false;     /// An answer is remembered
    };
    LargeUndoRunAnswer largeUndoRunAnswer() const;
    void setLargeUndoRunAnswer(const LargeUndoRunAnswer &answer);
    /// The number of large undo questions shown so far (a drag ends if its button was let go meanwhile)
    int largeUndoQuestionsShown() const;
    void noteLargeUndoQuestionShown();

    static constexpr int SLOW_WORK_SHOW_AFTER_MS = 1000; /// Work running longer than this shows a progress dialog
    /// How long work runs before SlowWorkProgress shows its dialog (SLOW_WORK_SHOW_AFTER_MS; tests lower it)
    int slowWorkShowAfterMs() const;
    void setSlowWorkShowAfterMs(int milliseconds);
    /// The outermost SlowWorkProgress running, or nullptr; set by SlowWorkProgress itself, not owned here
    SlowWorkProgress *slowWorkProgress() const;
    void setSlowWorkProgress(SlowWorkProgress *progress);
    /// The cursor moved since the last screen update tick, which then redraws the brush outline
    bool mouseMoved() const;
    void setMouseMoved(bool moved);
    /// A stroke changed the slice since the last screen update tick, which then redraws it
    bool redrawNeeded() const;
    void setRedrawNeeded(bool needed);

    /// True while a panel rebuilds its list (masks, segments, curves, output objects): the lists' selection handlers do nothing
    bool rebuildingLists() const;
    void setRebuildingLists(bool rebuilding);
    /// True while an output object's parts are selected: the mask and segment lists keep the working ones
    bool noSelectionUpdate() const;
    void setNoSelectionUpdate(bool noUpdate);
    /**
     *
     * The lists' double-click detection (double clicks are not always
     * reported): true if @p item was pressed in @p column less than 500 ms
     * after the last press of the same item and column, in any list.
     * Otherwise remembers this press and returns false. The item is compared,
     * never dereferenced.
     *
     **/
    bool listPressIsDoubleClick(const QTreeWidgetItem *item, int column);
    /// Time since a list's last double-click was handled: a double click within 100 ms is ignored (avoids double calls)
    QElapsedTimer &listDoubleClickTimer();

    /// The gradient generation preview box is ticked: the slice view shows the gradient (File > New turns it off and unticks the box)
    bool gradientPreview() const;
    void setGradientPreview(bool preview);

    /// The slice image in the main view's scene, made by InitImage() and deleted by ClearImages(); not owned here
    QGraphicsPixmapItem *mainImage() const;
    void setMainImage(QGraphicsPixmapItem *image);

    /// Zoom the main view is scaled to; ShowImage() rescales the view only when the project's zoom differs
    double viewZoom() const;
    void setViewZoom(double zoom);

    /// The main view's scene, made by InitImage() for each project (which deletes the previous one); not owned here
    SliceScene *scene() const;
    void setScene(SliceScene *scene);
    /// The range generation tab's histogram scene, made by the main window; not owned here
    RangeHistogramScene *rangeScene() const;
    void setRangeScene(RangeHistogramScene *scene);
    /// The histogram dock's view, made by the main window; not owned here
    HistogramView *histogram() const;
    void setHistogram(HistogramView *histogram);
    /// Curve node markers drawn in the main view's scene, so the next redraw can remove them
    QList<QGraphicsItem *> &curveMarkers();

    /// The painting brush: its shape and the outline drawn in the main view's scene. One for the
    /// run, made on first use; defined in paintbrush.cpp so this class needs no widget headers
    PaintBrush &brush();

private:
    SliceScene *m_scene = nullptr;            /// The main view's scene
    RangeHistogramScene *m_rangeScene = nullptr;  /// The range tab's scene
    HistogramView *m_histogram = nullptr;         /// The histogram dock's view
    QList<QGraphicsItem *> m_curveMarkers; /// Curve node markers in the main view's scene
    double m_viewZoom = 1.0;       /// Zoom the main view is scaled to
    QGraphicsPixmapItem *m_mainImage = nullptr; /// The slice image in the main view
    bool m_gradientPreview = false; /// Show the gradient in the slice view
    bool m_threeDStrokeActive = false; /// A 3D brush stroke is being drawn
    ThreeDUndoChoice m_threeDUndoChoice = ThreeDUndoChoice::Ask; /// The answer to keep for this session
    qint64 m_threeDUndoAskBytes = THREE_D_UNDO_ASK_BYTES;        /// Ask above this much undo data
    LargeUndoRunAnswer m_largeUndoRunAnswer;                     /// The answer for the run of changes going on
    int m_largeUndoQuestionsShown = 0;                           /// Large undo questions shown so far
    int m_slowWorkShowAfterMs = SLOW_WORK_SHOW_AFTER_MS;          /// Show a progress dialog after this long
    SlowWorkProgress *m_slowWorkProgress = nullptr;              /// The outermost slow work running
    int m_lastMouseX = 0;          /// Cursor x over the slice
    int m_lastMouseY = 0;          /// Cursor y over the slice
    bool m_mouseMoved = false;     /// The cursor moved since the last tick
    bool m_redrawNeeded = false;   /// The slice changed since the last tick
    bool m_rebuildingLists = false;                   /// A panel is rebuilding its list
    bool m_noSelectionUpdate = false;                 /// An output object's parts are being selected
    const QTreeWidgetItem *m_lastItemPressed = nullptr; /// Last list item pressed (compared, never dereferenced)
    QTime m_lastTimePressed;                          /// When it was pressed
    int m_lastColumnPressed = 0;                      /// Column of that press
    QElapsedTimer m_listDoubleClickTimer;             /// Since a list's last double-click was handled
    bool m_active = false;         /// A project is loaded and the editor is ready
    int m_openCommandSteps = 0;    /// Undo CommandSteps open now
    bool m_timersPaused = false;   /// The timers do nothing
    QString m_launchFile;          /// .spe named at launch, until opened
    QString m_currentOpenFileName; /// .spe opened at launch or by Import
};

/// The program's GUI state (GuiState::instance())
GuiState &guiState();

#endif // GUISTATE_H
