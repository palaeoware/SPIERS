/**
 * @file
 * Header: Project data encapsulation class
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

#ifndef PROJECT_H
#define PROJECT_H

#include "undo/projectundohistory.h"

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QObject>
#include <QReadWriteLock>
#include <QRecursiveMutex>
#include <QSharedPointer>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <optional>

class Curve;
class Mask;
class OutputObject;
class Segment;
class SliceCache;
class SliceWriter;

/**
 *
 * Image geometry of the open project, read and written as one value so a
 * reader never sees, for example, a new width with an old height. Code reads
 * it once, usually at the top of a function, and works from that copy; it is
 * cheap to copy and needs no lock once copied.
 *
 **/
struct ProjectGeometry
{
    int cwidth = 0;  /// Source (colour) image width in pixels
    int cheight = 0; /// Source (colour) image height in pixels
    int cwidth4 = 0; /// Source row stride in pixels: cwidth, padded to a multiple of 4 for greyscale sources
    bool greyImage = false; /// Source images are 8-bit greyscale rather than RGB
    int colMonoScale = 0; /// XY binning: source pixels per working pixel along each axis
    int fwidth = 0;  /// Working (segment) image width in pixels
    int fwidth4 = 0; /// Working image row stride: fwidth rounded up to a multiple of 4
    int fheight = 0; /// Working (segment) image height in pixels

    /// Row stride for a working image of width @p width: rounded up to a multiple of 4
    static int paddedWidth(int width)
    {
        return (width % 4) == 0 ? width : (width / 4) * 4 + 4;
    }
};

/**
 *
 * The slice list of the open project: which image files make up the stack and
 * how they are sampled. Like ProjectGeometry it is read and written as one value,
 * so a reader never pairs a new file list with an old count or sampling. Copies
 * are cheap (Qt lists are shared until changed).
 *
 **/
struct ProjectSlices
{
    QStringList files;     /// Working slice files: every zsparsity-th entry of fullFiles
    QStringList fullFiles; /// Every source slice file
    int fileCount = 0;     /// Number of working slices (normally files.count())
    int zsparsity = 0;     /// Z sampling: use every zsparsity-th source slice
    QList<double> stretches;     /// Position of each working slice: every zsparsity-th entry of fullStretches
    QList<double> fullStretches; /// Position of every source slice, in slice units
};

/**
 *
 * The project's output settings (the Output dock): which working slices an
 * export covers and how it downsamples them. Saved in the .spe. Read and
 * written as one value; applyDefaultSettings() gives the real defaults.
 *
 **/
struct ProjectOutputSettings
{
    int firstOutputFile = 0;  /// First working slice exported
    int lastOutputFile = 0;   /// Last working slice exported
    int maxTriangles = 0;     /// Triangle limit (kept in the .spe; nothing else uses it)
    bool mirroring = false;   /// Export the stack mirrored along Z
    int pixelSensitivity = 0; /// Filled voxels needed for a downsampled voxel to be filled
    int xyDownsample = 0;     /// XY downsampling factor
    int zDownsample = 0;      /// Z downsampling factor
};

/**
 *
 * How the project is shown: zoom, transparency of the source image, contrast,
 * which overlays are on, the slice position in the slice list, the skew, and
 * the 3D view angles. Saved in the .spe. Read and written as one value; the
 * defaults are those of the globals it replaced (applyDefaultSettings() sets
 * the defaults of a new project).
 *
 **/
struct ProjectDisplaySettings
{
    double zoom = 1.0;              /// Slice view zoom (1 = 100%)
    int transparency = 255;         /// Transparency of the source image over the segments (0-15 in use)
    int lastTransparency = 255;     /// Transparency to go back to when the source toggle is pressed again
    int contrastMin = 0;            /// Contrast range of the source image
    int contrastMax = 255;
    bool showThreshold = false;     /// Show the thresholded image rather than the grey levels
    bool showMasks = false;         /// Show masks in segment mode
    bool showSegments = false;      /// Show segments in mask mode
    bool showSlicePosition = false; /// Show each slice's position (mm) in the slice list
    double skewDown = 0.0;          /// Skew of the stack, written to the SPV export
    double skewLeft = 0.0;
    double yaw = 0.0;               /// 3D view angles (kept in the .spe; no control uses them)
    double pitch = 0.0;
    double roll = 0.0;
};

/**
 *
 * Which panels (docks) the Window menu shows, and whether the histogram counts
 * only the selected masks. Saved in the .spe. Read and written as one value;
 * the defaults are those of the globals it replaced (applyDefaultSettings()
 * sets the defaults of a new project).
 *
 **/
