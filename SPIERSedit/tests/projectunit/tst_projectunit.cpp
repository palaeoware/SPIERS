/**
 * @file
 * Source: Unit tests for the Project and ProjectManager classes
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

/**
 *
 * These tests pin down the contract of Project and ProjectManager. A test
 * marked with QEXPECT_FAIL describes behaviour the code does not meet yet;
 * when a fix lands it reports XPASS and fails, which is the cue to remove the
 * QEXPECT_FAIL.
 *
 **/

#include "app/appsettings.h"
#include "app/failurereport.h"
#include "io/spe/speformat.h"
#include "project/curve.h"
#include "app/guistate.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "project/segment.h"

#include <QAtomicInt>
#include <QBuffer>
#include <QCoreApplication>
#include <QPointer>
#include <QImage>
#include <QList>
#include <QSet>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QTimeZone>
#include <QtConcurrent>

namespace {

/**
 *
 * Real objects for the list tests: the project deletes what its lists hold.
 * Their constructors take a project (for their Id and list place), so a
 * throwaway manager opens one meanwhile (no test that calls this has a
 * manager of its own).
 *
 **/
template <typename T>
QList<T *> newObjects(int count)
{
    ProjectManager manager;
    manager.newProject(QStringList());
    QList<T *> objects;
    for (int i = 0; i < count; i++) objects.append(new T(*manager.currentProject(), QString::number(i + 1)));
    return objects;
}

/// One real object, as newObjects()
template <typename T>
T *newObject()
{
    return newObjects<T>(1).first();
}

/// Set the working file list and give each file a set dirty flag, as File > New does
void setFileList(Project &project, const QStringList &files)
{
    project.updateSlices([&files](ProjectSlices &slices)
    {
        slices.files = files;
        slices.fileCount = files.count();
    });
    project.resetFilesDirty();
}

}

class TestProjectUnit : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    // Project
    void projectDefaults();
    void scalarSettersRoundTrip();
    void listGettersReturnSnapshots();
    void addAndRemoveObjects();
    void newOutputObjectHasNoHotkey();
    void cacheFailuresInABatchWarnOnce();
    void curveIdsAreNeverReused();
    void maskAndSegmentIdsAreNeverReused();
    void takeEmptiesTheList();
    void nullObjectsAreIgnored();
    void fileListsRoundTrip();
    void filesDirtyFollowsFileList();
    void greyArraysAreOwned();
    void pixelBuffersAreLiveReferences();
    void pixelBufferAccessWithoutTheLockIsCounted();
    void clearRestoresDefaults();
    void concurrentAddsAreAllKept();
    void concurrentScalarAccessIsConsistent();
    void withSegmentsEditsAreAtomic();
    void geometryIsReadAsOneValue();
    void outputSettingsAreReadAsOneValue();
    void displaySettingsAreReadAsOneValue();
    void panelSettingsAreReadAsOneValue();
    void selectionDefaultsAndReset();
    void mlFeatureListDefaultsAndReset();
    void dirtyFlagsDefaultsAndReset();
    void undoHistoryMovesStepsAndCountsMemory();
    void undoHistoryRevisionCountsEveryChange();
    void appSettingsLoadAndSave();
    void appSettingsRecentFiles();
    void guiStateValues();
    void brushSettingsAreReadAsOneValue();
    void generationSettingsAreReadAsOneValue();
    void editingOptionsAreReadAsOneValue();
    void lockGroupsWorkTogetherUnderLoad();

    // ProjectManager
    void managerStartsWithoutProject();
    void managerConstructedInstanceIsSingleton();
    void newProjectStoresFiles();
    void projectOpenedEmittedOnce();
    void replacingProjectEmitsClosedThenOpened();
    void signalReceiversCanCallBackIntoManager();
    void destructorEmitsNothing();
    void closedProjectIsDeletedWhenUnused();
    void workerKeepsClosedProjectAlive();
    void closeProjectEmitsClosed();
    void delegatesWithoutProject();

    // The .spe chunk area (io/spe/speformat)
    void speChunkAreaIsWrittenOnlyWithChunks();
    void speChunksSafeToCopyAreKeptOthersSkipped();
    void speChunkAreaCutShortKeepsTheRest();
    void speChunkLongerThanTheFileIsIgnored();
    void speFileWithoutChunksClearsKeptChunks();
    void speHealthChecksChunkIsWrittenOnlyWithChecks();
    void speHealthChecksAreReadAndNeverKeptAsChunks();
};

/**
 *
 * A small but whole SpeData: two slices, a segment, a mask, a curve with
 * points, no output objects.
 *
 **/
static SpeData sampleSpeData()
{
    SpeData data;
    data.version = SPEFILEVERSION;
    data.settingsFileName = QStringLiteral("chunks");
    data.fileCount = 2;
    data.files = {QStringLiteral("C:/data/s0.bmp"), QStringLiteral("C:/data/s1.bmp")};
    data.stretches = {0.0, 1.0};
    data.notes = QStringLiteral("notes");
    data.segmentCount = 1;
    data.segments.append(SpeSegment());
    data.segments[0].name = QStringLiteral("Bone");
    data.maxUsedMask = 0;
    data.masks.append(SpeMask());
    data.masks[0].name = QStringLiteral("Mask");
    data.curveCount = 1;
    SpeCurve curve;
    curve.name = QStringLiteral("Outline");
    PointList points;
    points.count = 1;
    points.x.append(2.0);
    points.y.append(3.0);
    curve.points = {points, PointList()};
    data.curves.append(curve);
    return data;
}

/// @p data as a .spe file
static QByteArray speBytes(const SpeData &data)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QDataStream out(&buffer);
    setUpSpeStream(out);
    writeSpe(out, data);
    return bytes;
}

/// The .spe file @p bytes read over a default SpeData
static SpeData readSpeBytes(const QByteArray &bytes)
{
    QByteArray copy = bytes;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    QDataStream in(&buffer);
    setUpSpeStream(in);
    SpeData data;
    int version = 0;
    if (readSpeHeader(in, version))
    {
        data.version = version;
        readSpe(in, data);
    }
    return data;
}

/// A chunk of @p id holding @p text
static SpeChunk chunk(quint32 id, const char *text)
{
    SpeChunk made;
    made.id = id;
    made.payload = QByteArray(text);
    return made;
}

/// Whether @p left and @p right hold the same chunks in the same order
static bool sameChunks(const QList<SpeChunk> &left, const QList<SpeChunk> &right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (int i = 0; i < left.size(); i++)
    {
        if (left[i].id != right[i].id || left[i].payload != right[i].payload)
        {
            return false;
        }
    }
    return true;
}

void TestProjectUnit::initTestCase()
{
    // QSignalSpy needs the type registered to record projectOpened(ProjectPtr).
    qRegisterMetaType<ProjectPtr>();
}

void TestProjectUnit::cleanup()
{
    // Run any deleteLater() from ProjectManager so each test starts clean.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// ---------------------------------------------------------------------------
// Project
// ---------------------------------------------------------------------------

void TestProjectUnit::projectDefaults()
{
    Project project;
    QCOMPARE(project.currentFile(), 0);
    QCOMPARE(project.segmentCount(), 0);
    QCOMPARE(project.curveCount(), 0);
    QCOMPARE(project.maxUsedMask(), -1);
    QCOMPARE(project.outputObjectsCount(), 0);
    QCOMPARE(project.displaySettings().zoom, 1.0);
    QCOMPARE(project.currentMode(), EditMode::Brighten);
    QCOMPARE(project.currentSegment(), -1);
    QCOMPARE(project.displaySettings().transparency, 255);
    QCOMPARE(project.displaySettings().contrastMin, 0);
    QCOMPARE(project.displaySettings().contrastMax, 255);
    QCOMPARE(project.pixPerMM(), 1.0);
    QCOMPARE(project.slicePerMM(), 1.0);
    QVERIFY(project.notes().isEmpty());
    QVERIFY(project.fileNotes().isEmpty());
    QVERIFY(project.sampleArray().isEmpty());
    QCOMPARE(project.sampleArraySize(), 0);
    QVERIFY(project.slices().files.isEmpty());
    QVERIFY(project.segments().isEmpty());
    QVERIFY(project.isEmpty());
}

void TestProjectUnit::scalarSettersRoundTrip()
{
    Project project;
    project.setCurrentFile(7);
    project.setSegmentCount(3);
    project.setCurveCount(4);
    project.setMaxUsedMask(5);
    project.setOutputObjectsCount(6);
    project.updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.zoom = 2.5;
        display.transparency = 128;
        display.contrastMin = 10;
        display.contrastMax = 200;
    });
    project.setCurrentMode(EditMode::Segment);
    project.setCurrentSegment(2);
    project.setPixPerMM(12.5);
    project.setSlicePerMM(3.25);
    project.setNotes(QStringLiteral("notes"));
    project.setFileNotes(QStringLiteral("file notes"));
    project.setSampleArray(QByteArray("samples!"));
    project.setSampleArraySize(2);
    project.setSettingsFileName(QStringLiteral("name"));
    project.setFullSettingsFileName(QStringLiteral("/path/name.spe"));
    project.masks() = QByteArray("mask");
    project.locks() = QByteArray("lock");
    project.dirtyPixels() = QByteArray("dirty");

    QCOMPARE(project.currentFile(), 7);
    QCOMPARE(project.segmentCount(), 3);
    project.adjustSegmentCount(2);
    QCOMPARE(project.segmentCount(), 5);
    project.adjustSegmentCount(-4);
    QCOMPARE(project.segmentCount(), 1);
    QCOMPARE(project.curveCount(), 4);
    project.adjustCurveCount(3);
    QCOMPARE(project.curveCount(), 7);
    project.adjustCurveCount(-7);
    QCOMPARE(project.curveCount(), 0);
    QCOMPARE(project.maxUsedMask(), 5);
    project.adjustMaxUsedMask(1);
    QCOMPARE(project.maxUsedMask(), 6);
    project.adjustMaxUsedMask(-6);
    QCOMPARE(project.maxUsedMask(), 0);
    QCOMPARE(project.outputObjectsCount(), 6);
    project.adjustOutputObjectsCount(-2);
    QCOMPARE(project.outputObjectsCount(), 4);
    QCOMPARE(project.displaySettings().zoom, 2.5);
    QCOMPARE(project.currentMode(), EditMode::Segment);
    QCOMPARE(project.currentSegment(), 2);
    QCOMPARE(project.displaySettings().transparency, 128);
    QCOMPARE(project.displaySettings().contrastMin, 10);
    QCOMPARE(project.displaySettings().contrastMax, 200);
    QCOMPARE(project.pixPerMM(), 12.5);
    QCOMPARE(project.slicePerMM(), 3.25);
    QCOMPARE(project.notes(), QStringLiteral("notes"));
    QCOMPARE(project.fileNotes(), QStringLiteral("file notes"));
    QCOMPARE(project.sampleArray(), QByteArray("samples!"));
    QCOMPARE(project.sampleArraySize(), 2);
    QCOMPARE(project.settingsFileName(), QStringLiteral("name"));
    QCOMPARE(project.fullSettingsFileName(), QStringLiteral("/path/name.spe"));
    QCOMPARE(project.masks(), QByteArray("mask"));
    QCOMPARE(project.locks(), QByteArray("lock"));
    QCOMPARE(project.dirtyPixels(), QByteArray("dirty"));
}

