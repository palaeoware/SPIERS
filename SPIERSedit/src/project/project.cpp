/**
 * @file
 * Implementation: Project data encapsulation class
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
#include "project/outputobject.h"
#include "project/project.h"
#include "project/segment.h"
#include "project/slicecache.h"
#include "project/slicewriter.h"

#include <QDir>
#include <QMutexLocker>
#include <QReadLocker>
#include <QThread>
#include <QWriteLocker>

#include <utility>

/**
 *
 * Constructor: defaults match the initial values of the matching globals.
 *
 **/
Project::Project(QObject *parent)
    : QObject(parent),
      m_currentFile(0),
      m_segmentCount(0),
      m_curveCount(0),
      m_maxUsedMask(-1),
      m_outputObjectsCount(0),
      m_currentMode(EditMode::Brighten),
      m_currentSegment(-1),
      m_currentRightSegment(0),
      m_selectedMask(0),
      m_selectedRightMask(0),
      m_selectedCurve(0),
      m_masksDirty(false),
      m_locksDirty(false),
      m_curvesDirty(false),
      m_masksUndoDirty(false),
      m_locksUndoDirty(false),
      m_curvesUndoDirty(false),
      m_pixPerMM(1.0),
      m_slicePerMM(1.0),
      m_sampleArraySize(0),
      m_sliceCache(new SliceCache),
      m_sliceWriter(new SliceWriter)
{
}

/**
 *
 * Destructor: deletes the grey array images, the slice cache and the
 * segments, masks, curves and output objects (through clear()).
 *
 **/
Project::~Project()
{
    clear();
    delete m_sliceWriter; // writes whatever is still queued
    delete m_sliceCache;
}

// ---- Image Geometry (pixels group) ----

ProjectGeometry Project::geometry() const
{
    QReadLocker locker(&m_pixelsLock);
    return m_geometry;
}

void Project::setGeometry(const ProjectGeometry &geometry)
{
    QWriteLocker locker(&m_pixelsLock);
    m_geometry = geometry;
}

void Project::updateGeometry(const std::function<void(ProjectGeometry &)> &function)
{
    QWriteLocker locker(&m_pixelsLock);
    function(m_geometry);
}

// ---- Segment/Mask/Curve/Output Object Accessors (objects group) ----

const QList<Segment *> Project::segments() const
{
    QReadLocker locker(&m_objectsLock);
    return m_segments;
}

QList<Segment *> Project::takeSegments()
{
    QWriteLocker locker(&m_objectsLock);
    QList<Segment *> taken;
    taken.swap(m_segments);
    return taken;
}

void Project::addSegment(Segment *segment)
{
    if (segment == nullptr)
    {
        return;
    }
    QWriteLocker locker(&m_objectsLock);
    m_segments.append(segment);
}

void Project::removeSegment(Segment *segment)
{
    QWriteLocker locker(&m_objectsLock);
    m_segments.removeAll(segment);
}

void Project::withSegments(const std::function<void(QList<Segment *> &)> &function)
{
    QWriteLocker locker(&m_objectsLock);
    function(m_segments);
}

const QList<Mask *> Project::maskSettings() const
{
    QReadLocker locker(&m_objectsLock);
    return m_maskSettings;
}

QList<Mask *> Project::takeMaskSettings()
{
    QWriteLocker locker(&m_objectsLock);
    QList<Mask *> taken;
    taken.swap(m_maskSettings);
    return taken;
}

void Project::addMaskSetting(Mask *mask)
{
    if (mask == nullptr)
    {
        return;
    }
    QWriteLocker locker(&m_objectsLock);
    m_maskSettings.append(mask);
}

void Project::removeMaskSetting(Mask *mask)
{
    QWriteLocker locker(&m_objectsLock);
    m_maskSettings.removeAll(mask);
}

void Project::withMaskSettings(const std::function<void(QList<Mask *> &)> &function)
{
    QWriteLocker locker(&m_objectsLock);
    function(m_maskSettings);
}

const QList<Curve *> Project::curves() const
{
    QReadLocker locker(&m_objectsLock);
    return m_curves;
}

QList<Curve *> Project::takeCurves()
{
    QWriteLocker locker(&m_objectsLock);
    QList<Curve *> taken;
    taken.swap(m_curves);
    return taken;
}