struct ProjectPanelSettings
{
    bool showToolbox = false;           /// Main toolbox
    bool showSliceSelector = false;     /// Slice list
    bool showGeneration = false;        /// Generation dock
    bool showMasks = false;             /// Masks dock
    bool showSegments = false;          /// Segments dock
    bool showCurves = false;            /// Curves dock
    bool showOutput = false;            /// Output objects dock
    bool showHistogram = false;         /// Histogram dock
    bool histogramSelectedOnly = false; /// Histogram counts only the selected masks
    bool showInfo = false;              /// Info dock
    bool show3DPreview = false;         /// 3D preview dock
};

/**
 *
 * One check of a project's files (the dataset check run when a project not
 * yet checked opens): which check, which version of it, whether the files
 * passed (no problem found, or every one fixed) and when it ran. Saved in
 * the .spe (chunk SPE_CHUNK_HEALTH_CHECKS). A check whose version grows (it
 * looks for more) runs again on projects checked with an older one.
 *
 **/
struct ProjectHealthCheck
{
    QString name;          /// Which check (see io/datasetcheck.h)
    int version = 0;       /// The version of the check that ran
    bool passed = false;   /// No problem was left: none found, or every one fixed
    QDateTime when;        /// When it ran (UTC)
};

/**
 *
 * The machine-learning settings saved in the .spe (the ML feature list is
 * kept apart, as mlFeatureList()). A value not set is not known: a new
 * project, or a file written before it was saved; the controls then keep
 * what they show.
 *
 **/
struct ProjectMLSettings
{
    std::optional<bool> incrementalSampling; /// ML > Incremental sampling
    std::optional<int> samplePercent;        /// Percentage of labelled pixels sampled for training
    std::optional<int> treeDepth;            /// Maximum depth of each tree
    std::optional<int> treeCount;            /// Number of trees in the forest
    std::optional<int> minSampleCount;       /// Minimum samples a tree node splits
};

/**
 *
 * A tagged chunk of the .spe file's chunk area (see io/spe/speformat.h):
 * its id and its bytes. The project keeps the chunks a later SPIERSedit
 * wrote that this build does not know and marked safe to copy, so saving
 * writes them back unchanged.
 *
 **/
struct SpeChunk
{
    quint32 id = 0;     /// The chunk's id; the top bit marks it safe to copy
    QByteArray payload; /// The chunk's bytes
};

/**
 *
 * The brush: its size and shape, the 3D brush, how much brighten mode adds or
 * removes, and what the segment brush also applies. Saved in the .spe. Read
 * and written as one value; the defaults are those of the globals it replaced
 * (applyDefaultSettings() sets the defaults of a new project).
 *
 **/
/**
 *
 * The editing mode: what the brush does, chosen with the mode buttons on the
 * toolbar. The values are saved in the .spe file (and were used as plain
 * ints before this enum): do not change or reorder them.
 *
 **/
enum class EditMode
{
    Brighten = 0, /// Brighten or darken the grey data of the current segment
    Mask = 1,     /// Paint a mask
    Curve = 2,    /// Draw and edit curves
    Lock = 3,     /// Lock or unlock pixels
    Segment = 4,  /// Paint a segment
    Recalc = 5    /// Recalculate pixels from the source images
};

struct ProjectBrushSettings
{
    int size = 0;                     /// Brush size (radius in working pixels)
    int sizeY = 0;                    /// 3D brush extents (kept in the .spe; no control sets them)
    int sizeZ = 0;
    bool square = false;              /// Square brush rather than round
    bool threeD = false;              /// The brush reaches neighbouring slices
    int brightenUp = 0;               /// Brighten mode: added with the left button
    int brightenDown = 0;             /// Brighten mode: removed with the right button
    int brightenSoft = 0;             /// Brighten mode softness
    bool segmentAppliesMasks = false; /// The segment brush also paints the selected mask
    bool segmentAppliesLocks = false; /// The segment brush also locks
};

/**
 *
 * The generation settings that are not per segment: local contrast, the range
 * options, whether hidden masks are locked for generation, and the gradient
 * distances, values and point density. Saved in the .spe. Read and written as
 * one value; the defaults are those of the globals it replaced
 * (applyDefaultSettings() sets the defaults of a new project). Per-pixel
 * helpers take a copy as a parameter.
 *
 **/
