/**
 * @file
 * Header: Test classes of the SPIERSedit characterisation suite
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

#ifndef EDITCORETESTS_H
#define EDITCORETESTS_H

#include <QObject>
#include <QString>
#include <QStringList>

/**
 *
 * Creating, saving and reopening projects through File > New / Save / Open.
 *
 **/
class TestProjectLifecycle : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void newProjectFullResolution();
    void newProjectDownsampled();
    void saveAndReopenRoundTrip();
    void switchingProjectsResetsState();
    void replacingTheProjectFreesTheOldOne();
    void openingCapsTheMaskCount();
    void newProjectDialogClosesWithFilesListed();
    void imageSetExportBlocksReplacingTheProject();
    void notesFollowTheProject();
    void machineLearningSettingsAndLayoutFollowTheProject();
    void importChecksTheCopyBeforeTheOpenProjectCloses();
    void outputObjectWithMissingComponentsDoesNotCrash();
    void segmentImageThatFailsToLoadIsRetried();
    void fileNotesFollowTheProject();
    void sampleArrayFollowsTheProject();
    void zSamplingFollowsTheProject();
    void sliceSpacingFollowsTheProject();
    void openingAnotherProjectReloadsItsSlices();
    void refusedSettingsFileKeepsTheOpenProject();
    void eachNewAndOpenStartsAFreshProject();
    void olderFileWithoutZSamplingOpensUnsampled();
    void olderFileWithoutSegmentBrushLocksUnticksIt();
    void sourceRecompressionKeepsFilesItCannotWrite();
    void sourceRecompressionToGreyJpgWritesGreyFiles();
    void workingRecompressionStopsOnEscape();
    void workingRecompressionConvertsEverySlice();
    void sliceFilesUnderEveryStorageSetting();
    void directSliceFileAccessUsesTheFullSliceList();
    void zResampleInterpolationCopiesMasksAndLocks();
    void sourceRecompressionStopsOnEscape_data();
    void sourceRecompressionStopsOnEscape();
    void addSegmentStopsOnEscape();
    void saveAsStopsOnEscape();
    void importLegacyDataset();
    void importLegacyCurves();
    void importStopsOnEscape();
    void importOfAnUnsupportedVersionKeepsTheOpenProject();
    void importAsksAboutADamagedSettingsFile_data();
    void importAsksAboutADamagedSettingsFile();
    void missingSegmentFileLoadsEmpty();
    void saveAsReportsAFailedCopy();
    void displaySettingsSurviveSaveAndReopen();
    void zoomBoxAcceptsAnyPercentage();
    void panelsStartDockedInTheForm();
    void panelVisibilitySurvivesSaveAndReopen();
    void selectionSurvivesSaveAndReopen();
    void brushSettingsSurviveSaveAndReopen();
    void radialCorrectionFollowsTheProject();
    void editingOptionsSurviveSaveAndReopen();
    void refusedNewKeepsTheOpenProjectName();
    void mlFeaturesSurviveSaveAndReopen();
    void appSettingsSurviveTheDialogAndRestart();
    void recentFilesFollowOpensAndSaves();
    void fileNamedAtLaunchOpensOnTheFirstTick();
    void legacySettingsReadErrorsAreCounted();
    void dialogsShowTheProgramIcon();
    void testMenuOnlyInDebugBuilds();
    void settingsMemoryBoxesHaveSafeRanges();
    void dockPanelsScrollRatherThanSquash();
    void dockPanelsFillTheirColumn();
    void dockSidesCanBeDraggedWiderAndNarrower();
    void leftSideShrinksToItsWidestControls();
    void undoHistoryPanelHasItsOwnShortcut();
    void projectControlsWaitForAProject();
    void panelTreeNameColumnsFillTheTree();
    void panelGetsItsHeightBackWhenShownAgain();
    void panelCloseButtonUnticksItsMenuItem();
    void cleanup();
};

/**
 *
 * Brush editing of masks, locks, segments and brightness, slice navigation,
 * undo / redo, and adding masks and segments.
 *
 **/