void TestProjectUnit::listGettersReturnSnapshots()
{
    Project project;
    project.addSegment(newObject<Segment>());
    const QList<Segment *> snapshot = project.segments();
    project.addSegment(newObject<Segment>());
    QCOMPARE(snapshot.count(), 1);
    QCOMPARE(project.segments().count(), 2);
}

/// Each new curve identity differs from every one given before in the project
void TestProjectUnit::curveIdsAreNeverReused()
{
    Project project;
    QSet<int> ids;
    for (int i = 0; i < 100; i++) ids.insert(project.newCurveId());
    QCOMPARE(ids.count(), 100);
}

/// Each new mask and segment identity differs from every one given before in the project, and each new
/// Mask or Segment takes one
void TestProjectUnit::maskAndSegmentIdsAreNeverReused()
{
    Project project;
    QSet<int> maskIds;
    QSet<int> segmentIds;
    for (int i = 0; i < 100; i++)
    {
        maskIds.insert(project.newMaskId());
        segmentIds.insert(project.newSegmentId());
    }
    QCOMPARE(maskIds.count(), 100);
    QCOMPARE(segmentIds.count(), 100);

    const QList<Mask *> masks = newObjects<Mask>(3);
    const QList<Segment *> segments = newObjects<Segment>(3);
    QSet<int> made;
    for (const Mask *mask : masks) made.insert(mask->id);
    QCOMPARE(made.count(), 3);
    made.clear();
    for (const Segment *segment : segments) made.insert(segment->id);
    QCOMPARE(made.count(), 3);
    qDeleteAll(masks);
    qDeleteAll(segments);
}

/**
 *
 * A new output object has no hotkey (0), so a random byte is never saved in
 * the .spe or the SPV export. The memory it takes is first filled with
 * other bytes, as a heap that has been used would be.
 *
 **/
void TestProjectUnit::newOutputObjectHasNoHotkey()
{
    ProjectManager manager;
    manager.newProject(QStringList());
    for (int round = 0; round < 20; round++)
    {
        void *used = ::operator new (sizeof(OutputObject));
        memset(used, 0xAB, sizeof(OutputObject));
        ::operator delete (used);
        OutputObject *object = new OutputObject(*requireProject(), QStringLiteral("Object"));
        const int key = object->key;
        delete object;
        QCOMPARE(key, 0);
    }
}

void TestProjectUnit::addAndRemoveObjects()
{
    Project project;
    Segment *segment1 = newObject<Segment>();
    Segment *segment2 = newObject<Segment>();
    Mask *mask = newObject<Mask>();
    Curve *curve = newObject<Curve>();
    OutputObject *object = newObject<OutputObject>();
    project.addSegment(segment1);
    project.addSegment(segment2);
    project.addMaskSetting(mask);
    project.addCurve(curve);
    project.addOutputObject(object);
    QCOMPARE(project.segments().count(), 2);
    QCOMPARE(project.maskSettings().count(), 1);
    QCOMPARE(project.curves().count(), 1);
    QCOMPARE(project.outputObjects().count(), 1);
    QVERIFY(!project.isEmpty());

    project.removeSegment(segment1);
    project.removeMaskSetting(mask);
    project.removeCurve(curve);
    project.removeOutputObject(object);
    QCOMPARE(project.segments(), QList<Segment *> {segment2});
    QVERIFY(project.maskSettings().isEmpty());
    QVERIFY(project.curves().isEmpty());
    QVERIFY(project.outputObjects().isEmpty());
    // Removed objects are the caller's again
    delete segment1;
    delete mask;
    delete curve;
    delete object;
}

void TestProjectUnit::takeEmptiesTheList()
{
    Project project;
    const QList<Segment *> segments = newObjects<Segment>(2);
    for (Segment *segment : segments) project.addSegment(segment);
    const QList<Segment *> taken = project.takeSegments();
    QCOMPARE(taken, segments);
    QVERIFY(project.segments().isEmpty());
    QVERIFY(project.takeSegments().isEmpty());
    qDeleteAll(taken); // taken objects are the caller's

    Mask *mask = newObject<Mask>();
    project.addMaskSetting(mask);
    QCOMPARE(project.takeMaskSettings(), QList<Mask *> {mask});
    QVERIFY(project.maskSettings().isEmpty());
    delete mask;

    Curve *curve = newObject<Curve>();
    project.addCurve(curve);
    QCOMPARE(project.takeCurves(), QList<Curve *> {curve});
    QVERIFY(project.curves().isEmpty());
    delete curve;

    const QList<OutputObject *> objects = newObjects<OutputObject>(2);
    project.addOutputObject(objects[0]);
    project.addOutputObject(objects[1]);
    QCOMPARE(project.takeOutputObjectAt(0), objects[0]);
    QCOMPARE(project.takeOutputObjectAt(1), static_cast<OutputObject *>(nullptr));
    QCOMPARE(project.takeOutputObjectAt(-1), static_cast<OutputObject *>(nullptr));
    QCOMPARE(project.takeOutputObjects(), QList<OutputObject *> {objects[1]});
    QVERIFY(project.outputObjects().isEmpty());
    qDeleteAll(objects);
}

void TestProjectUnit::nullObjectsAreIgnored()
{
    Project project;
    project.addSegment(nullptr);
    project.addMaskSetting(nullptr);
    project.addCurve(nullptr);
    project.addOutputObject(nullptr);
    QVERIFY(project.segments().isEmpty());
    QVERIFY(project.maskSettings().isEmpty());
    QVERIFY(project.curves().isEmpty());
    QVERIFY(project.outputObjects().isEmpty());
}

void TestProjectUnit::fileListsRoundTrip()
{
    Project project;
    const QStringList files = {QStringLiteral("a.png"), QStringLiteral("b.png")};
    const QStringList fullFiles = {QStringLiteral("/data/a.png"), QStringLiteral("/data/b.png")};
    ProjectSlices slices;
    slices.files = files;
    slices.fullFiles = fullFiles;
    slices.fileCount = 2;
    slices.zsparsity = 3;
    slices.fullStretches = {1.0, 2.5, 4.0};
    slices.stretches = {1.0, 4.0};
    project.setSlices(slices);
    QCOMPARE(project.slices().files, files);
    QCOMPARE(project.slices().fullFiles, fullFiles);
    QCOMPARE(project.slices().fileCount, 2);
    QCOMPARE(project.slices().zsparsity, 3);
    QCOMPARE(project.slices().fullStretches, QList<double>({1.0, 2.5, 4.0}));
    QCOMPARE(project.slices().stretches, QList<double>({1.0, 4.0}));
    // Setting the slice list leaves the dirty flags alone.
    QVERIFY(project.filesDirty().isEmpty());
    QVERIFY(!project.isEmpty());
}

void TestProjectUnit::filesDirtyFollowsFileList()
{
    Project project;
    setFileList(project, {QStringLiteral("a.png"), QStringLiteral("b.png"), QStringLiteral("c.png")});
    // One flag per file, all set.
    QCOMPARE(project.filesDirty(), QList<bool>({true, true, true}));
    project.clearAllDirtyFlags();
    project.setFileDirty(1, true);
    QCOMPARE(project.filesDirty(), QList<bool>({false, true, false}));
    project.setFileDirty(3, true); // out of range: ignored
    QCOMPARE(project.filesDirty().count(), 3);
    QVERIFY(project.fileDirty(1));
    QVERIFY(!project.fileDirty(0));
    QVERIFY(!project.fileDirty(3)); // out of range: false
    QVERIFY(!project.fileDirty(-1));

    // A new file list resizes the flags.
    setFileList(project, {QStringLiteral("a.png")});
    QCOMPARE(project.filesDirty(), QList<bool>({true}));
}