struct ProjectGenerationSettings
{
    int lceBoost = 0;               /// Local contrast: boost
    int lceRadius = 0;              /// Local contrast: radius (pixels)
    int lceAdjust = 0;              /// Local contrast: adjustment added after the boost
    bool rangeHardFill = false;     /// Range: hard fill rather than graded
    bool rangeSelectedOnly = false; /// Range: generate the selected slices only
    bool hiddenMasksLocked = false; /// Hidden masks are locked for generation
    int gradientDensity = 0;        /// Gradient: curve points per spline point
    int gradientMinDist = 0;        /// Gradient: distance (pixels) at and below which the minimum value applies
    int gradientMinDistValue = 0;   /// Gradient: value at the minimum distance
    int gradientMaxDist = 0;        /// Gradient: distance (pixels) at and beyond which the maximum value applies
    int gradientMaxDistValue = 0;   /// Gradient: value at the maximum distance
    int radialCentreX = 0;          /// Radial correction: centre x (working pixels)
    int radialCentreY = 0;          /// Radial correction: centre y (working pixels)
    int radialRadius = 5;           /// Radial correction: radius of each sampled ring (pixels)
    int radialAdjust = 0;           /// Radial correction: adjustment added to the correction
};

/**
 *
 * Editing options from the menus: how curve markers are drawn, whether curve
 * shapes are locked, and whether the slice moves after a mask copy. Saved in
 * the .spe. Read and written as one value; the defaults are those of the
 * globals it replaced.
 *
 **/
struct ProjectEditingOptions
{
    bool curveMarkersAsCrosses = false; /// Draw curve markers as crosses rather than squares
    bool curveShapeLocked = false;      /// Dragging a curve marker moves the whole curve
    bool masksMoveForward = false;      /// Go to the next slice after a mask copy
    bool masksMoveBack = false;         /// Go to the previous slice after a mask copy
    bool segmentsLocked = false;        /// No longer used; kept because the .spe stores it
};

/**
 *
 * Project holds the per-project data that used to be SPIERSedit's global
 * variables.
 *
 * Thread safety
 * -------------
 * The data is split into four groups, each guarded by its own QReadWriteLock:
 *
 *   1. files    - file lists, per-file dirty flags, current file
 *   2. objects  - segments, mask settings, curves, output objects and their counts
 *   3. pixels   - image geometry, grey-array images and the mask / lock / dirty buffers
 *   4. view     - zoom, mode, selection, contrast, calibration and metadata
 *
 * Getters return copies (snapshots), so a caller never holds a reference into
 * locked data. Compound edits use the with...() functions, which run a caller
 * function while holding the group's write lock.
 *
 * Lock rules:
 * - The locks are leaf locks: no signal is emitted, and no caller code other
 *   than a with...() function runs, while one is held.
 * - A with...() function must not call back into this Project, emit a signal,
 *   or take the slice cache's mutex. The locks are not recursive, so a call
 *   back into Project deadlocks.
 * - The slice cache's mutex (SliceCache::mutex()) is always taken before any
 *   Project lock, never after one.
 * - A method that needs more than one group takes them in the order above.
 *
 * Pixel buffers: the working buffers of the current slice (masks(), ...) are
 * returned by reference, because the editing code reads and writes them in
 * place, per pixel. They are guarded by pixelBuffersLock(): a function that uses
 * them holds it for the whole operation (one slice), usually through a
 * PixelBuffersLocker as its first statement, and only then takes the
 * references. An accessor called without it counts in
 * unguardedPixelAccesses(), which the tests require to stay at zero. Today
 * only the GUI thread uses the buffers (the 3D preview reads its own copies
 * through the slice cache); the lock is there for work moved off it later.
 *
 * Lock order: the pixel buffers lock, then the slice cache's mutex, then the
 * locks above. The pixel buffers lock is not a leaf lock (it is held across
 * processEvents() and dialogs) and is never taken inside a with...() or
 * update...() function.
 *
 * The slice cache (sliceCache()) has its own recursive mutex, held for a whole
 * load or save; the 3D preview worker reads its project's cache under it.
 *
 * Ownership: Project owns the grey array images and the slice cache (which
 * keeps copies of its own, never the grey array images themselves), and the
 * Segment, Mask, Curve and OutputObject objects in its lists: add...() hands
 * an object to the project. It deletes what its lists hold in clear() and the
 * destructor (which runs on whichever thread lets go of the project last, so
 * these objects' destructors only free memory). An object taken out of a list
 * (take...(), remove...(), or by the function given to with...()) is the
 * caller's to delete.
 *
 * ProjectManager holds the open project in a QSharedPointer (see ProjectPtr),
 * so a worker thread holding a ProjectPtr keeps the project alive after it is
 * closed.
 *
 * The view group (output, display, panel, brush and generation settings, editing options, the selection) is user
 * interface state. It is here for now but must only be written from the GUI
 * thread.
 *
 **/
/**
 *
 * The lock of a project's pixel buffers (masks(), locks(), dirtyPixels(),
 * colourArray(), segmentMap(), greyArrays()). A recursive mutex that knows
 * which thread holds it, so the accessors can check their caller holds it.
 * Recursive because editing operations nest and call processEvents() while
 * they hold it: a click handled meanwhile runs on the same thread and takes
 * it again rather than freezing.
 *
 **/