class TestEditing : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void maskBrush();
    void maskCopyCommands();
    void addMaskStopsAtTheLimit();
    void lockBrush();
    void brightenBrush();
    void segmentBrush();
    void editsPersistAcrossSliceChanges();
    void undoRedoRestoresBuffers();
    void undoWithoutHistoryDoesNothing();
    void dirtyFlagsFollowEditsSavesAndUndo();
    void undoHistoryIsTrimmedToTheMemoryLimit();
    void undoMemoryLimitAboveTwoGigabytes();
    void curveUndoRestoresEveryCurveCommand_data();
    void curveUndoRestoresEveryCurveCommand();
    void removeNodeAsksBeforeEmptyingASlice();
    void curveUndoAfterDeletingACurve();
    void curveUndoKeepsToEachCurveAfterDeleteAndAdd();
    void curveAddAndDeleteAreUndoSteps();
    void removingASegmentCurveMarksItsSlices();
    void rangeHistogramShowsOneBarPerActivatedSegment();
    void curvePropertyChangesAreUndoSteps_data();
    void curvePropertyChangesAreUndoSteps();
    void outputObjectCommandsAreUndoSteps_data();
    void outputObjectCommandsAreUndoSteps();
    void outputSettingsAreUndoSteps_data();
    void outputSettingsAreUndoSteps();
    void outputSettingsStepsMergeOnlyRunsOfOneSetting();
    void moveToGroupModeEndsOnUndoAndNewProject();
    void maskAndSegmentChangesAreUndoSteps_data();
    void maskAndSegmentChangesAreUndoSteps();
    void generationSettingsAreUndoSteps_data();
    void generationSettingsAreUndoSteps();
    void generationSlidersFollowTheirSpinBoxes_data();
    void generationSlidersFollowTheirSpinBoxes();
    void generationSlidersFollowUndoAndRedo_data();
    void generationSlidersFollowUndoAndRedo();
    void generationSettingsAutoGenerateKeepsTheSliceInTheStep();
    void generationSettingsRangeDragAndDistributeAreOneStep();
    void generateOverSlicesIsOneUndoStep_data();
    void generateOverSlicesIsOneUndoStep();
    void generateAsksBeforeLargeUndo();
    void generateAutoRunOverSlicesIsOneStep();
    void rangeDragAsksOnceAndEndsIfReleasedDuringTheQuestion();
    void mainWindowInteractionState();
    void mainToolboxControlsFollowEachOtherAndTheProject();
    void listUpDownKeepsRepainting_data();
    void listUpDownKeepsRepainting();
    void newProjectClearsStrokeBuffer();
    void addMaskAndSegment();
    void curvesRoundTripAndMaskFromCurve();
    void deleteMaskSegmentAndCurve();
    void outputObjectsNewGroupDelete();
    void unsavedPaintingSurvivesReloads();
    void threeDBrushDepthFollowsCalibration_data();
    void threeDBrushDepthFollowsCalibration();
    void threeDBrushEveryModeMatchesGolden();
    void threeDBrightenReachesTheSameSlices();
    void threeDDragPaintsTheSliceThenTheRestOnRelease();
    void threeDDragIsOneUndoStep_data();
    void threeDDragIsOneUndoStep();
    void segmentStrokeRecordsWhatItPaints_data();
    void segmentStrokeRecordsWhatItPaints();
    void brushShapesPaintTheirFootprint();
    void slowUndoShowsProgress();
    void actionIconsContrastWithTheme();
    void checkedMenuItemsShowAMark();
    void threeDStrokeAsksBeforeLargeUndo_data();
    void threeDStrokeAsksBeforeLargeUndo();
    void undoStepsAreLabelled();
    void undoHistoryPanelRestoresSteps();
    void undoHistoryPanelRestoresCurveCommands();
    void undoHistoryPanelClearsHistory_data();
    void undoHistoryPanelClearsHistory();
    void undoHistoryPanelStartsAtATrimmedSliceChange();
    void trimNeverLeavesASliceChangeOldest();
    void greyRowPaddingIsNotAChange();
    void undoHistoryPanelRestoreStoresEditsFirst();
    void undoAndRedoWithUnstoredEdits();
    void redoAcrossASliceChangeWithUnstoredEdits();
    void undoStepsStoreOnlyChanges();
    void undoSkipsChangesWithoutAPixelBaseline();
    void progressDialogStopsOnEscapeOrClose_data();
    void progressDialogStopsOnEscapeOrClose();
    void undoTimerDuringThreeDBrush();
    void pausedTimersDoNothing();
    void sceneMouseFloodFillAndPan();
    void cleanup();