namespace {

/// Grey images whose pixel buffers have been released, counted by releaseCounted()
int releasedImages = 0;

void releaseCounted(void *buffer)
{
    delete[] static_cast<uchar *>(buffer);
    releasedImages++;
}

/// A heap image whose release releaseCounted() counts
QImage *countedImage(int size)
{
    uchar *buffer = new uchar[size * size]();
    return new QImage(buffer, size, size, size, QImage::Format_Grayscale8, releaseCounted, buffer);
}

}

void TestProjectUnit::greyArraysAreOwned()
{
    // Project owns its grey array images (the slice cache keeps copies of its
    // own): clear() and the destructor delete them.
    releasedImages = 0;
    {
        Project project;
        QList<QImage *> &greyArrays = project.greyArrays();
        greyArrays.append(countedImage(4));
        greyArrays.append(nullptr);
        project.greyArrays()[1] = countedImage(2);
        QCOMPARE(greyArrays.count(), 2);
        QCOMPARE(greyArrays.at(1)->width(), 2);
        QVERIFY(!project.isEmpty());
        project.clear();
        QVERIFY(greyArrays.isEmpty());
        QCOMPARE(releasedImages, 2);
        greyArrays.append(countedImage(3));
        greyArrays.append(nullptr);
    }
    QCOMPARE(releasedImages, 3);
}

/**
 *
 * The pixel buffers are edited in place: a reference taken once must see later
 * writes made through another reference, and clear() must empty them.
 *
 **/
void TestProjectUnit::pixelBufferAccessWithoutTheLockIsCounted()
{
    Project project;
    Project::resetUnguardedPixelAccesses();

    project.masks();
    project.greyArrays();
    QCOMPARE(Project::unguardedPixelAccesses(), 2);

    {
        QMutexLocker<PixelBuffersLock> locker(&project.pixelBuffersLock());
        QVERIFY(project.pixelBuffersLock().isHeldByCurrentThread());
        {
            // Recursive: a nested holder on the same thread, then released
            QMutexLocker<PixelBuffersLock> nested(&project.pixelBuffersLock());
            project.locks();
        }
        QVERIFY(project.pixelBuffersLock().isHeldByCurrentThread());
        project.dirtyPixels();
        project.colourArray();
        project.segmentMap();
        QCOMPARE(Project::unguardedPixelAccesses(), 2);

        // Another thread does not hold it just because this one does
        bool heldThere = true;
        QThread *other = QThread::create([&project, &heldThere]()
        {
            heldThere = project.pixelBuffersLock().isHeldByCurrentThread();
            project.masks();
        });
        other->start();
        QVERIFY(other->wait(5000));
        delete other;
        QVERIFY(!heldThere);
        QCOMPARE(Project::unguardedPixelAccesses(), 3);
    }
    QVERIFY(!project.pixelBuffersLock().isHeldByCurrentThread());
    Project::resetUnguardedPixelAccesses();
}

void TestProjectUnit::pixelBuffersAreLiveReferences()
{
    Project project;
    QByteArray &masks = project.masks();
    masks.fill('\0', 4);
    project.masks()[2] = 7;
    QCOMPARE(masks.at(2), char(7));
    QCOMPARE(&project.masks(), &masks);
    project.locks() = QByteArray("lock");
    project.dirtyPixels() = QByteArray("dirty");
    project.colourArray() = QImage(2, 2, QImage::Format_RGB32);
    project.segmentMap() = {1, -1};
    project.clear();
    QVERIFY(masks.isEmpty());
    QVERIFY(project.locks().isEmpty());
    QVERIFY(project.dirtyPixels().isEmpty());
    QVERIFY(project.colourArray().isNull());
    QVERIFY(project.segmentMap().isEmpty());
}

void TestProjectUnit::clearRestoresDefaults()
{
    Project project;
    setFileList(project, {QStringLiteral("a.png")});
    project.addSegment(newObject<Segment>());
    project.setCurrentFile(3);
    project.setSegmentCount(2);
    project.setMaxUsedMask(4);
    project.setOutputObjectsCount(3);
    project.updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.transparency = 10;
    });
    project.setFileNotes(QStringLiteral("file notes"));
    project.setSampleArray(QByteArray("samples!"));
    project.setSampleArraySize(2);
    project.clear();
    QVERIFY(project.fileNotes().isEmpty());
    QVERIFY(project.sampleArray().isEmpty());
    QCOMPARE(project.sampleArraySize(), 0);
    QVERIFY(project.isEmpty());
    QCOMPARE(project.currentFile(), 0);
    QCOMPARE(project.segmentCount(), 0);
    QCOMPARE(project.maxUsedMask(), -1);
    QCOMPARE(project.outputObjectsCount(), 0);
    QCOMPARE(project.displaySettings().transparency, 255);
}

void TestProjectUnit::concurrentAddsAreAllKept()
{
    Project project;
    const int threads = 8;
    const int perThread = 2000;
    QList<int> workers;
    for (int i = 0; i < threads; i++)
    {
        workers.append(i);
    }
    const QList<Segment *> segments = newObjects<Segment>(threads * perThread);
    QtConcurrent::blockingMap(workers, [&project, &segments, perThread](int worker)
    {
        for (int i = 0; i < perThread; i++)
        {
            project.addSegment(segments[worker * perThread + i]);
            project.segments();
        }
    });
    QCOMPARE(project.segments().count(), threads * perThread);
}

void TestProjectUnit::concurrentScalarAccessIsConsistent()
{
    Project project;
    QAtomicInt badReads(0);
    QList<int> workers = {0, 1, 2, 3, 4, 5, 6, 7};
    QtConcurrent::blockingMap(workers, [&project, &badReads](int worker)
    {
        for (int i = 0; i < 20000; i++)
        {
            if (worker % 2 == 0)
            {
                project.setCurrentFile(i % 100);
                project.setNotes(QStringLiteral("note %1").arg(i % 100));
            }
            else
            {
                const int value = project.currentFile();
                if (value < 0 || value >= 100)
                {
                    badReads.fetchAndAddRelaxed(1);
                }
                if (!project.notes().isEmpty() && !project.notes().startsWith(QStringLiteral("note ")))
                {
                    badReads.fetchAndAddRelaxed(1);
                }
            }
        }
    });
    QCOMPARE(badReads.loadRelaxed(), 0);
}

void TestProjectUnit::withSegmentsEditsAreAtomic()
{
    // Writers add segments in pairs inside one withSegments() call; readers
    // keep reading until every writer is done, and must never see an odd
    // count, which they would if a pair were split.
    Project project;
    QAtomicInt oddCounts(0);
    QAtomicInt writersRunning(4);
    QAtomicInt reads(0);
    QList<int> workers = {0, 1, 2, 3, 4, 5, 6, 7};
    const QList<Segment *> made = newObjects<Segment>(4 * 2000 * 2); // 2000 pairs for each of the 4 writers
    QtConcurrent::blockingMap(workers, [&project, &made, &oddCounts, &writersRunning, &reads](int worker)
    {
        if (worker % 2 == 0)
        {
            const int first = worker / 2 * 2000 * 2;
            for (int i = 0; i < 2000; i++)
            {
                project.withSegments([&made, first, i](QList<Segment *> &segments)
                {
                    segments.append(made[first + i * 2]);
                    QThread::yieldCurrentThread(); // widen the window a reader would need to see half an edit
                    segments.append(made[first + i * 2 + 1]);
                });
            }
            writersRunning.fetchAndSubRelaxed(1);
        }
        else
        {
            while (writersRunning.loadRelaxed() > 0)
            {
                if (project.segments().count() % 2 != 0)
                {
                    oddCounts.fetchAndAddRelaxed(1);
                }
                reads.fetchAndAddRelaxed(1);
            }
        }
    });
    QVERIFY(reads.loadRelaxed() > 0);
    QCOMPARE(oddCounts.loadRelaxed(), 0);
    QCOMPARE(project.segments().count(), 4 * 2000 * 2);
}

void TestProjectUnit::outputSettingsAreReadAsOneValue()
{
    Project project;
    QCOMPARE(project.outputSettings().firstOutputFile, 0);
    QCOMPARE(project.outputSettings().lastOutputFile, 0);
    QCOMPARE(project.outputSettings().xyDownsample, 0);
    QCOMPARE(project.outputSettings().mirroring, false);

    ProjectOutputSettings settings;
    settings.firstOutputFile = 2;
    settings.lastOutputFile = 9;
    settings.maxTriangles = 4000;
    settings.mirroring = true;
    settings.pixelSensitivity = 3;
    settings.xyDownsample = 2;
    settings.zDownsample = 4;
    project.setOutputSettings(settings);
    project.updateOutputSettings([](ProjectOutputSettings &output)
    {
        output.lastOutputFile = 10;
    });
    const ProjectOutputSettings read = project.outputSettings();
    QCOMPARE(read.firstOutputFile, 2);
    QCOMPARE(read.lastOutputFile, 10);
    QCOMPARE(read.maxTriangles, 4000);
    QCOMPARE(read.mirroring, true);
    QCOMPARE(read.pixelSensitivity, 3);
    QCOMPARE(read.xyDownsample, 2);
    QCOMPARE(read.zDownsample, 4);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.outputSettings().lastOutputFile, 0);
    QCOMPARE(project.outputSettings().mirroring, false);
}