class PixelBuffersLock
{
public:
    void lock();
    void unlock();
    /// True if the calling thread holds the lock
    bool isHeldByCurrentThread() const;

private:
    QRecursiveMutex m_mutex;                       /// The lock itself
    std::atomic<Qt::HANDLE> m_owner {nullptr};     /// Thread holding it, or null
    int m_depth = 0;                               /// Nesting depth (written by the holder only)
};

class Project : public QObject
{
    Q_OBJECT

public:
    explicit Project(QObject *parent = nullptr);
    ~Project();

    // Prevent copying
    Project(const Project &) = delete;
    Project &operator=(const Project &) = delete;

    // ---- Image Geometry (pixels group) ----

    /// Get the image geometry (a copy, consistent across all its fields)
    ProjectGeometry geometry() const;
    /// Replace the whole image geometry
    void setGeometry(const ProjectGeometry &geometry);
    /// Change some geometry fields in one locked step (see the class lock rules for @p function)
    void updateGeometry(const std::function<void(ProjectGeometry &)> &function);

    // ---- Segment/Mask/Curve/Output Object Accessors (objects group) ----

    /// Get segments list (a snapshot; const so that rearranging it, e.g.
    /// project.segments()[i] = ..., cannot compile and silently change a temporary)
    const QList<Segment *> segments() const;
    /// Empty the segments list in one step and return what it held (the caller deletes them)
    QList<Segment *> takeSegments();
    /// Add segment to list (nullptr is ignored)
    void addSegment(Segment *segment);
    /// Remove segment from list (does not delete: the caller owns it again)
    void removeSegment(Segment *segment);
    /// Run @p function with the segments list under the objects write lock (see the class lock rules);
    /// a segment it adds is the project's, one it takes out the caller's
    void withSegments(const std::function<void(QList<Segment *> &)> &function);

    /// Get mask settings list (a const snapshot, as segments())
    const QList<Mask *> maskSettings() const;
    /// Empty the mask settings list in one step and return what it held (the caller deletes them)
    QList<Mask *> takeMaskSettings();
    /// Add mask to settings list (nullptr is ignored)
    void addMaskSetting(Mask *mask);
    /// Remove mask from settings list (does not delete: the caller owns it again)
    void removeMaskSetting(Mask *mask);
    /// Run @p function with the mask settings list under the objects write lock (see the class lock rules)
    void withMaskSettings(const std::function<void(QList<Mask *> &)> &function);

    /// Get curves list (a const snapshot, as segments())
    const QList<Curve *> curves() const;
    /// Empty the curves list in one step and return what it held (the caller deletes them)
    QList<Curve *> takeCurves();
    /// Add curve to list (nullptr is ignored)
    void addCurve(Curve *curve);
    /// Remove curve from list (does not delete: the caller owns it again)
    void removeCurve(Curve *curve);
    /// Run @p function with the curves list under the objects write lock (see the class lock rules)
    void withCurves(const std::function<void(QList<Curve *> &)> &function);

    /// Get output objects list (a const snapshot, as segments())
    const QList<OutputObject *> outputObjects() const;
    /// Empty the output objects list in one step and return what it held (the caller deletes them)
    QList<OutputObject *> takeOutputObjects();
    /// Remove the output object at @p index and return it for the caller to delete (nullptr when out of range)
    OutputObject *takeOutputObjectAt(int index);
    /// Add output object to list (nullptr is ignored)
    void addOutputObject(OutputObject *obj);
    /// Remove output object from list (does not delete: the caller owns it again)
    void removeOutputObject(OutputObject *obj);

    // ---- File List Accessors (files group) ----

    /// Get the slice list (a copy, consistent across all its fields; const so that
    /// project.slices().files.append(...) cannot compile and silently change a temporary)
    const ProjectSlices slices() const;
    /// Replace the whole slice list (the dirty flags are not changed)
    void setSlices(const ProjectSlices &slices);
    /// Change some slice list fields in one locked step (see the class lock rules for @p function)
    void updateSlices(const std::function<void(ProjectSlices &)> &function);

    /// Get current file index being edited
    int currentFile() const;
    /// Set current file index
    void setCurrentFile(int index);

    /// Get dirty flags for all files
    QList<bool> filesDirty() const;
    /// Get the dirty flag of one file (false for an out-of-range index)
    bool fileDirty(int fileIndex) const;
    /// Set dirty flag for single file (out-of-range indexes are ignored)
    void setFileDirty(int fileIndex, bool dirty);
    /// Clear all dirty flags
    void clearAllDirtyFlags();
    /// One dirty flag per working slice file, all set: every slice is redrawn
    void resetFilesDirty();
    /**
     *
     * The working slices marked by setFileDirty() since the last call: their
     * own contents changed (the live link to SPIERSview sends them).
     * resetFilesDirty() is not among them: it says that how slices are shown
     * or exported changed.
     *
     **/
    QSet<int> takeChangedSlices();

