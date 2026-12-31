/**
 * @file
 * Header: Mlcachedslice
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
#ifndef MLCACHEDSLICE_H
#define MLCACHEDSLICE_H

#include <QObject>
#include <QHash>
#include <QDateTime>
#include <QColor>
#include <QByteArray>
#include "opencv2/core.hpp"
#include "ml/features/mlfeature.h"

class MLCachedAccess;
class MLROISlice;

class MLCachedSlice
{
public:
    MLCachedSlice(int featureCount, int zIndex, MLCachedAccess *parent);
    ~MLCachedSlice();
    QList<cv::Mat> featureData;
    uint64 lastUsed;
    int activeFetchCount;
    int sliceIndex;
    MLCachedAccess *cache;
    void addFeature();
    void removeFeature(int index);
    void clear();
    float getFeatureData(int x, int y, int feature);
    float getIntensityGrey(int x, int y);
    QColor getColor(int x, int y);
    void fetchFeatureIfNeeded(int featureIndex);
    void fetchFeatureTilesIfNeeded(
        int featureIndex,
        const MLROISlice &roi);

    void removeAllFeatures();
private:
    void fetchSourceData();
    void fetchFeatureData(
        int feature,
        const MLROISlice *roi = nullptr);
    bool featureTilesAreValid(
        int feature,
        const MLROISlice &roi) const;
    void setFeatureFullyValid(int feature);
    void setFeatureTilesValid(
        int feature,
        const MLROISlice &roi);



private:
    cv::Mat sourceImage;
    bool sourceValid;
    QList<bool> featuresValid;
    QList<QByteArray> featureValidTiles;
    QList<bool> featureTileCacheLoaded;
    void fetchSourceDataIfNeeded();
};
#endif // MLCACHEDSLICE_H