void TestProjectUnit::displaySettingsAreReadAsOneValue()
{
    Project project;
    const ProjectDisplaySettings defaults = project.displaySettings();
    QCOMPARE(defaults.zoom, 1.0);
    QCOMPARE(defaults.transparency, 255);
    QCOMPARE(defaults.lastTransparency, 255);
    QCOMPARE(defaults.contrastMin, 0);
    QCOMPARE(defaults.contrastMax, 255);
    QCOMPARE(defaults.showThreshold, false);
    QCOMPARE(defaults.showSlicePosition, false);
    QCOMPARE(defaults.skewDown, 0.0);

    ProjectDisplaySettings settings;
    settings.zoom = 2.5;
    settings.transparency = 7;
    settings.lastTransparency = 3;
    settings.contrastMin = 20;
    settings.contrastMax = 200;
    settings.showThreshold = true;
    settings.showMasks = true;
    settings.showSegments = true;
    settings.showSlicePosition = true;
    settings.skewDown = 1.5;
    settings.skewLeft = -2.25;
    settings.yaw = 12.5;
    settings.pitch = -3.25;
    settings.roll = 7.75;
    project.setDisplaySettings(settings);
    project.updateDisplaySettings([](ProjectDisplaySettings &display)
    {
        display.transparency = 15;
    });
    const ProjectDisplaySettings read = project.displaySettings();
    QCOMPARE(read.zoom, 2.5);
    QCOMPARE(read.transparency, 15);
    QCOMPARE(read.lastTransparency, 3);
    QCOMPARE(read.contrastMin, 20);
    QCOMPARE(read.contrastMax, 200);
    QCOMPARE(read.showThreshold, true);
    QCOMPARE(read.showMasks, true);
    QCOMPARE(read.showSegments, true);
    QCOMPARE(read.showSlicePosition, true);
    QCOMPARE(read.skewDown, 1.5);
    QCOMPARE(read.skewLeft, -2.25);
    QCOMPARE(read.yaw, 12.5);
    QCOMPARE(read.pitch, -3.25);
    QCOMPARE(read.roll, 7.75);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.displaySettings().zoom, 1.0);
    QCOMPARE(project.displaySettings().showMasks, false);
    QCOMPARE(project.displaySettings().yaw, 0.0);
}

void TestProjectUnit::panelSettingsAreReadAsOneValue()
{
    Project project;
    const ProjectPanelSettings defaults = project.panelSettings();
    QCOMPARE(defaults.showToolbox, false);
    QCOMPARE(defaults.show3DPreview, false);
    QCOMPARE(defaults.histogramSelectedOnly, false);

    ProjectPanelSettings settings;
    settings.showToolbox = true;
    settings.showSliceSelector = true;
    settings.showGeneration = true;
    settings.showMasks = true;
    settings.showSegments = true;
    settings.showCurves = true;
    settings.showOutput = true;
    settings.showHistogram = true;
    settings.histogramSelectedOnly = true;
    settings.showInfo = true;
    settings.show3DPreview = true;
    project.setPanelSettings(settings);
    project.updatePanelSettings([](ProjectPanelSettings &panels)
    {
        panels.showCurves = false;
    });
    const ProjectPanelSettings read = project.panelSettings();
    QCOMPARE(read.showToolbox, true);
    QCOMPARE(read.showSliceSelector, true);
    QCOMPARE(read.showGeneration, true);
    QCOMPARE(read.showMasks, true);
    QCOMPARE(read.showSegments, true);
    QCOMPARE(read.showCurves, false);
    QCOMPARE(read.showOutput, true);
    QCOMPARE(read.showHistogram, true);
    QCOMPARE(read.histogramSelectedOnly, true);
    QCOMPARE(read.showInfo, true);
    QCOMPARE(read.show3DPreview, true);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.panelSettings().showToolbox, false);
    QCOMPARE(project.panelSettings().show3DPreview, false);
}

void TestProjectUnit::selectionDefaultsAndReset()
{
    Project project;
    QCOMPARE(project.currentMode(), EditMode::Brighten);
    QCOMPARE(project.currentSegment(), -1);
    QCOMPARE(project.currentRightSegment(), 0);
    QCOMPARE(project.selectedMask(), 0);
    QCOMPARE(project.selectedRightMask(), 0);
    QCOMPARE(project.selectedCurve(), 0);

    project.setCurrentMode(EditMode::Lock);
    project.setCurrentSegment(1);
    project.setCurrentRightSegment(2);
    project.setSelectedMask(4);
    project.setSelectedRightMask(5);
    project.setSelectedCurve(6);
    QCOMPARE(project.currentMode(), EditMode::Lock);
    QCOMPARE(project.currentSegment(), 1);
    QCOMPARE(project.currentRightSegment(), 2);
    QCOMPARE(project.selectedMask(), 4);
    QCOMPARE(project.selectedRightMask(), 5);
    QCOMPARE(project.selectedCurve(), 6);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.currentMode(), EditMode::Brighten);
    QCOMPARE(project.currentSegment(), -1);
    QCOMPARE(project.currentRightSegment(), 0);
    QCOMPARE(project.selectedMask(), 0);
    QCOMPARE(project.selectedRightMask(), 0);
    QCOMPARE(project.selectedCurve(), 0);
}

void TestProjectUnit::mlFeatureListDefaultsAndReset()
{
    Project project;
    QVERIFY(project.mlFeatureList().isEmpty());

    const QByteArray features("two features");
    project.setMlFeatureList(features);
    QCOMPARE(project.mlFeatureList(), features);

    // A cleared project has no feature list
    project.clear();
    QVERIFY(project.mlFeatureList().isEmpty());
}

void TestProjectUnit::dirtyFlagsDefaultsAndReset()
{
    Project project;
    auto flags = [&project]()
    {
        return QList<bool>() << project.masksDirty() << project.locksDirty() << project.curvesDirty()
               << project.masksUndoDirty() << project.locksUndoDirty() << project.curvesUndoDirty();
    };
    QCOMPARE(flags(), QList<bool>({false, false, false, false, false, false}));

    // Each flag is set on its own
    project.setMasksDirty(true);
    QCOMPARE(flags(), QList<bool>({true, false, false, false, false, false}));
    project.setLocksUndoDirty(true);
    QCOMPARE(flags(), QList<bool>({true, false, false, false, true, false}));
    project.setLocksDirty(true);
    project.setCurvesDirty(true);
    project.setMasksUndoDirty(true);
    project.setCurvesUndoDirty(true);
    QCOMPARE(flags(), QList<bool>({true, true, true, true, true, true}));
    project.setMasksDirty(false);
    QCOMPARE(flags(), QList<bool>({false, true, true, true, true, true}));

    // A cleared project has nothing to save or store for undo
    project.clear();
    QCOMPARE(flags(), QList<bool>({false, false, false, false, false, false}));
}

/**
 *
 * The undo history without real steps (UndoEvent needs the whole program):
 * null steps still show the order, the moves between the lists, the
 * memory counting (each step's data plus STEP_OVERHEAD, given back exactly
 * when it is deleted) and the trim to a memory limit.
 *
 **/
/**
 *
 * The undo history panel redraws when revision() changes: every change to
 * the lists must change it, and reading must not.
 *
 **/
void TestProjectUnit::undoHistoryRevisionCountsEveryChange()
{
    ProjectUndoHistory history;
    quint64 revision = history.revision();
    auto changed = [&history, &revision]()
    {
        const bool different = history.revision() != revision;
        revision = history.revision();
        return different;
    };
    history.addUndo(ProjectUndoHistory::Step(), 10);
    QVERIFY(changed());
    history.addUndo(ProjectUndoHistory::Step(), 10);
    history.addUndo(ProjectUndoHistory::Step(), 10);
    history.addUndo(ProjectUndoHistory::Step(), 10);
    QVERIFY(changed());
    history.moveNewestUndoToRedo();
    QVERIFY(changed());
    history.moveNewestRedoToUndo();
    QVERIFY(changed());
    history.deleteOldestUndo();
    QVERIFY(changed());
    history.trimToMemoryLimit(-1);
    QVERIFY(changed());
    history.trimToMemoryLimit(-1); // nothing left to drop
    QVERIFY(!changed());
    history.moveNewestUndoToRedo();
    changed();
    history.clearRedo();
    QVERIFY(changed());
    history.clear();
    QVERIFY(changed());
    (void)history.undoSteps();
    (void)history.totalSize();
    QVERIFY(!changed());
}