    // ---- Count Accessors (objects group) ----

    /// Get total segment count
    int segmentCount() const;
    /// Set total segment count
    void setSegmentCount(int count);
    /// Add @p delta (negative to remove) to the segment count in one locked step
    void adjustSegmentCount(int delta);

    /// Get total curve count
    int curveCount() const;
    /// Set total curve count
    void setCurveCount(int count);
    /// Add @p delta (negative to remove) to the curve count in one locked step
    void adjustCurveCount(int delta);
    /// A curve identity never given before in this project (run-time only, not saved): the undo history finds curves by it
    int newCurveId();
    /// A mask identity never given before in this project (run-time only, not saved): the undo history finds masks by it
    int newMaskId();
    /// A segment identity never given before in this project (run-time only, not saved): the undo history finds segments by it
    int newSegmentId();
    /// An output object identity never given before in this project (run-time only, not saved): the Output panel finds an object's row by it
    int newOutputObjectId();

    /// Get highest used mask index
    int maxUsedMask() const;
    /// Set highest used mask index
    void setMaxUsedMask(int index);
    /// Add @p delta (negative to remove masks) to the highest used mask index in one locked step
    void adjustMaxUsedMask(int delta);

    /// Get total output object count
    int outputObjectsCount() const;
    /// Set total output object count
    void setOutputObjectsCount(int count);
    /// Add @p delta (negative to remove) to the output object count in one locked step
    void adjustOutputObjectsCount(int delta);

    // ---- Output Settings (view group) ----

    /// The output settings (a copy, consistent across all its fields)
    ProjectOutputSettings outputSettings() const;
    /// Replace all the output settings
    void setOutputSettings(const ProjectOutputSettings &settings);
    /// Change some output settings in one locked step (see the class lock rules for @p function)
    void updateOutputSettings(const std::function<void(ProjectOutputSettings &)> &function);

    // ---- Display Settings (view group) ----

    /// The display settings (a copy, consistent across all its fields)
    ProjectDisplaySettings displaySettings() const;
    /// Replace all the display settings
    void setDisplaySettings(const ProjectDisplaySettings &settings);
    /// Change some display settings in one locked step (see the class lock rules for @p function)
    void updateDisplaySettings(const std::function<void(ProjectDisplaySettings &)> &function);

    // ---- Panel Settings (view group) ----

    /// The panel settings (a copy, consistent across all its fields)
    ProjectPanelSettings panelSettings() const;
    /// Replace all the panel settings
    void setPanelSettings(const ProjectPanelSettings &settings);
    /// Change some panel settings in one locked step (see the class lock rules for @p function)
    void updatePanelSettings(const std::function<void(ProjectPanelSettings &)> &function);

    // ---- Brush Settings (view group) ----

    /// The brush settings (a copy, consistent across all its fields)
    ProjectBrushSettings brushSettings() const;
    /// Replace all the brush settings
    void setBrushSettings(const ProjectBrushSettings &settings);
    /// Change some brush settings in one locked step (see the class lock rules for @p function)
    void updateBrushSettings(const std::function<void(ProjectBrushSettings &)> &function);

    // ---- Generation Settings (view group) ----

    /// The generation settings (a copy, consistent across all its fields)
    ProjectGenerationSettings generationSettings() const;
    /// Replace all the generation settings
    void setGenerationSettings(const ProjectGenerationSettings &settings);
    /// Change some generation settings in one locked step (see the class lock rules for @p function)
    void updateGenerationSettings(const std::function<void(ProjectGenerationSettings &)> &function);

    // ---- Editing Options (view group) ----

    /// The editing options (a copy, consistent across all its fields)
    ProjectEditingOptions editingOptions() const;
    /// Replace all the editing options
    void setEditingOptions(const ProjectEditingOptions &options);
    /// Change some editing options in one locked step (see the class lock rules for @p function)
    void updateEditingOptions(const std::function<void(ProjectEditingOptions &)> &function);

    // ---- Selection (view group, GUI thread writes only) ----
    //
    // What the user has selected, saved in the .spe. Each value changes on its
    // own, so each has its own accessor; a function that reads one several
    // times and does not change it reads it once.

    /// Get the current editing mode
    EditMode currentMode() const;
    /// Set the current editing mode
    void setCurrentMode(EditMode mode);

    /// Get the segment the left mouse button paints with (-1 none)
    int currentSegment() const;
    /// Set the segment the left mouse button paints with
    void setCurrentSegment(int index);