void Project::addCurve(Curve *curve)
{
    if (curve == nullptr)
    {
        return;
    }
    QWriteLocker locker(&m_objectsLock);
    m_curves.append(curve);
}

void Project::removeCurve(Curve *curve)
{
    QWriteLocker locker(&m_objectsLock);
    m_curves.removeAll(curve);
}

void Project::withCurves(const std::function<void(QList<Curve *> &)> &function)
{
    QWriteLocker locker(&m_objectsLock);
    function(m_curves);
}

const QList<OutputObject *> Project::outputObjects() const
{
    QReadLocker locker(&m_objectsLock);
    return m_outputObjects;
}

QList<OutputObject *> Project::takeOutputObjects()
{
    QWriteLocker locker(&m_objectsLock);
    QList<OutputObject *> taken;
    taken.swap(m_outputObjects);
    return taken;
}

OutputObject *Project::takeOutputObjectAt(int index)
{
    QWriteLocker locker(&m_objectsLock);
    if (index < 0 || index >= m_outputObjects.count())
    {
        return nullptr;
    }
    return m_outputObjects.takeAt(index);
}

void Project::addOutputObject(OutputObject *obj)
{
    if (obj == nullptr)
    {
        return;
    }
    QWriteLocker locker(&m_objectsLock);
    m_outputObjects.append(obj);
}

void Project::removeOutputObject(OutputObject *obj)
{
    QWriteLocker locker(&m_objectsLock);
    m_outputObjects.removeAll(obj);
}

// ---- File List Accessors (files group) ----

const ProjectSlices Project::slices() const
{
    QReadLocker locker(&m_filesLock);
    return m_slices;
}

void Project::setSlices(const ProjectSlices &slices)
{
    QWriteLocker locker(&m_filesLock);
    m_slices = slices;
}

void Project::updateSlices(const std::function<void(ProjectSlices &)> &function)
{
    QWriteLocker locker(&m_filesLock);
    function(m_slices);
}

int Project::currentFile() const
{
    QReadLocker locker(&m_filesLock);
    return m_currentFile;
}

void Project::setCurrentFile(int index)
{
    QWriteLocker locker(&m_filesLock);
    m_currentFile = index;
}

QList<bool> Project::filesDirty() const
{
    QReadLocker locker(&m_filesLock);
    return m_filesDirty;
}

bool Project::fileDirty(int fileIndex) const
{
    QReadLocker locker(&m_filesLock);
    return fileIndex >= 0 && fileIndex < m_filesDirty.size() && m_filesDirty.at(fileIndex);
}

void Project::setFileDirty(int fileIndex, bool dirty)
{
    QWriteLocker locker(&m_filesLock);
    if (fileIndex >= 0 && fileIndex < m_filesDirty.size())
    {
        m_filesDirty[fileIndex] = dirty;
        if (dirty) m_changedSlices.insert(fileIndex);
    }
}

QSet<int> Project::takeChangedSlices()
{
    QWriteLocker locker(&m_filesLock);
    return std::exchange(m_changedSlices, {});
}

void Project::clearAllDirtyFlags()
{
    QWriteLocker locker(&m_filesLock);
    m_filesDirty.fill(false);
}

void Project::resetFilesDirty()
{
    QWriteLocker locker(&m_filesLock);
    m_filesDirty.clear();
    m_filesDirty.reserve(m_slices.files.count());
    for (int i = 0; i < m_slices.files.count(); ++i)
    {
        m_filesDirty.append(true);
    }
}

// ---- Count Accessors (objects group) ----

int Project::segmentCount() const
{
    QReadLocker locker(&m_objectsLock);
    return m_segmentCount;
}

void Project::setSegmentCount(int count)
{
    QWriteLocker locker(&m_objectsLock);
    m_segmentCount = count;
}

void Project::adjustSegmentCount(int delta)
{
    QWriteLocker locker(&m_objectsLock);
    m_segmentCount += delta;
}

int Project::curveCount() const
{
    QReadLocker locker(&m_objectsLock);
    return m_curveCount;
}

void Project::setCurveCount(int count)
{
    QWriteLocker locker(&m_objectsLock);
    m_curveCount = count;
}