void TestProjectUnit::undoHistoryMovesStepsAndCountsMemory()
{
    Project project;
    ProjectUndoHistory &history = project.undoHistory();
    QCOMPARE(history.undoSteps().count(), 0);
    QCOMPARE(history.redoSteps().count(), 0);
    QCOMPARE(history.totalSize(), 0);
    QCOMPARE(history.storingSuppressed(), false);

    // Added steps count their data
    history.addUndo(ProjectUndoHistory::Step(), 1000);
    history.addUndo(ProjectUndoHistory::Step(), 2000);
    history.addUndo(ProjectUndoHistory::Step(), 3000);
    const qint64 overhead = ProjectUndoHistory::STEP_OVERHEAD;
    QCOMPARE(history.undoSteps().count(), 3);
    QCOMPARE(history.totalSize(), 6000 + 3 * overhead);

    // Moving between the lists keeps the total
    history.moveNewestUndoToRedo();
    history.moveNewestUndoToRedo();
    QCOMPARE(history.undoSteps().count(), 1);
    QCOMPARE(history.redoSteps().count(), 2);
    history.moveNewestRedoToUndo();
    QCOMPARE(history.undoSteps().count(), 2);
    QCOMPARE(history.redoSteps().count(), 1);
    QCOMPARE(history.totalSize(), 6000 + 3 * overhead);

    // A deleted step gives back what it counted; the oldest goes first
    history.deleteOldestUndo();
    QCOMPARE(history.undoSteps().count(), 1);
    QCOMPARE(history.totalSize(), 5000 + 2 * overhead);
    history.clearRedo();
    QCOMPARE(history.redoSteps().count(), 0);
    QCOMPARE(history.totalSize(), 2000 + overhead);
    history.clear();
    QCOMPARE(history.undoSteps().count(), 0);
    QCOMPARE(history.totalSize(), 0);

    // Trimming drops the oldest steps until the total fits, but keeps the two
    // newest (the step Undo takes back and the one it restores), even if the
    // limit cannot be met: a 3D stroke's step may be over the limit alone
    history.addUndo(ProjectUndoHistory::Step(), 1000);
    history.addUndo(ProjectUndoHistory::Step(), 2000);
    history.addUndo(ProjectUndoHistory::Step(), 3000);
    history.trimToMemoryLimit(5000 + 2 * overhead);
    QCOMPARE(history.undoSteps().count(), 2);
    QCOMPARE(history.totalSize(), 5000 + 2 * overhead);
    history.trimToMemoryLimit(-1);
    QCOMPARE(history.undoSteps().count(), 2);
    QCOMPARE(history.totalSize(), 5000 + 2 * overhead);
    history.clear();
    history.addUndo(ProjectUndoHistory::Step(), 1000);
    history.trimToMemoryLimit(-1);
    QCOMPARE(history.undoSteps().count(), 1);
    history.clear();
    QCOMPARE(history.totalSize(), 0);

    // Trimming never leaves a slice change as the oldest step (Undo takes it with the start step after it);
    // it goes too, also when the steps moved to the redo list and back
    history.addUndo(ProjectUndoHistory::Step(), 3000);      // an older, larger step
    history.addUndo(ProjectUndoHistory::Step(), 10, true);  // a slice change
    history.addUndo(ProjectUndoHistory::Step(), 10);        // the start step on the new slice
    history.addUndo(ProjectUndoHistory::Step(), 10);        // an edit there
    history.moveNewestUndoToRedo();
    history.moveNewestRedoToUndo();
    history.trimToMemoryLimit(30 + 3 * overhead);
    QCOMPARE(history.undoSteps().count(), 2);
    QCOMPARE(history.totalSize(), 20 + 2 * overhead);
    history.clear();
    history.addUndo(ProjectUndoHistory::Step(), 10, true); // alone, a slice change stays: nothing to undo past
    history.trimToMemoryLimit(-1);
    QCOMPARE(history.undoSteps().count(), 1);
    history.clear();

    // A step's size is counted in 64 bits: a step over 2 GB adds up correctly
    history.addUndo(ProjectUndoHistory::Step(), qint64(3000) * 1024 * 1024);
    QCOMPARE(history.totalSize(), qint64(3000) * 1024 * 1024 + overhead);
    history.clear();

    // A limit above 2 GB is not cut short
    history.addUndo(ProjectUndoHistory::Step(), 1000);
    history.trimToMemoryLimit(qint64(3000) * 1024 * 1024);
    QCOMPARE(history.undoSteps().count(), 1);
    history.clear();

    history.setStoringSuppressed(true);
    QCOMPARE(history.storingSuppressed(), true);

    // A cleared project has an empty history
    history.addUndo(ProjectUndoHistory::Step(), 500);
    project.clear();
    QCOMPARE(project.undoHistory().undoSteps().count(), 0);
    QCOMPARE(project.undoHistory().totalSize(), 0);
    QCOMPARE(project.undoHistory().storingSuppressed(), false);
}

/**
 *
 * AppSettings: the starting values, the defaults read when no key is stored,
 * and a save and load through QSettings under the keys SPIERSedit has always
 * used. A stored preview priority outside 0-2 is clamped.
 *
 **/
void TestProjectUnit::appSettingsLoadAndSave()
{
    QCOMPARE(&appSettings(), &AppSettings::instance());

    AppSettings fresh;
    QCOMPARE(fresh.cacheMemoryMB(), 512);
    QCOMPARE(fresh.mlCacheMemoryGB(), 2);
    QCOMPARE(fresh.undoMemoryMB(), 512);
    QCOMPARE(fresh.undoTimerSeconds(), 4);
    QCOMPARE(fresh.autoSaveMinutes(), 5);
    QCOMPARE(fresh.cacheCompressionLevel(), 1);
    QCOMPARE(fresh.fileCompressionLevel(), 9);
    QCOMPARE(fresh.previewPriority(), 0);
    QCOMPARE(fresh.backgroundCacheFilling(), false);
    QCOMPARE(fresh.renderCache(), false);

    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QSettings stored(folder.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat);

    // No keys stored: the read defaults, which differ for the compression levels
    fresh.load(stored);
    QCOMPARE(fresh.cacheMemoryMB(), 512);
    QCOMPARE(fresh.cacheCompressionLevel(), 0);
    QCOMPARE(fresh.fileCompressionLevel(), 0);
    QCOMPARE(fresh.renderCache(), false);

    AppSettings changed;
    changed.setCacheMemoryMB(300);
    changed.setMlCacheMemoryGB(3);
    changed.setUndoMemoryMB(200);
    changed.setUndoTimerSeconds(7);
    changed.setAutoSaveMinutes(9);
    changed.setCacheCompressionLevel(9);
    changed.setFileCompressionLevel(1);
    changed.setPreviewPriority(1);
    changed.setBackgroundCacheFilling(true);
    changed.setRenderCache(true);
    changed.save(stored);

    QStringList keys = stored.allKeys();
    keys.sort();
    QCOMPARE(keys, QStringList({QStringLiteral("AutoSaveFrequency"), QStringLiteral("Background Cacheing"),
                                QStringLiteral("Cache Memory (Mb)"), QStringLiteral("CacheCompressionLevel"),
                                QStringLiteral("CacheMemML(Gb)"), QStringLiteral("FileCompressionLevel"),
                                QStringLiteral("PreviewPriority"), QStringLiteral("RecentFiles/size"), QStringLiteral("RenderCache"),
                                QStringLiteral("Undo Memory (Mb)"), QStringLiteral("Undo Timer (Secs)")}));

    AppSettings reloaded;
    reloaded.load(stored);
    QCOMPARE(reloaded.cacheMemoryMB(), 300);
    QCOMPARE(reloaded.mlCacheMemoryGB(), 3);
    QCOMPARE(reloaded.undoMemoryMB(), 200);
    QCOMPARE(reloaded.undoTimerSeconds(), 7);
    QCOMPARE(reloaded.autoSaveMinutes(), 9);
    QCOMPARE(reloaded.cacheCompressionLevel(), 9);
    QCOMPARE(reloaded.fileCompressionLevel(), 1);
    QCOMPARE(reloaded.previewPriority(), 1);
    QCOMPARE(reloaded.backgroundCacheFilling(), true);
    QCOMPARE(reloaded.renderCache(), true);

    stored.setValue(QStringLiteral("PreviewPriority"), 7);
    reloaded.load(stored);
    QCOMPARE(reloaded.previewPriority(), 2);
    stored.setValue(QStringLiteral("PreviewPriority"), -3);
    reloaded.load(stored);
    QCOMPARE(reloaded.previewPriority(), 0);

    // Stored memory limits outside the Settings boxes' ranges are brought within them
    stored.setValue(QStringLiteral("Undo Memory (Mb)"), 100000000);
    stored.setValue(QStringLiteral("Cache Memory (Mb)"), 100000000);
    reloaded.load(stored);
    QCOMPARE(reloaded.undoMemoryMB(), 65536);
    QCOMPARE(reloaded.cacheMemoryMB(), 65536);
    stored.setValue(QStringLiteral("Undo Memory (Mb)"), 0);
    stored.setValue(QStringLiteral("Cache Memory (Mb)"), 0);
    reloaded.load(stored);
    QCOMPARE(reloaded.undoMemoryMB(), 16);
    QCOMPARE(reloaded.cacheMemoryMB(), 64);
}

/**
 *
 * The recent files list: newest first, one entry per file, removed and
 * cleared on request, and saved and read back under "RecentFiles".
 *
 **/
void TestProjectUnit::appSettingsRecentFiles()
{
    AppSettings settings;
    QVERIFY(settings.recentFiles().isEmpty());
    settings.addRecentFile(QStringLiteral("a.spe"), QStringLiteral("notes a"));
    settings.addRecentFile(QStringLiteral("b.spe"), QStringLiteral("notes b"));
    settings.addRecentFile(QStringLiteral("a.spe"), QStringLiteral("new notes a"));
    QList<RecentFiles> recent = settings.recentFiles();
    QCOMPARE(recent.count(), 2);
    QCOMPARE(recent[0].file, QStringLiteral("a.spe"));
    QCOMPARE(recent[0].notes, QStringLiteral("new notes a"));
    QCOMPARE(recent[1].file, QStringLiteral("b.spe"));

    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QSettings stored(folder.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat);
    settings.save(stored);
    AppSettings reloaded;
    reloaded.addRecentFile(QStringLiteral("old.spe"), QString());
    reloaded.load(stored);
    recent = reloaded.recentFiles();
    QCOMPARE(recent.count(), 2);
    QCOMPARE(recent[0].file, QStringLiteral("a.spe"));
    QCOMPARE(recent[0].notes, QStringLiteral("new notes a"));
    QCOMPARE(recent[1].file, QStringLiteral("b.spe"));
    QCOMPARE(recent[1].notes, QStringLiteral("notes b"));

    QVERIFY(reloaded.removeRecentFile(QStringLiteral("a.spe")));
    QVERIFY(!reloaded.removeRecentFile(QStringLiteral("a.spe")));
    QCOMPARE(reloaded.recentFiles().count(), 1);
    reloaded.clearRecentFiles();
    QVERIFY(reloaded.recentFiles().isEmpty());
}

