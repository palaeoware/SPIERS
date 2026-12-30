/**
 * @file
 * Source: Mlcachedslice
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
#include "ml/mlcachedslice.h"
#include "app/logging.h"
#include "ml/mlcachedaccess.h"
#include "ml/mlroislice.h"

#include "ml/mlfileio.h"
#include "app/globals.h"

#include "ml/mlprogress.h"
#include "project/projectmanager.h"
//Slice data class constructor
MLCachedSlice::MLCachedSlice(int featureCount, int zIndex, MLCachedAccess *parent)
{
    cache = parent;
    featureData.clear();
    featuresValid.clear();
    featureValidTiles.clear();
    featureTileCacheLoaded.clear();
    for (int i = 0; i < featureCount; i++)
    {
        featureData.append(cv::Mat()); //an empty Mat
        featuresValid.append(false);
        featureValidTiles.append(
            QByteArray(parent->getFeatureTileCount(), 0));
        featureTileCacheLoaded.append(false);
    }
    sliceIndex = zIndex;
    lastUsed = parent->timeStamp;
    activeFetchCount = 0;
    sourceValid = false;

}

MLCachedSlice::~MLCachedSlice()
{
    sourceImage.release();
    for (int i = 0; i < featureData.count(); i++)
        featureData[i].release();
}



void MLCachedSlice::addFeature()
{
    featuresValid.append(false);
    featureData.append(cv::Mat()); //an empty Mat
    featureValidTiles.append(
        QByteArray(cache->getFeatureTileCount(), 0));
    featureTileCacheLoaded.append(false);
}

void MLCachedSlice::removeFeature(int index)
{
    featuresValid.removeAt(index);
    featureData.removeAt(index);
    featureValidTiles.removeAt(index);
    featureTileCacheLoaded.removeAt(index);
}

void MLCachedSlice::clear()
{
    sourceImage.release();

    sourceValid = false;

    for (int i = 0; i < featuresValid.count(); i++)
    {
        featureData[i].release(); //probably done automatically, but just in case!
        featuresValid[i] = false;
        featureValidTiles[i].fill(0);
        featureTileCacheLoaded[i] = false;
    }
}

void MLCachedSlice::removeAllFeatures()
{
    for (int i = 0; i < featuresValid.count(); i++)
    {
        featureData[i].release(); //probably done automatically, but just in case!
    }
    featureData.clear();
    featuresValid.clear();
    featureValidTiles.clear();
    featureTileCacheLoaded.clear();
}

float MLCachedSlice::getFeatureData(int x, int y, int feature)
{
    fetchFeatureIfNeeded(feature);
    return featureData[feature].at<float>(y, x);
}

void MLCachedSlice::fetchSourceDataIfNeeded()
{
    if (!sourceValid) fetchSourceData();
}

void MLCachedSlice::fetchFeatureIfNeeded(int featureIndex)
{
    if (!featuresValid[featureIndex])
        fetchFeatureData(featureIndex);
}

void MLCachedSlice::fetchFeatureTilesIfNeeded(
    int featureIndex,
    const MLROISlice &roi)
{
    if (featureTilesAreValid(featureIndex, roi))
        return;

    const MLROISlice missingROI =
        roi.requiringInvalidTiles(featureValidTiles.at(featureIndex));
    if (missingROI.isValid() && missingROI.requiredTileCount() > 0)
        fetchFeatureData(featureIndex, &missingROI);
    else
        fetchFeatureData(featureIndex);
}

bool MLCachedSlice::featureTilesAreValid(
    int feature,
    const MLROISlice &roi) const
{
    if (featuresValid.at(feature))
        return true;

    if (!roi.isValid()
            || roi.width() != cache->getXSize()
            || roi.height() != cache->getYSize()
            || roi.totalTileCount() != featureValidTiles.at(feature).size())
    {
        return false;
    }

    const QByteArray &validTiles = featureValidTiles.at(feature);
    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const int tile = tileY * roi.tileColumns() + tileX;
            if (validTiles.at(tile) == 0)
                return false;
        }
    }
    return true;
}

void MLCachedSlice::setFeatureFullyValid(int feature)
{
    featuresValid[feature] = true;
    featureValidTiles[feature].fill(1);
}

void MLCachedSlice::setFeatureTilesValid(
    int feature,
    const MLROISlice &roi)
{
    if (!roi.isValid()
            || roi.width() != cache->getXSize()
            || roi.height() != cache->getYSize()
            || roi.totalTileCount() != featureValidTiles.at(feature).size())
    {
        return;
    }

    QByteArray &validTiles = featureValidTiles[feature];
    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    != MLROISlice::TileState::Inactive)
            {
                validTiles[tileY * roi.tileColumns() + tileX] = 1;
            }
        }
    }

    featuresValid[feature] =
        !validTiles.contains(static_cast<char>(0));
}



void MLCachedSlice::fetchFeatureData(
    int feature,
    const MLROISlice *roi)
{
    /**
     *
     * Feature calculation can recursively request neighbouring slices. Keep
     * this cache slot pinned until the calculation completes, otherwise an LRU
     * eviction can reuse the slot and assign the result to the wrong slice.
     *
     **/
    activeFetchCount++;

    try
    {
        cache->incrementTimestamp();
        lastUsed = cache->timeStamp;
        const QString featureName =
            cache->getFeature(feature)
            ->getEncodedNameForFile();

        if (!featureTileCacheLoaded.at(feature))
        {
            bool wholeCacheLoaded = false;
            cv::Mat loadedMat = MLFileIO::loadMatBinary(cache->project(),
                                                        featureName,
                                                        cache->getXSize(),
                                                        cache->getYSize(),
                                                        sliceIndex,
                                                        wholeCacheLoaded);
            featureTileCacheLoaded[feature] = true;

            if (wholeCacheLoaded)
            {
                featureData[feature] = loadedMat;
                setFeatureFullyValid(feature);
                MLFileIO::removeMatTiles(cache->project(),
                                         featureName,
                                         sliceIndex);
                MLProgress::setDetailText(
                    QString(
                        "Loaded feature %1 for slice %2 "
                        "from file cache")
                    .arg(
                        cache->getFeature(feature)
                        ->getPrettyFullName())
                    .arg(sliceIndex));
            }
            else
            {
                cv::Mat tiledMat;
                QByteArray tiledValidTiles(
                    cache->getFeatureTileCount(),
                    0);
                if (MLFileIO::loadMatTiles(cache->project(),
                                           featureName,
                                           cache->getXSize(),
                                           cache->getYSize(),
                                           sliceIndex,
                                           MLROISlice::adaptiveTileSize(
                                               cache->getXSize(),
                                               cache->getYSize(),
                                               MLROISlice::TARGET_TILE_COUNT),
                                           tiledMat,
                                           tiledValidTiles))
                {
                    featureData[feature] = tiledMat;
                    featureValidTiles[feature] =
                        tiledValidTiles;
                    featuresValid[feature] =
                        !tiledValidTiles.contains(
                            static_cast<char>(0));

                    int loadedTileCount = 0;
                    for (char valid : tiledValidTiles)
                    {
                        if (valid != 0)
                            loadedTileCount++;
                    }
                    if (loadedTileCount > 0
                            && cache
                            ->isPartialFeatureTileLoggingEnabled())
                    {
                        qCDebug(lcMl)
                                << "ML loaded feature tiles:"
                                << cache->getFeature(feature)
                                ->getPrettyFullName()
                                << "- slice" << sliceIndex
                                << "-" << loadedTileCount
                                << "of"
                                << tiledValidTiles.size();
                    }

                    if (featuresValid.at(feature))
                    {
                        MLFileIO::saveMatBinary(cache->project(),
                                                featureName,
                                                featureData[feature],
                                                sliceIndex);
                        MLFileIO::removeMatTiles(cache->project(),
                                                 featureName,
                                                 sliceIndex);
                    }
                }
            }
        }

        if (featuresValid.at(feature))
        {
            activeFetchCount--;
            return;
        }

        MLROISlice missingROI;
        const MLROISlice *calculationROI = roi;
        if (roi != nullptr)
        {
            missingROI = roi->requiringInvalidTiles(
                             featureValidTiles.at(feature));
            if (missingROI.isValid()
                    && missingROI.requiredTileCount() > 0)
            {
                calculationROI = &missingROI;
            }
            else
            {
                activeFetchCount--;
                return;
            }
        }

        cv::Mat mat = featureData[feature];
        if (mat.empty())
        {
            mat = cv::Mat::zeros(
                      cache->getYSize(),
                      cache->getXSize(),
                      CV_32F);
        }
        MLProgress::setDetailText(
            QString("Calculating feature %1 for slice %2")
            .arg(
                cache->getFeature(feature)
                ->getPrettyFullName())
            .arg(sliceIndex));

        bool calculatedWholeSlice = true;
        if (calculationROI == nullptr)
        {
            cache->calculateFeature(
                mat,
                sliceIndex,
                feature);
        }
        else
        {
            calculatedWholeSlice =
                cache->calculateFeatureROI(
                    mat,
                    sliceIndex,
                    feature,
                    *calculationROI);
        }

        if (!featureData[feature].empty()
                && calculatedWholeSlice)
        {
            qCDebug(lcMl) << "Replacing a feature matrix of size"
                          << featureData[feature].total()
                          * featureData[feature].elemSize();
        }
        featureData[feature] = mat;

        if (calculatedWholeSlice)
        {
            MLFileIO::saveMatBinary(cache->project(),
                                    featureName,
                                    featureData[feature],
                                    sliceIndex);
            MLFileIO::removeMatTiles(cache->project(),
                                     featureName,
                                     sliceIndex);
            setFeatureFullyValid(feature);
        }
        else
        {
            MLFileIO::saveMatTiles(cache->project(),
                                   featureName,
                                   featureData[feature],
                                   sliceIndex,
                                   *calculationROI);
            setFeatureTilesValid(
                feature,
                *calculationROI);
            if (cache
                    ->isPartialFeatureTileLoggingEnabled())
            {
                qCDebug(lcMl)
                        << "ML partial feature tiles:"
                        << cache->getFeature(feature)
                        ->getPrettyFullName()
                        << "- slice" << sliceIndex
                        << "-"
                        << calculationROI
                        ->requiredTileCount()
                        << "of"
                        << calculationROI->totalTileCount();
            }
            if (featuresValid.at(feature))
            {
                MLFileIO::saveMatBinary(cache->project(),
                                        featureName,
                                        featureData[feature],
                                        sliceIndex);
                MLFileIO::removeMatTiles(cache->project(),
                                         featureName,
                                         sliceIndex);
            }
        }
    }
    catch (...)
    {
        activeFetchCount--;
        throw;
    }

    activeFetchCount--;
}