private:
    QString m_root; /// Project folder for this suite
};

/**
 *
 * Segment generation (linear, range, local contrast) over the whole stack and
 * the composite image the editor displays.
 *
 **/
class TestGeneration : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void linearGeneration();
    void rangeGeneration();
    void localContrastGeneration();
    void displayComposite();
    void machineLearningTrainAndGenerate();
    void machineLearningShowsProgressAndCanBeCancelled();
    void machineLearningPanelFollowsTheModel();
    void machineLearningPresetsActivateEveryFeature();
    void machineLearningRebuildsADamagedCacheFile();
    void machineLearningSkipsAnUnreadableSourceImage();
    void machineLearningStopsWhenItsCacheIsTooSmall();
    void resampleBlanksAnUnreadableMasksFile();
    void resampleBlanksSlicesWithAnUnreadableSource();
    void radialMeasureSamplesTheSelectedSlices();
    void radialMeasureWithNoSlicesSelectedForgetsTheSample();
    void radialMeasureWithoutLockedPixelsKeepsTheCurrentSlice();
    void legacyPolynomialOnlyForOlderProjects();
    void resampleChangesBinning();
    void resampleKeepsTheLastMask();
    void gradientSkipsSlicesWithoutTheCurve();
    void gradientUsesTheCurveOnAZSampledSlice();
    void gradientAppliesOnceWhateverSegmentsAreActive();
    void greyscaleSourceGeneration();
    void generationSettingsReachGenerationAndFile();
    void gradientPreviewFollowsTheCheckBox();
    void newProjectGradientBoxesShowItsValues();
    void generationPausesTheTimers_data();
    void generationPausesTheTimers();
    void cleanup();

private:
    QString m_root; /// Project folder for this suite
};

/**
 *
 * SPIERSview export (current and legacy code paths) and volume measurement.
 *
 **/
class TestExport : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void spvExportIsRepeatable();
    void spvExportMatchesGolden();
    void legacySpvExportMatchesGolden();
    void measureVolumes();
    void spvExportWithSegmentCurve();
    void outputSettingsReachExportAndFile();
    void spvExportStopsOnEscape();
    void mergedGroupHoldsEveryMember();
    void emptiedSliceIsNotExportedAgain();
    void hiddenObjectIsExportedAsItIsNow();
    void emptyMergedGroupIsLeftOut();
    void keptSlicesFitWhatTheObjectIsMadeOf();
    void everyEdgeIsBlankAndNothingElse();
    void cleanup();

private:
    QString exportTo(const QString &fileName, bool legacy);

    QString m_root; /// Project folder for this suite
};

/**
 *
 * The live link to SPIERSview (F12), with a stand-in for SPIERSview in this
 * process: what it holds must be what an export would write.
 *
 **/
class TestLiveLink : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void editsArrive_data();
    void editsArrive();
    void changesCollectWhileTheViewerIsBusy();
    void looksAndActivation();
    void newBuildIsExported();
    void largeUpdatesAreSentInParts();
    void exportWaitsForTheFile();
    void linkEnds();
    void otherVersionIsRefused();
    void channelKeepsMessagesWhole();
    void messagesReadBack();

private:
    int m_projects = 0; /// Projects made so far, for their names
};

/**
 *
 * Stress tests for the background threads that read the project globals:
 * the 3D preview builder thread and the QtConcurrent export workers.
 *
 **/
class TestConcurrency : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void previewBuildLeavesEditorBuffersIntact();
    void navigationDuringPreviewBuilds();
    void editingDuringPreviewBuilds();
    void projectSwitchDuringPreviewBuild();
    void segmentDeleteDuringPreviewBuild();
    void paintingDuringPreviewBuilds();
    void previewWorkerSlices();
    void previewRebuildWaitsWhileEditing();
    void previewPriorityHighKeepsBuilding();
    void previewPrioritySetting();
    void sliceSavesDoNotWaitForTheDisk();
    void readsSeeQueuedSliceWrites();
    void cleanup();