/**
 *
 * GuiState: one instance for the run, starting with no launch file and no
 * open file name, holding what it is given.
 *
 **/
void TestProjectUnit::guiStateValues()
{
    QCOMPARE(&guiState(), &GuiState::instance());
    GuiState state;
    QVERIFY(state.launchFile().isEmpty());
    QVERIFY(state.currentOpenFileName().isEmpty());
    QVERIFY(!state.active());
    QVERIFY(!state.timersPaused());
    state.setActive(true);
    state.setTimersPaused(true);
    QVERIFY(state.active());
    QVERIFY(state.timersPaused());
    state.setLaunchFile(QStringLiteral("C:\\data\\a.spe"));
    state.setCurrentOpenFileName(QStringLiteral("C:/data/b.spe"));
    QCOMPARE(state.launchFile(), QStringLiteral("C:\\data\\a.spe"));
    QCOMPARE(state.currentOpenFileName(), QStringLiteral("C:/data/b.spe"));
}

void TestProjectUnit::brushSettingsAreReadAsOneValue()
{
    Project project;
    const ProjectBrushSettings defaults = project.brushSettings();
    QCOMPARE(defaults.size, 0);
    QCOMPARE(defaults.square, false);
    QCOMPARE(defaults.threeD, false);
    QCOMPARE(defaults.segmentAppliesLocks, false);

    ProjectBrushSettings settings;
    settings.size = 9;
    settings.sizeY = 7;
    settings.sizeZ = 3;
    settings.square = true;
    settings.threeD = true;
    settings.brightenUp = 23;
    settings.brightenDown = 17;
    settings.brightenSoft = 4;
    settings.segmentAppliesMasks = true;
    settings.segmentAppliesLocks = true;
    project.setBrushSettings(settings);
    project.updateBrushSettings([](ProjectBrushSettings &brushSettings)
    {
        brushSettings.size = 11;
    });
    const ProjectBrushSettings read = project.brushSettings();
    QCOMPARE(read.size, 11);
    QCOMPARE(read.sizeY, 7);
    QCOMPARE(read.sizeZ, 3);
    QCOMPARE(read.square, true);
    QCOMPARE(read.threeD, true);
    QCOMPARE(read.brightenUp, 23);
    QCOMPARE(read.brightenDown, 17);
    QCOMPARE(read.brightenSoft, 4);
    QCOMPARE(read.segmentAppliesMasks, true);
    QCOMPARE(read.segmentAppliesLocks, true);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.brushSettings().size, 0);
    QCOMPARE(project.brushSettings().threeD, false);
}

void TestProjectUnit::generationSettingsAreReadAsOneValue()
{
    Project project;
    const ProjectGenerationSettings defaults = project.generationSettings();
    QCOMPARE(defaults.lceRadius, 0);
    QCOMPARE(defaults.rangeHardFill, false);
    QCOMPARE(defaults.gradientMaxDist, 0);

    ProjectGenerationSettings settings;
    settings.lceBoost = 14;
    settings.lceRadius = 3;
    settings.lceAdjust = 2;
    settings.rangeHardFill = true;
    settings.rangeSelectedOnly = true;
    settings.hiddenMasksLocked = true;
    settings.gradientDensity = 2;
    settings.gradientMinDist = 5;
    settings.gradientMinDistValue = 3;
    settings.gradientMaxDist = 40;
    settings.gradientMaxDistValue = 20;
    project.setGenerationSettings(settings);
    project.updateGenerationSettings([](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = 4;
    });
    const ProjectGenerationSettings read = project.generationSettings();
    QCOMPARE(read.lceBoost, 14);
    QCOMPARE(read.lceRadius, 4);
    QCOMPARE(read.lceAdjust, 2);
    QCOMPARE(read.rangeHardFill, true);
    QCOMPARE(read.rangeSelectedOnly, true);
    QCOMPARE(read.hiddenMasksLocked, true);
    QCOMPARE(read.gradientDensity, 2);
    QCOMPARE(read.gradientMinDist, 5);
    QCOMPARE(read.gradientMinDistValue, 3);
    QCOMPARE(read.gradientMaxDist, 40);
    QCOMPARE(read.gradientMaxDistValue, 20);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.generationSettings().lceRadius, 0);
    QCOMPARE(project.generationSettings().hiddenMasksLocked, false);
}

void TestProjectUnit::editingOptionsAreReadAsOneValue()
{
    Project project;
    const ProjectEditingOptions defaults = project.editingOptions();
    QCOMPARE(defaults.curveMarkersAsCrosses, false);
    QCOMPARE(defaults.curveShapeLocked, false);
    QCOMPARE(defaults.masksMoveForward, false);
    QCOMPARE(defaults.masksMoveBack, false);
    QCOMPARE(defaults.segmentsLocked, false);

    ProjectEditingOptions options;
    options.curveMarkersAsCrosses = true;
    options.curveShapeLocked = true;
    options.masksMoveForward = true;
    options.segmentsLocked = true;
    project.setEditingOptions(options);
    project.updateEditingOptions([](ProjectEditingOptions &editing)
    {
        editing.masksMoveForward = false;
        editing.masksMoveBack = true;
    });
    const ProjectEditingOptions read = project.editingOptions();
    QCOMPARE(read.curveMarkersAsCrosses, true);
    QCOMPARE(read.curveShapeLocked, true);
    QCOMPARE(read.masksMoveForward, false);
    QCOMPARE(read.masksMoveBack, true);
    QCOMPARE(read.segmentsLocked, true);

    // A cleared project starts again from the defaults
    project.clear();
    QCOMPARE(project.editingOptions().curveShapeLocked, false);
    QCOMPARE(project.editingOptions().masksMoveBack, false);
}

void TestProjectUnit::geometryIsReadAsOneValue()
{
    QCOMPARE(ProjectGeometry::paddedWidth(96), 96);
    QCOMPARE(ProjectGeometry::paddedWidth(98), 100);
    QCOMPARE(ProjectGeometry::paddedWidth(61), 64);

    Project project;
    QCOMPARE(project.geometry().cwidth, 0);
    QCOMPARE(project.geometry().cheight, 0);
    QCOMPARE(project.geometry().colMonoScale, 0);
    QCOMPARE(project.geometry().fwidth, 0);
    QCOMPARE(project.geometry().fheight, 0);

    ProjectGeometry loaded;
    loaded.cwidth = 98;
    loaded.cheight = 75;
    loaded.colMonoScale = 2;
    loaded.fwidth = 49;
    loaded.fwidth4 = 52;
    loaded.fheight = 37;
    project.setGeometry(loaded);
    QCOMPARE(project.geometry().cwidth, 98);
    QCOMPARE(project.geometry().cheight, 75);
    QCOMPARE(project.geometry().colMonoScale, 2);
    QCOMPARE(project.geometry().fwidth4, 52);
    project.setGeometry(ProjectGeometry());

    // Writers keep fwidth == fheight + 1 and fwidth4 == paddedWidth(fwidth);
    // a reader must never see a mix of two updates.
    // Writers wait until both readers are running, so the two overlap.
    QAtomicInt mixed(0);
    QAtomicInt readersRunning(0);
    QAtomicInt writersRunning(2);
    QList<int> workers = {0, 1, 2, 3};
    QThreadPool pool;
    pool.setMaxThreadCount(workers.size());
    QtConcurrent::blockingMap(&pool, workers, [&project, &mixed, &readersRunning, &writersRunning](int worker)
    {
        if (worker < 2)
        {
            while (readersRunning.loadRelaxed() < 2)
            {
                QThread::yieldCurrentThread();
            }
            for (int i = 1; i < 20000; i++)
            {
                project.updateGeometry([i](ProjectGeometry &geometry)
                {
                    geometry.fheight = i;
                    QThread::yieldCurrentThread();
                    geometry.fwidth = i + 1;
                    geometry.fwidth4 = ProjectGeometry::paddedWidth(i + 1);
                });
            }
            writersRunning.fetchAndSubRelaxed(1);
        }
        else
        {
            readersRunning.fetchAndAddRelaxed(1);
            while (writersRunning.loadRelaxed() > 0)
            {
                const ProjectGeometry geometry = project.geometry();
                if (geometry.fheight != 0
                        && (geometry.fwidth != geometry.fheight + 1 || geometry.fwidth4 != ProjectGeometry::paddedWidth(geometry.fwidth)))
                {
                    mixed.fetchAndAddRelaxed(1);
                }
            }
        }
    });
    QCOMPARE(mixed.loadRelaxed(), 0);

    project.clear();
    QCOMPARE(project.geometry().fwidth, 0);
    QCOMPARE(project.geometry().fwidth4, 0);
    QCOMPARE(project.geometry().cwidth, 0);
    QCOMPARE(project.geometry().cheight, 0);
}