    /// Get the segment the right mouse button paints with (negative: none)
    int currentRightSegment() const;
    /// Set the segment the right mouse button paints with
    void setCurrentRightSegment(int index);

    /// Get the mask the left mouse button paints with
    int selectedMask() const;
    /// Set the mask the left mouse button paints with
    void setSelectedMask(int index);

    /// Get the mask the right mouse button paints with
    int selectedRightMask() const;
    /// Set the mask the right mouse button paints with
    void setSelectedRightMask(int index);

    /// Get the selected curve (-1 none)
    int selectedCurve() const;
    /// Set the selected curve
    void setSelectedCurve(int index);

    // ---- Change Tracking (GUI thread; one flag at a time, each under the view lock) ----

    /// Masks changed since the slice was last written to disk
    bool masksDirty() const;
    /// Set whether masks changed since the slice was last written to disk
    void setMasksDirty(bool dirty);

    /// Locks changed since the slice was last written to disk
    bool locksDirty() const;
    /// Set whether locks changed since the slice was last written to disk
    void setLocksDirty(bool dirty);

    /// Curves changed since the project was last saved
    bool curvesDirty() const;
    /// Set whether curves changed since the project was last saved
    void setCurvesDirty(bool dirty);

    /// Masks changed since the last undo step was stored
    bool masksUndoDirty() const;
    /// Set whether masks changed since the last undo step was stored
    void setMasksUndoDirty(bool dirty);

    /// Locks changed since the last undo step was stored
    bool locksUndoDirty() const;
    /// Set whether locks changed since the last undo step was stored
    void setLocksUndoDirty(bool dirty);

    /// Curves changed since the last undo step was stored
    bool curvesUndoDirty() const;
    /// Set whether curves changed since the last undo step was stored
    void setCurvesUndoDirty(bool dirty);


    // ---- Pixel Buffers (by reference; hold pixelBuffersLock(), see the class notes) ----

    /// The lock of the pixel buffers below
    PixelBuffersLock &pixelBuffersLock();
    /// Pixel buffer accessor calls, in any project, made without the lock held
    static int unguardedPixelAccesses();

    // ---- Editor activity (any thread may ask) ----

    /// True while the user is painting (a mouse stroke, or a 3D brush running):
    /// background work, such as the 3D preview's rebuild, waits until it ends
    bool editorBusy() const;
    /// The mouse went down (true) or up (false) on the editor. Not counted: a
    /// press after a release that never arrived simply starts a new stroke
    void setMouseStrokeActive(bool active);
    /// Start a stretch of editor work that is not a mouse stroke (these nest)
    void beginEditorWork();
    /// End what beginEditorWork() started
    void endEditorWork();
    /// Set unguardedPixelAccesses() back to zero
    static void resetUnguardedPixelAccesses();

    /**
     *
     * Layout of the per-slice pixel buffers (x, y in working image pixels,
     * y = 0 the top row). They do not all use the same row order or width:
     * - masks(): 1 byte a pixel, rows bottom first: (fheight - 1 - y) * fwidth + x.
     * - locks(): 2 bytes a pixel, rows bottom first: ((fheight - 1 - y) * fwidth + x) * 2;
     *   the lock brush writes the first byte (255 locked, 0 not).
     * - greyArrays(): one 8-bit QImage per segment, rows top first, stride fwidth4
     *   (fwidth rounded up to a multiple of 4): y * fwidth4 + x.
     * - dirtyPixels() and segmentMap(): 1 entry a pixel, rows top first: y * fwidth + x.
     * - doMaskLocking() returns its own lock array: 1 byte a pixel, rows top first.
     * Code that copies part of a buffer (ThreeDStroke::pack()) must follow each layout.
     *
     **/
    /// Mask index of every working-image pixel of the current slice (bottom row first; see the layout above)
    QByteArray &masks();
    /// Lock flag of every working-image pixel of the current slice (2 bytes a pixel, bottom row first)
    QByteArray &locks();
    /// Per-pixel stroke buffer of the brighten/recalc brushes (top row first; cleared when a stroke ends)
    QByteArray &dirtyPixels();
    /// Colour (or grey) source image of the current slice, at source resolution
    QImage &colourArray();
    /// Segment shown at each working-image pixel by the last threshold image (-1 for none)
    QVector<int> &segmentMap();
    /// Grey array image per segment for the current slice (top row first, stride fwidth4). Project owns the images:
    /// code that removes one from the list deletes it
    QList<QImage *> &greyArrays();
    /// The slice cache (guarded by its own mutex, SliceCache::mutex())
    SliceCache &sliceCache();
    /// Writes the working slice files in the background (see SliceWriter for the rules)
    SliceWriter &sliceWriter();

