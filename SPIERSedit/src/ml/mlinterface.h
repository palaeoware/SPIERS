/**
 * @file
 * Header: Mlinterface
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
#ifndef MLINTERFACE_H
#define MLINTERFACE_H

#include <QObject>
#include <QSet>
#include <opencv2/core.hpp>
#include <opencv2/ml.hpp>
#include "ml/mlcachedaccess.h"
#include "ml/mlinterfacelistener.h"

#include <functional>
#include "project/project.h"

class LabelledPoint;
class MLParallelForest;
class MLROISlice;
class Segment;

class MLInterface
{
public:
    MLInterface();
    ~MLInterface(); /// Defined in mlinterface.cpp, where MLParallelForest is a complete type
    /// The open project; MainWindow sets it at start and whenever the project is replaced
    void SetProject(ProjectPtr project);
    static bool TestML();
    static bool enabled;
    /// Samples the labels of @p selectedSlices (ascending; with @p incremental, keeping other slices' labels) and trains; with @p autoGen, see AutoSampleTrainAndGenerate()
    void SampleAndTrain(const QList<int> &selectedSlices, bool incremental, bool autoGen = false);
    /// Works out every active feature on @p selectedSlices (ascending), so later work finds them cached
    void CalculateFeatureData(const QList<int> &selectedSlices);
    bool GetProbabilitiesAllSegments(int x, int y, int z, int *segBuffer, const ProjectGeometry &geometry,
                                     const QList<Segment *> &segments, int segmentCount);
    /// Generates @p selectedSlices (ascending) from the trained model; hidden segments it would set to 0 are named to @p confirmZeroing first, which must agree
    void Generate(const QList<int> &selectedSlices, const std::function<bool(const QStringList &)> &confirmZeroing);
    /// Adds @p feature (owned from now on) and sets it in use
    void AddFeatureInUse(MLFeature *feature);
    /// Makes the feature data and the feature table if there are none yet
    void CreateSingletonsIfNeeded();
    void SetSamplePercent(int v);
    void SetMinSampleCount(int v);
    void SetTreeCount(int v);
    void SetTreeDepth(int v);
    int GetSamplePercent();
    int GetMinSampleCount();
    int GetTreeCount();
    int GetTreeDepth();

    /// Who shows the model to the user (not owned); set once, before Initialise()
    void SetListener(MLInterfaceListener *listener);
    void Initialise();
    /// Removes the feature cache files; unless @p override, only if @p confirm (given their number) agrees
    void RemoveAllCacheFiles(bool override, const std::function<bool(int)> &confirm = nullptr);
    QByteArray DumpFeaturesToByteArray();
    void RetrieveFeaturesFromByteArray(QByteArray &byteArray);
    void SaveFeaturesToFile(const QString &filename);
    void LoadFeaturesFromFile(const QString &filename);
    void ResetRFAndSample();
    void ResetCachedData();
    /// With only the current slice selected (@p selectedSlices), samples it, trains and generates it
    void AutoSampleTrainAndGenerate(const QList<int> &selectedSlices);
    void ResizeCache();
    /// Replaces the features with a preset's; over existing features, only if @p confirmReplace agrees
    void DoPreset(int presetCode, const std::function<bool()> &confirmReplace);
    bool FloodFillMask(
        int x,
        int y,
        int maskId,
        int seedRadius,
        int segmentationInfluencePercent,
        int grabCutIterations,
        bool fillHoles,
        QString *errorMessage);
private:
    ProjectPtr m_project; /// The open project (see SetProject()); the cache it makes holds it too
    bool dataComputed;
    int currentSlice;
    std::unique_ptr<MLParallelForest> rf;
    MLCachedAccess *data;
    void ComputeSliceProbabilitiesFromVotes(int sliceID);
    MLInterfaceListener *m_listener = nullptr; /// Shows the model to the user (not owned)
    int samplePercent, minSampleCount, treeCount, treeDepth;
    void UpdateStatusLabel();

    QVector<bool> m_trainedSegments; /// Segments that were visible (active) when the current model was trained
    QString m_trainedDescription; /// Status text describing the sample the current model was trained on
    QVector<bool> m_writableScratch; /// Reused per-pixel buffer for the recalc brush, avoids allocation
    QVector<bool> activeSegments() const;
    QVector<bool> writableSegments() const;
    bool visibilityMatchesTrainedSegments() const;
    bool visibilityMatchesTrainedSegments(const QList<Segment *> &segments, int segmentCount) const;

    QString DescribeSample(const QVector<LabelledPoint> &trainingLabels, const QVector<bool> &trained) const;
    QVector<LabelledPoint> labels;
    bool Sample(const QList<int> &selectedSlices, bool incremental, bool noMessages);
    bool Train(bool noMessages);
    void DoImportances();


    //Probabity cache system for recalc brush
    cv::Mat cachedSliceProbabilities;
    QByteArray cachedProbabilityExcludedPixels;
    int cachedProbabilitySliceID = -1;
    bool cachedProbabilitySliceValid = false;
    bool cachedProbabilityRestricted = false;

    void InvalidateProbabilityCache();
    bool BuildSliceSampleMatrix(
        int sliceID,
        cv::Mat &samples,
        const MLROISlice *roi = nullptr);
    bool EnsureSliceProbabilityCache(
        int sliceID,
        const MLROISlice *roi = nullptr);
    int m_probabilitiesTooBigFor = -1; /// The slice the recalc brush could not work out (cache too small); -1 none

    /**
     *
     * Runs @p work. If the machine-learning cache proves too small for it
     * (MLCacheTooSmall), stops it: the cache is emptied, the current slice
     * loaded again when @p reloadCurrentSlice (for work that saves it first
     * and may load other slices into the editor), and the user told. False
     * then.
     *
     **/
    bool RunStoppingIfCacheTooSmall(const std::function<void()> &work, bool reloadCurrentSlice);
    QSet<QString> m_unreadableFilesSeen; /// Files unreadable during a run: what was worked out then may use a black stand-in
    /// Before a run: if a file unreadable in an earlier run reads again, forgets everything worked out meanwhile
    void DropStandInsIfFilesReadAgain();
};

#endif // MLINTERFACE_H