void Project::adjustCurveCount(int delta)
{
    QWriteLocker locker(&m_objectsLock);
    m_curveCount += delta;
}

int Project::newCurveId()
{
    QWriteLocker locker(&m_objectsLock);
    return m_nextCurveId++;
}

int Project::newMaskId()
{
    QWriteLocker locker(&m_objectsLock);
    return m_nextMaskId++;
}

int Project::newSegmentId()
{
    QWriteLocker locker(&m_objectsLock);
    return m_nextSegmentId++;
}

int Project::newOutputObjectId()
{
    QWriteLocker locker(&m_objectsLock);
    return m_nextOutputObjectId++;
}

int Project::maxUsedMask() const
{
    QReadLocker locker(&m_objectsLock);
    return m_maxUsedMask;
}

void Project::setMaxUsedMask(int index)
{
    QWriteLocker locker(&m_objectsLock);
    m_maxUsedMask = index;
}

void Project::adjustMaxUsedMask(int delta)
{
    QWriteLocker locker(&m_objectsLock);
    m_maxUsedMask += delta;
}

int Project::outputObjectsCount() const
{
    QReadLocker locker(&m_objectsLock);
    return m_outputObjectsCount;
}

void Project::setOutputObjectsCount(int count)
{
    QWriteLocker locker(&m_objectsLock);
    m_outputObjectsCount = count;
}

void Project::adjustOutputObjectsCount(int delta)
{
    QWriteLocker locker(&m_objectsLock);
    m_outputObjectsCount += delta;
}

// ---- Output Settings (view group) ----

ProjectOutputSettings Project::outputSettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_outputSettings;
}

void Project::setOutputSettings(const ProjectOutputSettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_outputSettings = settings;
}

void Project::updateOutputSettings(const std::function<void(ProjectOutputSettings &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_outputSettings);
}

// ---- Display Settings (view group) ----

ProjectDisplaySettings Project::displaySettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_displaySettings;
}

void Project::setDisplaySettings(const ProjectDisplaySettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_displaySettings = settings;
}

void Project::updateDisplaySettings(const std::function<void(ProjectDisplaySettings &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_displaySettings);
}

// ---- Panel Settings (view group) ----

ProjectPanelSettings Project::panelSettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_panelSettings;
}

void Project::setPanelSettings(const ProjectPanelSettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_panelSettings = settings;
}

void Project::updatePanelSettings(const std::function<void(ProjectPanelSettings &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_panelSettings);
}

// ---- Brush Settings (view group) ----

ProjectBrushSettings Project::brushSettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_brushSettings;
}

void Project::setBrushSettings(const ProjectBrushSettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_brushSettings = settings;
}

void Project::updateBrushSettings(const std::function<void(ProjectBrushSettings &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_brushSettings);
}

// ---- Generation Settings (view group) ----

ProjectGenerationSettings Project::generationSettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_generationSettings;
}

void Project::setGenerationSettings(const ProjectGenerationSettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_generationSettings = settings;
}

void Project::updateGenerationSettings(const std::function<void(ProjectGenerationSettings &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_generationSettings);
}

// ---- Editing Options (view group) ----

ProjectEditingOptions Project::editingOptions() const
{
    QReadLocker locker(&m_viewLock);
    return m_editingOptions;
}

void Project::setEditingOptions(const ProjectEditingOptions &options)
{
    QWriteLocker locker(&m_viewLock);
    m_editingOptions = options;
}

void Project::updateEditingOptions(const std::function<void(ProjectEditingOptions &)> &function)
{
    QWriteLocker locker(&m_viewLock);
    function(m_editingOptions);
}

// ---- Selection (view group) ----

EditMode Project::currentMode() const
{
    QReadLocker locker(&m_viewLock);
    return m_currentMode;
}

void Project::setCurrentMode(EditMode mode)
{
    QWriteLocker locker(&m_viewLock);
    m_currentMode = mode;
}

int Project::currentSegment() const
{
    QReadLocker locker(&m_viewLock);
    return m_currentSegment;
}

void Project::setCurrentSegment(int index)
{
    QWriteLocker locker(&m_viewLock);
    m_currentSegment = index;
}

int Project::currentRightSegment() const
{
    QReadLocker locker(&m_viewLock);
    return m_currentRightSegment;
}