void TestProjectUnit::lockGroupsWorkTogetherUnderLoad()
{
    // One worker per lock group, plus clear() and isEmpty(), which take
    // several groups. A lock-order mistake shows up as a hang here.
    Project project;
    QList<int> workers = {0, 1, 2, 3, 4, 5};
    const QList<Segment *> segments = newObjects<Segment>(3000); // each added once: the project (or its clear()) deletes it
    QtConcurrent::blockingMap(workers, [&project, &segments](int worker)
    {
        for (int i = 0; i < 3000; i++)
        {
            switch (worker)
            {
            case 0:
                setFileList(project, {QStringLiteral("a.png"), QStringLiteral("b.png")});
                project.setFileDirty(1, false);
                project.filesDirty();
                break;
            case 1:
                project.addSegment(segments[i]);
                project.setSegmentCount(i);
                project.segments();
                break;
            case 2:
                project.updateGeometry([i](ProjectGeometry &geometry)
                {
                    geometry.fwidth = i;
                });
                project.geometry();
                break;
            case 3:
                project.setNotes(QStringLiteral("n"));
                project.updateDisplaySettings([](ProjectDisplaySettings &display)
                {
                    display.zoom = 2.0;
                });
                project.notes();
                break;
            case 4:
                if (i % 100 == 0)
                {
                    project.clear();
                }
                break;
            default:
                project.isEmpty();
                break;
            }
        }
    });
    project.clear();
    QVERIFY(project.isEmpty());
}

// ---------------------------------------------------------------------------
// ProjectManager
// ---------------------------------------------------------------------------

void TestProjectUnit::managerStartsWithoutProject()
{
    ProjectManager manager;
    QVERIFY(!manager.hasOpenProject());
    QVERIFY(manager.currentProject().isNull());
}

void TestProjectUnit::managerConstructedInstanceIsSingleton()
{
    QVERIFY(ProjectManager::instance() == nullptr);
    {
        ProjectManager manager;
        QCOMPARE(ProjectManager::instance(), &manager);
        QCOMPARE(projectManager(), &manager);

        // A second manager works but does not take over the singleton.
        QTest::ignoreMessage(QtWarningMsg, "ProjectManager: an instance already exists; this one is not the singleton");
        ProjectManager second;
        QCOMPARE(ProjectManager::instance(), &manager);
    }
    // Destroying it clears the singleton. instance() never creates one itself.
    QVERIFY(ProjectManager::instance() == nullptr);
    QVERIFY(ProjectManager::current().isNull());
    QVERIFY(currentProject().isNull());
}

void TestProjectUnit::newProjectStoresFiles()
{
    ProjectManager manager;
    const QStringList files = {QStringLiteral("/data/a.png"), QStringLiteral("/data/b.png")};
    QVERIFY(manager.newProject(files));
    QVERIFY(manager.hasOpenProject());
    QCOMPARE(manager.currentProject()->slices().files, files);
    QCOMPARE(manager.currentProject()->slices().fullFiles, files);
    QCOMPARE(currentProject(), manager.currentProject());
}

void TestProjectUnit::projectOpenedEmittedOnce()
{
    ProjectManager manager;
    QSignalSpy spy(&manager, &ProjectManager::projectOpened);
    QVERIFY(manager.newProject({QStringLiteral("a.png"), QStringLiteral("b.png")}));
    QCOMPARE(spy.count(), 1);
}

void TestProjectUnit::replacingProjectEmitsClosedThenOpened()
{
    ProjectManager manager;
    QVERIFY(manager.newProject({QStringLiteral("a.png")}));

    QStringList events;
    connect(&manager, &ProjectManager::projectClosed, this, [&events, &manager]()
    {
        // The old project is gone and the new one is not installed yet.
        events.append(manager.currentProject().isNull() ? QStringLiteral("closed") : QStringLiteral("closed-with-project"));
    });
    connect(&manager, &ProjectManager::projectOpened, this, [&events, &manager](ProjectPtr project)
    {
        // The new project is already current when receivers hear about it.
        events.append(manager.currentProject() == project ? QStringLiteral("opened") : QStringLiteral("opened-stale"));
    });
    QVERIFY(manager.newProject({QStringLiteral("b.png")}));
    QCOMPARE(events, QStringList({QStringLiteral("closed"), QStringLiteral("opened")}));
}

void TestProjectUnit::signalReceiversCanCallBackIntoManager()
{
    // Signals are emitted with the manager's (non-recursive) lock released.
    // Before the fix, projectClosed was emitted under it and this test hung.
    // projectClosed always arrives with no project current, including when
    // one project replaces another.
    ProjectManager manager;
    int calls = 0;
    QList<bool> openWhenClosed;
    connect(&manager, &ProjectManager::projectClosed, this, [&manager, &calls, &openWhenClosed]()
    {
        openWhenClosed.append(manager.hasOpenProject());
        QVERIFY(manager.currentProject().isNull());
        calls++;
    }, Qt::DirectConnection);
    connect(&manager, &ProjectManager::projectOpened, this, [&manager, &calls](ProjectPtr)
    {
        QVERIFY(manager.hasOpenProject());
        QCOMPARE(manager.segmentCount(), 0);
        calls++;
    }, Qt::DirectConnection);
    QVERIFY(manager.newProject({QStringLiteral("a.png")}));
    QVERIFY(manager.newProject({QStringLiteral("b.png")}));
    QVERIFY(manager.closeProject());
    QCOMPARE(calls, 4); // opened, closed + opened, closed
    QCOMPARE(openWhenClosed, QList<bool>({false, false}));
}

void TestProjectUnit::destructorEmitsNothing()
{
    int signalsSeen = 0;
    {
        ProjectManager manager;
        QVERIFY(manager.newProject({QStringLiteral("a.png")}));
        connect(&manager, &ProjectManager::projectClosed, this, [&signalsSeen]()
        {
            signalsSeen++;
        });
        connect(&manager, &ProjectManager::projectOpened, this, [&signalsSeen](ProjectPtr)
        {
            signalsSeen++;
        });
    }
    QCOMPARE(signalsSeen, 0);
}

void TestProjectUnit::closedProjectIsDeletedWhenUnused()
{
    ProjectManager manager;
    QVERIFY(manager.newProject({QStringLiteral("a.png")}));
    QPointer<Project> watch(manager.currentProject().data());
    QVERIFY(manager.closeProject());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(watch.isNull());
}

void TestProjectUnit::workerKeepsClosedProjectAlive()
{
    // A worker that took a ProjectPtr before the project was closed can keep
    // using it; the project is deleted only after the worker lets go, and on
    // the GUI thread (deleteLater) even though the worker dropped it.
    ProjectManager manager;
    QVERIFY(manager.newProject({QStringLiteral("a.png"), QStringLiteral("b.png")}));
    ProjectPtr held = manager.currentProject();
    QPointer<Project> watch(held.data());

    QVERIFY(manager.closeProject());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!watch.isNull());

    QFuture<int> work = QtConcurrent::run([moved = std::move(held)]() mutable
    {
        const int count = moved->slices().files.count();
        moved.reset(); // the last reference is dropped on the worker thread
        return count;
    });
    QCOMPARE(work.result(), 2);
    QVERIFY(held.isNull());
    QVERIFY(!watch.isNull()); // deletion is posted to the GUI thread, not done on the worker
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(watch.isNull());
}

void TestProjectUnit::closeProjectEmitsClosed()
{
    ProjectManager manager;
    QVERIFY(manager.newProject({QStringLiteral("a.png"), QStringLiteral("b.png")}));
    QSignalSpy spy(&manager, &ProjectManager::projectClosed);
    QVERIFY(manager.closeProject());
    QCOMPARE(spy.count(), 1);
    QVERIFY(!manager.hasOpenProject());
    QVERIFY(!manager.closeProject());
    QCOMPARE(spy.count(), 1);
}

void TestProjectUnit::delegatesWithoutProject()
{
    ProjectManager manager;
    QCOMPARE(manager.currentFile(), -1);
    QCOMPARE(manager.segmentCount(), 0);
    manager.setCurrentFile(3); // must not crash
    QVERIFY(manager.newProject({QStringLiteral("a.png"), QStringLiteral("b.png")}));
    manager.setCurrentFile(1);
    QCOMPARE(manager.currentFile(), 1);
}

/**
 *
 * A file with no chunks is byte for byte what builds before the chunk area
 * wrote; with chunks it only grows at the end, after everything those
 * builds read, so they read it as before.
 *
 **/
void TestProjectUnit::speChunkAreaIsWrittenOnlyWithChunks()
{
    SpeData data = sampleSpeData();
    const QByteArray withoutChunks = speBytes(data);
    data.keptChunks = {chunk(SPE_CHUNK_COPY_SAFE | 101, "kept")};
    const QByteArray withChunks = speBytes(data);
    QVERIFY(withChunks.size() > withoutChunks.size());
    QVERIFY(withChunks.startsWith(withoutChunks));
    QCOMPARE(withChunks.size() - withoutChunks.size(), 4 + 4 + 4 + 4); // marker, id, length, bytes
}

/**
 *
 * An unknown chunk marked safe to copy is kept; an unknown one not marked is
 * skipped, and the chunk after it still read; of two with the same id the
 * first is used. The rest of the file reads as written.
 *
 **/
void TestProjectUnit::speChunksSafeToCopyAreKeptOthersSkipped()
{
    SpeData data = sampleSpeData();
    data.keptChunks = {chunk(2, "skipped"), chunk(SPE_CHUNK_COPY_SAFE | 101, "kept"), chunk(SPE_CHUNK_COPY_SAFE | 101, "second"),
                       chunk(SPE_CHUNK_COPY_SAFE | 103, "")
                      };
    const SpeData read = readSpeBytes(speBytes(data));
    QVERIFY(sameChunks(read.keptChunks, {chunk(SPE_CHUNK_COPY_SAFE | 101, "kept"), chunk(SPE_CHUNK_COPY_SAFE | 103, "")}));
    QCOMPARE(read.notes, data.notes);
    QCOMPARE(read.curves.size(), 1);
    QCOMPARE(read.curves[0].points[0].x, data.curves[0].points[0].x);

    // Saved again, the kept chunks are written back unchanged
    QCOMPARE(readSpeBytes(speBytes(read)).keptChunks.size(), 2);
}

