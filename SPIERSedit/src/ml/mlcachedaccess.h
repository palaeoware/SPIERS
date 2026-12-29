/**
 * @file
 * Header: Mlcachedaccess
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
#pragma once

#include <QObject>
#include <QHash>
#include <QDateTime>
#include <QColor>

#include <functional>
#include <stdexcept>

#include "opencv2/core.hpp"
#include "ml/features/mlfeature.h"
#include "project/project.h"

class MLCachedSlice;
class MLROISlice;

/**
 *
 * Thrown when the machine-learning cache has no free slice for a feature
 * the work in hand needs (the features in use reach more slices than the
 * cache holds). MLInterface's runs catch it and stop.
 *
 **/
class MLCacheTooSmall : public std::runtime_error
{
public:
    MLCacheTooSmall();
};

class MLCachedAccess
{
public:
    MLCachedAccess(ProjectPtr project, int sliceCount, bool colourImages, int fwidth, int fheight, int _xyBin, int _zBin);
    /// The project whose slices this caches: the open one (MLInterface::SetProject() passes a new one on)
    Project &project() const;
    /// Follows the open project when another replaces it, so the replaced one is freed at once (as before the
    /// cache held its project). Initialise() then makes a new cache for it
    void setProject(ProjectPtr project);
    ~MLCachedAccess();
    /// Called whenever SetFeatureInUse() changes which features are in use (MLInterface resets its model then)
    void SetFeaturesInUseChanged(const std::function<void()> &featuresInUseChanged);
    int GetIndexForFeature(MLFeature::FeatureType type, MLFeature::Channel channel, bool is3D, int arg1, int arg2);
    int AddFeature(MLFeature *feature);
    bool RemoveFeature(int featureIndex);  //should take an index
    float GetFeatureValueAt(int x, int y, int z, int featureID);
    float GetIntensityAsFloat(int x, int y, int z);
    QColor GetRGBFloat(int x, int y, int z);
    QString GetSourceImageFeatureName();
    MLFeature *GetFeature(int featureID);  //replace with either pretty or filename calls. Do need a
    //fn that returns the MLFeature itself though
    int GetFeatureCount();
    int GetXSize();
    int GetYSize();
    int GetFeatureTileCount();
    bool GetSourceColour();
    void CalculateFeature(cv::Mat &mat, int sliceIndex, int featureID);
    bool CalculateFeatureROI(
        cv::Mat &mat,
        int sliceIndex,
        int featureID,
        const MLROISlice &roi);

    cv::Mat GetWholeSliceFeature(int z, int featureIndex);
    cv::Mat GetROISliceFeature(
        int z,
        int featureIndex,
        const MLROISlice &roi);
    void SetFeatureInUse(int featureID, bool inUse);
    QList<int> GetFeaturesInUse();
    int GetRequiredXYHalo();
    bool IsPartialFeatureTileLoggingEnabled() const;
    void SetPartialFeatureTileLoggingEnabled(bool enabled);
    uint64 timeStamp;
    void DumpFeatures();
    int GetIndexForFeature(MLFeature *feature);
    void ClearFeatures();
    void SetFeatures(QList<MLFeature *> newFeatures);
    void Reset();
    void ReleaseCacheMemoryForExclusiveOperation();
    void IncrementTimestamp();
    void ResizeCache();
private:
    ProjectPtr m_project; /// The project whose slices this caches (the open one)
    std::function<void()> m_featuresInUseChanged; /// See SetFeaturesInUseChanged()
    uint64_t GetMemorySizeOfSlice();

    int AssignCacheSlot(int sliceIndex);
    MLCachedSlice *GetSlice(int sliceIndex);

    bool sourceImageRGB;
    QList<MLCachedSlice *> cachedSlices;
    QList<int> slicesByCacheIndex;
    QList<int> cacheIndicesBySlice;
    QList<MLFeature *> features;
    QList<int> featureIDsInUse;
    bool partialFeatureTileLoggingEnabled = true;
    void RebuildFeatureIDsInUse();

    int xyBin, zBin, xSize, ySize, zSize;
    int featureSize, sourceImageSize;


    int FindReusableCacheSlot();
    bool IsFeatureADependency(MLFeature *feature);

};