void Project::setCurrentRightSegment(int index)
{
    QWriteLocker locker(&m_viewLock);
    m_currentRightSegment = index;
}

int Project::selectedMask() const
{
    QReadLocker locker(&m_viewLock);
    return m_selectedMask;
}

void Project::setSelectedMask(int index)
{
    QWriteLocker locker(&m_viewLock);
    m_selectedMask = index;
}

int Project::selectedRightMask() const
{
    QReadLocker locker(&m_viewLock);
    return m_selectedRightMask;
}

void Project::setSelectedRightMask(int index)
{
    QWriteLocker locker(&m_viewLock);
    m_selectedRightMask = index;
}

int Project::selectedCurve() const
{
    QReadLocker locker(&m_viewLock);
    return m_selectedCurve;
}

void Project::setSelectedCurve(int index)
{
    QWriteLocker locker(&m_viewLock);
    m_selectedCurve = index;
}

bool Project::masksDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_masksDirty;
}

void Project::setMasksDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_masksDirty = dirty;
}

bool Project::locksDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_locksDirty;
}

void Project::setLocksDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_locksDirty = dirty;
}

bool Project::curvesDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_curvesDirty;
}

void Project::setCurvesDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_curvesDirty = dirty;
}

bool Project::masksUndoDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_masksUndoDirty;
}

void Project::setMasksUndoDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_masksUndoDirty = dirty;
}

bool Project::locksUndoDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_locksUndoDirty;
}

void Project::setLocksUndoDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_locksUndoDirty = dirty;
}

bool Project::curvesUndoDirty() const
{
    QReadLocker locker(&m_viewLock);
    return m_curvesUndoDirty;
}

void Project::setCurvesUndoDirty(bool dirty)
{
    QWriteLocker locker(&m_viewLock);
    m_curvesUndoDirty = dirty;
}

// ---- Pixel Buffers (by reference; hold pixelBuffersLock()) ----

std::atomic<int> Project::s_unguardedAccesses {0};

void PixelBuffersLock::lock()
{
    m_mutex.lock();
    if (m_depth++ == 0) m_owner.store(QThread::currentThreadId());
}

void PixelBuffersLock::unlock()
{
    if (--m_depth == 0) m_owner.store(nullptr);
    m_mutex.unlock();
}

bool PixelBuffersLock::isHeldByCurrentThread() const
{
    return m_owner.load() == QThread::currentThreadId();
}

PixelBuffersLock &Project::pixelBuffersLock()
{
    return m_pixelBuffersLock;
}

int Project::unguardedPixelAccesses()
{
    return s_unguardedAccesses.load();
}

void Project::resetUnguardedPixelAccesses()
{
    s_unguardedAccesses.store(0);
}

bool Project::editorBusy() const
{
    return m_mouseStroke.load() || m_editorWork.load() > 0;
}

void Project::setMouseStrokeActive(bool active)
{
    m_mouseStroke.store(active);
}

void Project::beginEditorWork()
{
    m_editorWork.fetch_add(1);
}

void Project::endEditorWork()
{
    m_editorWork.fetch_sub(1);
}

/**
 *
 * Count an accessor call made without the pixel buffers lock held.
 *
 **/
void Project::notePixelAccess() const
{
    if (!m_pixelBuffersLock.isHeldByCurrentThread()) s_unguardedAccesses++;
}

QByteArray &Project::masks()
{
    notePixelAccess();
    return m_masks;
}

QByteArray &Project::locks()
{
    notePixelAccess();
    return m_locks;
}

QByteArray &Project::dirtyPixels()
{
    notePixelAccess();
    return m_dirtyPixels;
}

QImage &Project::colourArray()
{
    notePixelAccess();
    return m_colourArray;
}

QVector<int> &Project::segmentMap()
{
    notePixelAccess();
    return m_segmentMap;
}

QList<QImage *> &Project::greyArrays()
{
    notePixelAccess();
    return m_greyArrays;
}

SliceCache &Project::sliceCache()
{
    return *m_sliceCache;
}

SliceWriter &Project::sliceWriter()
{
    return *m_sliceWriter;
}

ProjectUndoHistory &Project::undoHistory()
{
    return m_undoHistory;
}

// ---- Calibration Accessors (view group) ----

double Project::pixPerMM() const
{
    QReadLocker locker(&m_viewLock);
    return m_pixPerMM;
}