    /// Undo and redo history (by reference; GUI thread only, no lock)
    ProjectUndoHistory &undoHistory();

    // ---- Calibration Accessors (view group) ----

    /// Get pixels per millimeter
    double pixPerMM() const;
    /// Set pixels per millimeter
    void setPixPerMM(double pix);

    /// Get slices per millimeter
    double slicePerMM() const;
    /// Set slices per millimeter
    void setSlicePerMM(double slice);

    // ---- Metadata Accessors (view group) ----

    /// Get project notes
    QString notes() const;
    /// Set project notes
    void setNotes(const QString &notes);

    /// Get file notes (entered in the File > New / Import dialog; also shown in the recent files list)
    QString fileNotes() const;
    /// Set file notes
    void setFileNotes(const QString &notes);

    /// Get the legacy sample array (raw bytes carried through from older project files)
    QByteArray sampleArray() const;
    /// Set the legacy sample array
    void setSampleArray(const QByteArray &data);
    /// Get the number of 4-byte entries of the sample array stored in the .spe file
    int sampleArraySize() const;
    /// Set the number of 4-byte sample array entries
    void setSampleArraySize(int size);

    /// Get the machine learning feature list, as stored in the .spe file
    QByteArray mlFeatureList() const;
    /// Set the machine learning feature list read from the .spe file
    void setMlFeatureList(const QByteArray &features);
    /// Whether the user chose to go on without the file @p path, which could not be read: it is never written until it is read again
    bool fileUnreadable(const QString &path) const;
    /// Marks @p path as unreadable (the user went on without it) or, once read, readable again
    void setFileUnreadable(const QString &path, bool unreadable);
    /// The files marked unreadable (cleaned paths, as fileUnreadable() keys them)
    QSet<QString> unreadableFiles() const;
    /// Get the .spe chunks this build does not know but keeps (safe to copy), to write back on saving
    QList<SpeChunk> keptSpeChunks() const;
    /// Set the unknown .spe chunks to keep
    void setKeptSpeChunks(const QList<SpeChunk> &chunks);
    /// The checks of the project's files that have run, as saved in the .spe (including checks this build does not know)
    QList<ProjectHealthCheck> healthChecks() const;
    /// Set the checks of the project's files that have run
    void setHealthChecks(const QList<ProjectHealthCheck> &checks);

    /// Get the machine learning settings, as stored in the .spe file
    ProjectMLSettings mlSettings() const;
    /// Set the machine learning settings
    void setMlSettings(const ProjectMLSettings &settings);

    /// Get the window layout (docks and toolbars, QMainWindow::saveState()) saved in the .spe file; empty if none
    QByteArray windowLayout() const;
    /// Set the window layout
    void setWindowLayout(const QByteArray &layout);

    /// Get settings file name (relative)
    QString settingsFileName() const;
    /// Set settings file name
    void setSettingsFileName(const QString &filename);

    /// Get full settings file path
    QString fullSettingsFileName() const;
    /// Set full settings file path
    void setFullSettingsFileName(const QString &filename);

    // ---- Project Lifecycle ----

    /// Clear all project data to empty/null state (safe for reuse); deletes the grey array images and the
    /// segments, masks, curves and output objects
    void clear();

    /// Check if project has data
    bool isEmpty() const;

signals:
    /// Emitted when project data changes
    void projectChanged();

private:
    /// clear() under every lock, handing over the objects (deleted by clear() once the locks are let go of)
    void clearLocked(QList<Segment *> *segments, QList<Mask *> *maskSettings, QList<Curve *> *curves, QList<OutputObject *> *outputObjects);

    // ---- Locks, in acquisition order (see the class comment) ----

    mutable QReadWriteLock m_filesLock;   /// Guards the files group
    mutable QReadWriteLock m_objectsLock; /// Guards the objects group
    mutable QReadWriteLock m_pixelsLock;  /// Guards the pixels group
    mutable QReadWriteLock m_viewLock;    /// Guards the view group

    // ---- Files group ----

    /// Slice list
    ProjectSlices m_slices;
    /// Dirty flags for each slice file (true if needs re-rendering)
    QList<bool> m_filesDirty;
    QSet<int> m_changedSlices; /// See takeChangedSlices()
    /// Current slice being edited (index into Files list)
    int m_currentFile;

    // ---- Objects group ----