private:
    QStringList m_sliceBaseline; /// Per-slice in-memory buffer hashes with no background work
    QString m_root;              /// Project folder for this suite
};

/**
 *
 * The .spe file: the bytes written, and what is read from the whole file,
 * from the file cut short at every byte of its optional tail, and with older
 * version numbers.
 *
 **/
class TestSpeFile : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void writtenFileIsPinned();
    void fileCutShortKeepsWhatItReached();
    void olderVersionNumbersReadTheSameBytes();
    void unknownChunksSafeToCopyAreSavedAgain();
};

/**
 *
 * Failures reported without quitting: program errors (a check that should
 * never fail), working files that cannot be read or written, and ML cache
 * files.
 *
 **/
class TestFailures : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void programErrorCanCarryOn();
    void programErrorCanCarryOnAndSave();
    void programErrorOffTheGuiThreadIsOnlyLogged();
    void writeFailureCanBeRetriedLater();
    void writeFailureCanBeRetriedNow();
    void writeFailureCanBeStopped();
    void newerWriteReplacesAHeldOne();
    void directMaskWriteFailureCanBeRetriedOrStopped();
    void segmentFileRenameFailureCanBeRetried();
    void sourceImageReadFailureCanBeRetriedOrSkipped();
    void segmentImageReadFailureCanBeRetriedOrSkipped();
    void workingFileReadFailureProtectsTheFile_data();
    void workingFileReadFailureProtectsTheFile();
    void unknownMaskNumbersReadAsMaskZero();
};

/**
 *
 * The check for mask numbers a project lacks in its masks files: the scan,
 * the dialog when opening (Stop and Fix), the "checked" flag in the .spe and
 * the Masks menu command that checks again.
 *
 **/
class TestDatasetCheck : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void newProjectsHaveEveryCheckPassed();
    void checksAreDueUntilTheCurrentVersionPassed();
    void scanFindsEveryKindOfProblem();
    void openingAsksBeforeChecking();
    void stopWhileOpeningKeepsTheOpenProject();
    void fixWhileOpeningRenumbersAndSaves();
    void leftProblemsAreAskedAboutAgain();
    void checkCommandFixesAnOpenProject();

private:
    void plantUnknownNumbers(bool keepChecks);

    QString m_speFile;          /// The checked project's .spe
    qsizetype m_pixelCount = 0; /// Pixels of its slices
};

/**
 *
 * Opt-in tests on large real datasets (SPIERS_REALDATA_DIR), covering the
 * manual GUI smoke checklist: navigation, every brush, objects and curves,
 * every generation tab, ML, painting during 3D preview builds, every export,
 * save and reopen, the idle timers, and File > Import of SPIERS 1.1 datasets.
 * Run with --suite RealData.
 *
 **/
class TestRealData : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void openAndNavigate();
    void brushModesUndoRedo();
    void objectsAndCurves();
    void generationEveryTab();
    void machineLearning();
    void threeDBrushOnCalibratedData();
    void longThreeDDragOnLargeData_data();
    void longThreeDDragOnLargeData();
    void previewWhilePainting();
    void exportEverything();
    void saveCloseReopen();
    void idleTimers();
    void importLegacyDatasets();
    void cleanup();

private:
    /// Open the main dataset and wait for its preview build
    bool openMain(QString *errorMessage);

    QStringList m_projects; /// The mirrored datasets' .spe files
    QString m_main;         /// Dataset with the most segments (most tests use it)
    QString m_large;        /// Dataset with the most slices
    QString m_exportRoot;   /// Folder for exported files
};

/**
 *
 * Timings of the hot paths, run only with --benchmarks, to show the cost of
 * added locking.
 *
 **/
class TestBenchmarks : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sliceNavigation();
    void linearGenerationAllSlices();
    void displayComposite();
    void spvExport();
};

#endif // EDITCORETESTS_H