void Project::setPixPerMM(double pix)
{
    QWriteLocker locker(&m_viewLock);
    m_pixPerMM = pix;
}

double Project::slicePerMM() const
{
    QReadLocker locker(&m_viewLock);
    return m_slicePerMM;
}

void Project::setSlicePerMM(double slice)
{
    QWriteLocker locker(&m_viewLock);
    m_slicePerMM = slice;
}

// ---- Metadata Accessors (view group) ----

QString Project::notes() const
{
    QReadLocker locker(&m_viewLock);
    return m_notes;
}

void Project::setNotes(const QString &notes)
{
    QWriteLocker locker(&m_viewLock);
    m_notes = notes;
}

QString Project::fileNotes() const
{
    QReadLocker locker(&m_viewLock);
    return m_fileNotes;
}

void Project::setFileNotes(const QString &notes)
{
    QWriteLocker locker(&m_viewLock);
    m_fileNotes = notes;
}

QByteArray Project::sampleArray() const
{
    QReadLocker locker(&m_viewLock);
    return m_sampleArray;
}

void Project::setSampleArray(const QByteArray &data)
{
    QWriteLocker locker(&m_viewLock);
    m_sampleArray = data;
}

int Project::sampleArraySize() const
{
    QReadLocker locker(&m_viewLock);
    return m_sampleArraySize;
}

void Project::setSampleArraySize(int size)
{
    QWriteLocker locker(&m_viewLock);
    m_sampleArraySize = size;
}

QByteArray Project::mlFeatureList() const
{
    QReadLocker locker(&m_viewLock);
    return m_mlFeatureList;
}

void Project::setMlFeatureList(const QByteArray &features)
{
    QWriteLocker locker(&m_viewLock);
    m_mlFeatureList = features;
}

/// @p path as the unreadable files are keyed: forward slashes, cleaned, and on Windows lower case
static QString unreadableKey(const QString &path)
{
    QString key = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    key = key.toLower();
#endif
    return key;
}

bool Project::fileUnreadable(const QString &path) const
{
    QReadLocker locker(&m_viewLock);
    return m_unreadableFiles.contains(unreadableKey(path));
}

void Project::setFileUnreadable(const QString &path, bool unreadable)
{
    QWriteLocker locker(&m_viewLock);
    if (unreadable)
    {
        m_unreadableFiles.insert(unreadableKey(path));
    }
    else
    {
        m_unreadableFiles.remove(unreadableKey(path));
    }
}

QSet<QString> Project::unreadableFiles() const
{
    QReadLocker locker(&m_viewLock);
    return m_unreadableFiles;
}

QList<SpeChunk> Project::keptSpeChunks() const
{
    QReadLocker locker(&m_viewLock);
    return m_keptSpeChunks;
}

void Project::setKeptSpeChunks(const QList<SpeChunk> &chunks)
{
    QWriteLocker locker(&m_viewLock);
    m_keptSpeChunks = chunks;
}

QList<ProjectHealthCheck> Project::healthChecks() const
{
    QReadLocker locker(&m_viewLock);
    return m_healthChecks;
}

void Project::setHealthChecks(const QList<ProjectHealthCheck> &checks)
{
    QWriteLocker locker(&m_viewLock);
    m_healthChecks = checks;
}

ProjectMLSettings Project::mlSettings() const
{
    QReadLocker locker(&m_viewLock);
    return m_mlSettings;
}

void Project::setMlSettings(const ProjectMLSettings &settings)
{
    QWriteLocker locker(&m_viewLock);
    m_mlSettings = settings;
}

QByteArray Project::windowLayout() const
{
    QReadLocker locker(&m_viewLock);
    return m_windowLayout;
}

void Project::setWindowLayout(const QByteArray &layout)
{
    QWriteLocker locker(&m_viewLock);
    m_windowLayout = layout;
}

QString Project::settingsFileName() const
{
    QReadLocker locker(&m_viewLock);
    return m_settingsFileName;
}

void Project::setSettingsFileName(const QString &filename)
{
    QWriteLocker locker(&m_viewLock);
    m_settingsFileName = filename;
}

QString Project::fullSettingsFileName() const
{
    QReadLocker locker(&m_viewLock);
    return m_fullSettingsFileName;
}