    /// Segment objects with metadata
    QList<Segment *> m_segments;
    /// Mask settings objects
    QList<Mask *> m_maskSettings;
    /// Curve annotation objects
    QList<Curve *> m_curves;
    /// 3D output objects for export
    QList<OutputObject *> m_outputObjects;
    /// Total number of segments
    int m_segmentCount;
    /// Total number of curves
    int m_curveCount;
    /// The identity newCurveId() gives next
    int m_nextCurveId = 0;
    /// The identity newMaskId() gives next
    int m_nextMaskId = 0;
    /// The identity newSegmentId() gives next
    int m_nextSegmentId = 0;
    /// The identity newOutputObjectId() gives next
    int m_nextOutputObjectId = 0;
    /// Highest mask index in use
    int m_maxUsedMask;
    /// Total number of output objects
    int m_outputObjectsCount;

    // ---- Pixels group ----

    /// Image geometry
    ProjectGeometry m_geometry;
    /// Mask index per working-image pixel (current slice)
    QByteArray m_masks;
    /// Lock flag per working-image pixel (current slice)
    QByteArray m_locks;
    /// Brush stroke buffer per working-image pixel
    QByteArray m_dirtyPixels;
    /// Source image of the current slice
    QImage m_colourArray;
    /// Grey array image per segment for the current slice (owned)
    QList<QImage *> m_greyArrays;
    /// Recently used slices kept in memory (owned)
    SliceCache *m_sliceCache;
    ProjectUndoHistory m_undoHistory;             /// GUI thread only; deletes its steps with the project
    SliceWriter *m_sliceWriter;                   /// Owned; flushed by clear() and the destructor
    /// Guards the pixel buffers (see the class notes)
    static std::atomic<int> s_unguardedAccesses; /// Pixel buffer accessor calls, in any project, made without the lock held
    PixelBuffersLock m_pixelBuffersLock;
    std::atomic<bool> m_mouseStroke {false};      /// See setMouseStrokeActive()
    std::atomic<int> m_editorWork {0};            /// Depth of beginEditorWork() calls
    /// Count a pixel buffer accessor call made without the lock held
    void notePixelAccess() const;
    /// Segment per working-image pixel from the last threshold image
    QVector<int> m_segmentMap;

    // ---- View group ----

    ProjectOutputSettings m_outputSettings;
    ProjectDisplaySettings m_displaySettings;
    ProjectPanelSettings m_panelSettings;
    ProjectBrushSettings m_brushSettings;
    ProjectGenerationSettings m_generationSettings;
    ProjectEditingOptions m_editingOptions;

    /// Current editing mode (0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc)
    EditMode m_currentMode;
    /// Segment the left mouse button paints with
    int m_currentSegment;
    /// Segment the right mouse button paints with (CurrentRSegment)
    int m_currentRightSegment;
    /// Mask the left mouse button paints with (SelectedMask)
    int m_selectedMask;
    /// Mask the right mouse button paints with (SelectedRMask)
    int m_selectedRightMask;
    /// Selected curve (SelectedCurve)
    int m_selectedCurve;
    /// Masks changed since the slice was last written to disk (MasksDirty)
    bool m_masksDirty;
    /// Locks changed since the slice was last written to disk (LocksDirty)
    bool m_locksDirty;
    /// Curves changed since the project was last saved (CurvesDirty)
    bool m_curvesDirty;
    /// Masks changed since the last undo step was stored (MasksUndoDirty)
    bool m_masksUndoDirty;
    /// Locks changed since the last undo step was stored (LocksUndoDirty)
    bool m_locksUndoDirty;
    /// Curves changed since the last undo step was stored (CurvesUndoDirty)
    bool m_curvesUndoDirty;
    /// Pixels per millimeter calibration
    double m_pixPerMM;
    /// Slices per millimeter calibration
    double m_slicePerMM;
    /// Project notes/description
    QString m_notes;
    /// File notes from the File > New / Import dialog
    QString m_fileNotes;
    /// Legacy sample array bytes
    QByteArray m_sampleArray;
    /// Number of 4-byte sample array entries written to the .spe file
    int m_sampleArraySize;
    /// Machine learning feature list read from the .spe file, handed to the ML code after loading
    QByteArray m_mlFeatureList;
    /// Machine learning settings saved in the .spe file
    ProjectMLSettings m_mlSettings;
    /// Unknown .spe chunks marked safe to copy, written back on saving
    QList<SpeChunk> m_keptSpeChunks;
    /// The checks of the project's files that have run (saved in the .spe)
    QList<ProjectHealthCheck> m_healthChecks;
    /// Files the user went on without when they could not be read (cleaned paths): never written until read again
    QSet<QString> m_unreadableFiles;
    /// Window layout saved in the .spe file
    QByteArray m_windowLayout;
    /// Current project settings file name (relative)
    QString m_settingsFileName;
    /// Full path to current project settings file
    QString m_fullSettingsFileName;
};

/// Shared handle to a project. Holding one keeps the project alive after ProjectManager closes it.
typedef QSharedPointer<Project> ProjectPtr;

#endif // PROJECT_H