void MLCachedSlice::fetchSourceData()
{
    const ProjectGeometry geometry = cache->project().geometry();
    cache->incrementTimestamp();
    lastUsed = cache->timeStamp;
    bool ok;
    cv::Mat loadedMat = MLFileIO::loadMatBinary(cache->project(), cache->getSourceImageFeatureName(),
                                                cache->getXSize(), cache->getYSize(),
                                                sliceIndex, ok);

    if (ok)
    {
        //file loading worked OK
        sourceImage = loadedMat;
    }
    else
    {
        //Load image from source file
        MLProgress::setDetailText(
            QString("Fetching raw data slice %1 from source image")
            .arg(sliceIndex));
        sourceImage = MLFileIO::loadMatFromImageFile(cache->project(), sliceIndex, cache->getSourceColour());

        if (geometry.colMonoScale == 1)
        {
            MLFileIO::saveMatBinary(cache->project(), cache->getSourceImageFeatureName(),
                                    sourceImage, sliceIndex);
        }
        else
        {
            //Do downsampling
            MLProgress::setDetailText(
                QString("Binning raw data"));
            cv::Mat binned;

            cv::resize(sourceImage, binned,
                       cv::Size(sourceImage.cols / geometry.colMonoScale, sourceImage.rows / geometry.colMonoScale),
                       0, 0,
                       cv::INTER_AREA);
            sourceImage.release();
            sourceImage = binned;
        }
    }
    sourceValid = true;
}

float MLCachedSlice::getIntensityGrey(int x, int y)
{
    fetchSourceDataIfNeeded();
    if (cache->getSourceColour())
    {
        cv::Vec3f p = sourceImage.at<cv::Vec3f>(y, x);

        float b = p[0];
        float g = p[1];
        float r = p[2];
        return (r + g + b) / 3.0f;
    }
    else
        return sourceImage.at<float>(y, x);
}

QColor MLCachedSlice::getColor(int x, int y)
{
    lastUsed = cache->timeStamp;
    fetchSourceDataIfNeeded();
    if (cache->getSourceColour())
    {
        cv::Vec3f p = sourceImage.at<cv::Vec3f>(y, x);

        float b = p[0];
        float g = p[1];
        float r = p[2];
        return QColor::fromRgbF(r, g, b);
    }
    else
    {
        float intensity  = sourceImage.at<float>(y, x);
        return QColor::fromRgbF(intensity, intensity, intensity);
    }

}