void Project::setFullSettingsFileName(const QString &filename)
{
    QWriteLocker locker(&m_viewLock);
    m_fullSettingsFileName = filename;
}

// ---- Project Lifecycle ----

/**
 *
 * Reset everything to the constructor defaults. Takes all four locks in the
 * documented order. Deletes the grey array images; segments, masks, curves and output
 * objects are only removed from the lists, since Project does not own them.
 *
 **/
void Project::clear()
{
    // Queued slice writes belong to the files being let go of: finish them first
    m_sliceWriter->flush();
    // The objects are deleted once every lock is let go of
    QList<Segment *> segments;
    QList<Mask *> maskSettings;
    QList<Curve *> curves;
    QList<OutputObject *> outputObjects;
    clearLocked(&segments, &maskSettings, &curves, &outputObjects);
    qDeleteAll(segments);
    qDeleteAll(maskSettings);
    qDeleteAll(curves);
    qDeleteAll(outputObjects);
}

void Project::clearLocked(QList<Segment *> *segments, QList<Mask *> *maskSettings, QList<Curve *> *curves, QList<OutputObject *> *outputObjects)
{
    // In the documented order: pixel buffers, slice cache, then Project's own
    QMutexLocker<PixelBuffersLock> pixelBuffersLocker(&m_pixelBuffersLock);
    QMutexLocker<QRecursiveMutex> cacheLocker(&m_sliceCache->mutex());
    QWriteLocker filesLocker(&m_filesLock);
    QWriteLocker objectsLocker(&m_objectsLock);
    QWriteLocker pixelsLocker(&m_pixelsLock);
    QWriteLocker viewLocker(&m_viewLock);

    m_slices = ProjectSlices();
    m_changedSlices.clear();
    m_filesDirty.clear();
    m_currentFile = 0;

    segments->swap(m_segments);
    maskSettings->swap(m_maskSettings);
    curves->swap(m_curves);
    outputObjects->swap(m_outputObjects);
    m_segmentCount = 0;
    m_curveCount = 0;
    m_maxUsedMask = -1;
    m_outputObjectsCount = 0;

    qDeleteAll(m_greyArrays);
    m_greyArrays.clear();
    m_sliceCache->clear();
    m_geometry = ProjectGeometry();
    m_outputSettings = ProjectOutputSettings();
    m_displaySettings = ProjectDisplaySettings();
    m_panelSettings = ProjectPanelSettings();
    m_brushSettings = ProjectBrushSettings();
    m_generationSettings = ProjectGenerationSettings();
    m_editingOptions = ProjectEditingOptions();
    m_masks.clear();
    m_locks.clear();
    m_dirtyPixels.clear();
    m_colourArray = QImage();
    m_segmentMap.clear();

    m_currentMode = EditMode::Brighten;
    m_currentSegment = -1;
    m_currentRightSegment = 0;
    m_selectedMask = 0;
    m_selectedRightMask = 0;
    m_selectedCurve = 0;
    m_masksDirty = false;
    m_locksDirty = false;
    m_curvesDirty = false;
    m_masksUndoDirty = false;
    m_locksUndoDirty = false;
    m_curvesUndoDirty = false;
    m_pixPerMM = 1.0;
    m_slicePerMM = 1.0;
    m_notes.clear();
    m_fileNotes.clear();
    m_sampleArray.clear();
    m_sampleArraySize = 0;
    m_mlFeatureList.clear();
    m_keptSpeChunks.clear();
    m_healthChecks.clear();
    m_unreadableFiles.clear();
    m_mlSettings = ProjectMLSettings();
    m_windowLayout.clear();
    m_undoHistory.clear();
    m_undoHistory.setStoringSuppressed(false);
    m_settingsFileName.clear();
    m_fullSettingsFileName.clear();
}

/**
 *
 * True when there are no files, segments or grey array images. Takes the read locks
 * in the documented order.
 *
 **/
bool Project::isEmpty() const
{
    QReadLocker filesLocker(&m_filesLock);
    QReadLocker objectsLocker(&m_objectsLock);
    QReadLocker pixelsLocker(&m_pixelsLock);
    return m_slices.files.isEmpty() && m_segments.isEmpty() && m_greyArrays.isEmpty();
}