/**
 *
 * A file cut anywhere in the chunk area reads everything before it as the
 * whole file does, and keeps the whole chunks it reached.
 *
 **/
void TestProjectUnit::speChunkAreaCutShortKeepsTheRest()
{
    SpeData data = sampleSpeData();
    const QByteArray withoutChunks = speBytes(data);
    data.keptChunks = {chunk(SPE_CHUNK_COPY_SAFE | 101, "first"), chunk(SPE_CHUNK_COPY_SAFE | 102, "second")};
    const QByteArray whole = speBytes(data);
    const qsizetype firstEnds = withoutChunks.size() + 4 + 4 + 4 + 5;
    for (qsizetype length = withoutChunks.size(); length < whole.size(); length++)
    {
        SpeData read = readSpeBytes(whole.left(length));
        const QList<SpeChunk> expected = length >= firstEnds ? QList<SpeChunk> {data.keptChunks[0]} : QList<SpeChunk>();
        QVERIFY2(sameChunks(read.keptChunks, expected), qPrintable(QString::number(length)));
        read.keptChunks.clear();
        QVERIFY2(speBytes(read) == withoutChunks, qPrintable(QString::number(length)));
    }
}

/// A chunk whose length runs past the end of the file is not read, and nothing is allocated for it
void TestProjectUnit::speChunkLongerThanTheFileIsIgnored()
{
    const SpeData data = sampleSpeData();
    QByteArray bytes = speBytes(data);
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::Append);
    QDataStream out(&buffer);
    setUpSpeStream(out);
    out << static_cast<quint32>(SPE_CHUNK_AREA_MARKER) << static_cast<quint32>(SPE_CHUNK_COPY_SAFE | 101) << static_cast<quint32>(0x7FFFFFF0);
    out.writeRawData("abc", 3);
    buffer.close();
    const SpeData read = readSpeBytes(bytes);
    QVERIFY(read.keptChunks.isEmpty());
    QCOMPARE(read.notes, data.notes);
}

/// Chunks kept from another file go when a file without chunks is read over them
void TestProjectUnit::speFileWithoutChunksClearsKeptChunks()
{
    const QByteArray bytes = speBytes(sampleSpeData());
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QDataStream in(&buffer);
    setUpSpeStream(in);
    SpeData data;
    data.keptChunks = {chunk(SPE_CHUNK_COPY_SAFE | 101, "old")};
    int version = 0;
    QVERIFY(readSpeHeader(in, version));
    data.version = version;
    readSpe(in, data);
    QVERIFY(data.keptChunks.isEmpty());
}

/// Two checks, one passed, one not, with dates; a third never dated
static QList<ProjectHealthCheck> sampleHealthChecks()
{
    ProjectHealthCheck numbers;
    numbers.name = QStringLiteral("maskNumbers");
    numbers.version = 1;
    numbers.passed = true;
    numbers.when = QDateTime(QDate(2027, 1, 1), QTime(10, 30), QTimeZone::UTC);
    ProjectHealthCheck sizes;
    sizes.name = QStringLiteral("workingFileSizes");
    sizes.version = 3;
    sizes.passed = false;
    sizes.when = QDateTime(QDate(2026, 12, 31), QTime(23, 59, 58, 7), QTimeZone::UTC);
    ProjectHealthCheck future;
    future.name = QStringLiteral("aCheckOfALaterBuild");
    future.version = 9;
    return {numbers, sizes, future};
}

/// Whether @p left and @p right hold the same checks in the same order
static bool sameHealthChecks(const QList<ProjectHealthCheck> &left, const QList<ProjectHealthCheck> &right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (int i = 0; i < left.size(); i++)
    {
        if (left[i].name != right[i].name || left[i].version != right[i].version || left[i].passed != right[i].passed || left[i].when != right[i].when)
        {
            return false;
        }
    }
    return true;
}

/**
 *
 * The checks of the project's files are chunk SPE_CHUNK_HEALTH_CHECKS,
 * written only when a check has run: a project never checked is written as
 * before. The chunk is safe to copy.
 *
 **/
void TestProjectUnit::speHealthChecksChunkIsWrittenOnlyWithChecks()
{
    SpeData data = sampleSpeData();
    const QByteArray unchecked = speBytes(data);
    data.healthChecks = sampleHealthChecks();
    const QByteArray checked = speBytes(data);
    QVERIFY(checked.startsWith(unchecked));
    QDataStream area(checked.mid(unchecked.size()));
    setUpSpeStream(area);
    quint32 marker = 0;
    quint32 id = 0;
    quint32 length = 0;
    area >> marker >> id >> length;
    QCOMPARE(marker, static_cast<quint32>(SPE_CHUNK_AREA_MARKER));
    QCOMPARE(id, static_cast<quint32>(SPE_CHUNK_HEALTH_CHECKS));
    QCOMPARE(static_cast<qsizetype>(length), checked.size() - unchecked.size() - 12);
    QVERIFY((SPE_CHUNK_HEALTH_CHECKS & SPE_CHUNK_COPY_SAFE) != 0);
}

/**
 *
 * The checks read back as written (name, version, passed, date to the
 * millisecond, an undated one undated, checks this build does not know
 * too), beside kept chunks and never as one; a file without the chunk clears
 * them; a chunk cut short keeps the checks it holds whole.
 *
 **/
void TestProjectUnit::speHealthChecksAreReadAndNeverKeptAsChunks()
{
    SpeData data = sampleSpeData();
    data.healthChecks = sampleHealthChecks();
    data.keptChunks = {chunk(SPE_CHUNK_COPY_SAFE | 101, "kept")};
    const QByteArray bytes = speBytes(data);
    SpeData read = readSpeBytes(bytes);
    QVERIFY(sameHealthChecks(read.healthChecks, data.healthChecks));
    QVERIFY(!read.healthChecks.at(2).when.isValid());
    QVERIFY(sameChunks(read.keptChunks, data.keptChunks));
    QCOMPARE(speBytes(read), bytes);

    QBuffer buffer;
    const QByteArray withoutChecks = speBytes(sampleSpeData());
    buffer.setData(withoutChecks);
    buffer.open(QIODevice::ReadOnly);
    QDataStream in(&buffer);
    setUpSpeStream(in);
    int version = 0;
    QVERIFY(readSpeHeader(in, version));
    read.version = version;
    readSpe(in, read);
    QVERIFY(read.healthChecks.isEmpty());

    // The payload cut inside the second check (the chunk's length says so): the first is kept
    SpeData one = sampleSpeData();
    one.healthChecks = {sampleHealthChecks().at(0)};
    const qsizetype firstCheckEnds = speBytes(one).size();
    SpeData two = sampleSpeData();
    two.healthChecks = sampleHealthChecks().mid(0, 2);
    QByteArray cut = speBytes(two);
    const qsizetype lengthAt = speBytes(sampleSpeData()).size() + 8;
    const qsizetype cutLength = firstCheckEnds - lengthAt - 4 + 6;
    QDataStream patch(&cut, QIODevice::ReadWrite);
    setUpSpeStream(patch);
    patch.device()->seek(lengthAt);
    patch << static_cast<quint32>(cutLength);
    cut.truncate(lengthAt + 4 + cutLength);
    QVERIFY(sameHealthChecks(readSpeBytes(cut).healthChecks, one.healthChecks));
}

/**
 *
 * Cache failures inside a batch (nested too) give one warning when the
 * outermost ends, naming the first five and counting the rest; outside a
 * batch each warns at once.
 *
 **/
void TestProjectUnit::cacheFailuresInABatchWarnOnce()
{
    QStringList warnings;
    setCacheFailureHandler([&warnings](const QString &message)
    {
        warnings << message;
    });
    const auto removeHandler = qScopeGuard([]()
    {
        setCacheFailureHandler(nullptr);
    });

    {
        CacheFailureBatch outer;
        for (int i = 0; i < 4; i++)
        {
            reportCacheFailure(QStringLiteral("a%1.bin").arg(i), QStringLiteral("damaged"));
        }
        {
            CacheFailureBatch inner;
            for (int i = 4; i < 7; i++)
            {
                reportCacheFailure(QStringLiteral("a%1.bin").arg(i), QStringLiteral("damaged"));
            }
        }
        QCOMPARE(warnings.size(), 0);
    }
    QCOMPARE(warnings.size(), 1);
    QVERIFY2(warnings[0].startsWith(QStringLiteral("7 machine-learning cache files could not be used.")), qPrintable(warnings[0]));
    QVERIFY(warnings[0].contains(QStringLiteral("\na4.bin: damaged")));
    QVERIFY(!warnings[0].contains(QStringLiteral("a5.bin")));
    QVERIFY(warnings[0].endsWith(QStringLiteral("\n... and 2 more.")));

    {
        CacheFailureBatch empty;
    }
    QCOMPARE(warnings.size(), 1);

    reportCacheFailure(QStringLiteral("b.bin"), QStringLiteral("not written (disk full)"));
    QCOMPARE(warnings.size(), 2);
    QVERIFY2(warnings[1].startsWith(QStringLiteral("A machine-learning cache file could not be used.")), qPrintable(warnings[1]));
    QVERIFY(warnings[1].endsWith(QStringLiteral("\nb.bin: not written (disk full)")));
}

QTEST_GUILESS_MAIN(TestProjectUnit)

#include "tst_projectunit.moc"
