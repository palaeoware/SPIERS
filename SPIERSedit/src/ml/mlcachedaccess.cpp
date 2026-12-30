/**
 * @file
 * Source: Mlcachedaccess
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
#include "ml/mlcachedaccess.h"
#include "app/appsettings.h"
#include "app/logging.h"
#include "ml/mlcachedslice.h"
#include "ml/mlroislice.h"

#include "ml/mlfileio.h"

#include "app/globals.h"

#include <functional>
#include <limits>
#include <QSet>
#include <stdexcept>

//Public API


MLCacheTooSmall::MLCacheTooSmall()
    : std::runtime_error("The machine-learning cache is too small for the features in use")
{
}

MLCachedAccess::MLCachedAccess(ProjectPtr project, int sliceCount, bool colourImages, int fwidth, int fheight, int _xyBin, int _zBin)
    : m_project(std::move(project))
{

    cacheIndicesBySlice.clear();
    for (int i = 0; i < sliceCount; i++)
        cacheIndicesBySlice.append(-1);


    xyBin = _xyBin;
    zBin = _zBin;
    zSize = sliceCount;
    xSize = fwidth;
    ySize = fheight;

    featureSize = fwidth * fheight * 4;
    sourceImageSize = featureSize;

    qCDebug(lcMl) << "feature size is " << featureSize;
    if (colourImages) sourceImageSize *= 3;

    sourceImageRGB = colourImages;

    resizeCache();
    timeStamp = 0;
}

void MLCachedAccess::setFeaturesInUseChanged(const std::function<void()> &featuresInUseChanged)
{
    m_featuresInUseChanged = featuresInUseChanged;
}

Project &MLCachedAccess::project() const
{
    return *m_project;
}

void MLCachedAccess::setProject(ProjectPtr project)
{
    m_project = std::move(project);
}

MLCachedAccess::~MLCachedAccess()
{
    qDeleteAll(cachedSlices);
    qDeleteAll(features);
}

int MLCachedAccess::getIndexForFeature(MLFeature::FeatureType type, MLFeature::Channel channel, bool is3D, int arg1, int arg2)
{
    int feature = -1;
    for (int i = 0; i < features.count(); i++)
    {
        if (features[i]->compare(type, channel, is3D, arg1, arg2))
            return i;
    }

    return feature;
}

int MLCachedAccess::getIndexForFeature(MLFeature *feature)
{
    return getIndexForFeature(feature->getType(), feature->getChannel(), feature->is3D(), feature->getArg1(), feature->getArg2());
}


void MLCachedAccess::clearFeatures()
{
    for (int i = 0; i < cachedSlices.count(); i++)
    {
        if (cachedSlices[i] != nullptr)
        {
            cachedSlices[i]->removeAllFeatures();
        }
    }
    qDeleteAll(features);
    features.clear();
    featureIDsInUse.clear();

}

void MLCachedAccess::setFeatures(QList<MLFeature *> newFeatures)
{
    clearFeatures();
    for (int i = 0; i < newFeatures.count(); i++)
    {
        features.append(newFeatures[i]);

        for (int j = 0; j < cachedSlices.count(); j++)
        {
            if (cachedSlices[j] != nullptr)
            {
                cachedSlices[j]->addFeature();
            }
        }
        resizeCache();
    }
    rebuildFeatureIDsInUse();
    qCDebug(lcMl) << "Done Set Features " << features.count();
}

void MLCachedAccess::reset()
{
    qCDebug(lcMl) << "RESET";
    //Called after a resample change
    releaseCacheMemoryForExclusiveOperation();
}

void MLCachedAccess::releaseCacheMemoryForExclusiveOperation()
{
    /**
     *
     * Release all resident matrices while retaining the feature configuration
     * and disk cache, so that only one cache consumes the user-configured
     * ML cache memory setting allowance at a time.
     *
     * WARNING: This is an exclusive, modal handover of the ML RAM budget. A
     * background operation must not use this mechanism. Supporting
     * concurrent cache users requires a shared global budget manager first.
     *
     **/

    qDeleteAll(cachedSlices);
    cachedSlices.clear();
    slicesByCacheIndex.clear();
    cacheIndicesBySlice.fill(-1, zSize);
    resizeCache();
    timeStamp = 0;
}

void MLCachedAccess::incrementTimestamp()
{
    timeStamp++;
}

void MLCachedAccess::setFeatureInUse(int featureID, bool inUse)
{
    bool oldSelected =  features[featureID]->isSelected();
    if (oldSelected == inUse)
        return;

    features[featureID]->setSelected(inUse);
    rebuildFeatureIDsInUse();
    if (m_featuresInUseChanged)
    {
        m_featuresInUseChanged();
    }
}

QList<int> MLCachedAccess::getFeaturesInUse()
{
    return featureIDsInUse;
}

bool MLCachedAccess::isPartialFeatureTileLoggingEnabled() const
{
    return partialFeatureTileLoggingEnabled;
}

void MLCachedAccess::setPartialFeatureTileLoggingEnabled(
    bool enabled)
{
    partialFeatureTileLoggingEnabled = enabled;
}

int MLCachedAccess::getRequiredXYHalo()
{
    QHash<int, int> cachedRadii;
    QSet<int> visiting;

    std::function<int(int)> calculateRadius = [&](int featureID) -> int
    {
        if (cachedRadii.contains(featureID))
            return cachedRadii.value(featureID);

        if (featureID < 0 || featureID >= features.count()
                || visiting.contains(featureID))
        {
            return -1;
        }

        visiting.insert(featureID);
        MLFeature *feature = features.at(featureID);
        const int localRadius = feature->getXYSupportRadius();
        if (localRadius < 0)
        {
            visiting.remove(featureID);
            cachedRadii.insert(featureID, -1);
            return -1;
        }

        int dependencyRadius = 0;
        QList<MLFeature *> dependencies = feature->getDependencies();
        for (MLFeature *dependency : dependencies)
        {
            const int dependencyID = getIndexForFeature(dependency);
            const int radius = calculateRadius(dependencyID);
            if (radius < 0)
            {
                dependencyRadius = -1;
                break;
            }
            dependencyRadius = qMax(dependencyRadius, radius);
        }
        qDeleteAll(dependencies);

        int totalRadius = -1;
        if (dependencyRadius >= 0
                && localRadius <= std::numeric_limits<int>::max() - dependencyRadius)
        {
            totalRadius = localRadius + dependencyRadius;
        }

        visiting.remove(featureID);
        cachedRadii.insert(featureID, totalRadius);
        return totalRadius;
    };

    int requiredRadius = 0;
    for (int featureID : featureIDsInUse)
    {
        const int radius = calculateRadius(featureID);
        if (radius < 0)
            return -1;
        requiredRadius = qMax(requiredRadius, radius);
    }
    return requiredRadius;
}

void MLCachedAccess::dumpFeatures()
{
    for (int i = 0; i < features.count(); i++)
    {
        qCDebug(lcMl) << "Feature " << i << ":" << features[i]->dump();
    }
}
QString MLCachedAccess::getSourceImageFeatureName()
{
    return "src";
}

MLFeature *MLCachedAccess::getFeature(int featureID)
{
    return features[featureID];
}

int MLCachedAccess::getFeatureCount()
{
    return features.count();
}

int MLCachedAccess::getXSize()
{
    return xSize;
}

int MLCachedAccess::getYSize()
{
    return ySize;
}

int MLCachedAccess::getFeatureTileCount()
{
    const int tileSize = MLROISlice::adaptiveTileSize(
                             xSize,
                             ySize,
                             MLROISlice::TARGET_TILE_COUNT);
    if (tileSize <= 0)
        return 0;

    const int tileColumns = ((xSize - 1) / tileSize) + 1;
    const int tileRows = ((ySize - 1) / tileSize) + 1;
    return tileColumns * tileRows;
}

bool MLCachedAccess::getSourceColour()
{
    return sourceImageRGB;
}

cv::Mat MLCachedAccess::getWholeSliceFeature(int z, int featureIndex)
{
    MLCachedSlice *slice = getSlice(z);
    slice->fetchFeatureIfNeeded(featureIndex);
    return slice->featureData[featureIndex];
}

cv::Mat MLCachedAccess::getROISliceFeature(
    int z,
    int featureIndex,
    const MLROISlice &roi)
{
    MLCachedSlice *slice = getSlice(z);
    slice->fetchFeatureTilesIfNeeded(featureIndex, roi);
    return slice->featureData[featureIndex];
}

void MLCachedAccess::calculateFeature(cv::Mat &mat, int sliceIndex, int featureID)
{
    features[featureID]->calculateFeature(mat, sliceIndex, this);
}

bool MLCachedAccess::calculateFeatureROI(
    cv::Mat &mat,
    int sliceIndex,
    int featureID,
    const MLROISlice &roi)
{
    return features[featureID]->calculateFeatureROI(
               mat,
               sliceIndex,
               this,
               roi);
}

int MLCachedAccess::addFeature(MLFeature *feature)
{
    //Already exist? If so just return the index
    for (int i = 0; i < features.count(); i++)
        if (features[i]->compare(feature))
        {
            delete feature; //will not be using it
            return i;
        }
    qCDebug(lcMl) << "Adding feature " << feature->getPrettyFullName();

    auto dependencies = feature->getDependencies();
    for (int i = 0; i < dependencies.count(); i++)
    {
        addFeature(dependencies[i]);
    }

    //No, I have to add it
    int nextFeatureIndex = features.count();
    features.append(feature);

    for (int i = 0; i < cachedSlices.count(); i++)
    {
        if (cachedSlices[i] != nullptr)
        {
            cachedSlices[i]->addFeature();
        }
    }

    rebuildFeatureIDsInUse();
    resizeCache();
    return nextFeatureIndex;
}

bool MLCachedAccess::isFeatureADependency(MLFeature *feature)
{
    for (int i = 0; i < features.count(); i++)
    {
        if (features[i] == feature)
            continue;

        auto depList = features[i]->getDependencies();
        for (int j = 0; j < depList.count(); j++)
        {
            if (feature->compare(depList[j]))
            {
                qDeleteAll(depList);
                return true;
            }
        }
        qDeleteAll(depList);
    }
    return false;
}


bool MLCachedAccess::removeFeature(int featureIndex)
{
    if (featureIndex == -1)
        //it doesn't exist - return false (error)
        return false;

    if (isFeatureADependency(features[featureIndex]))
        return false;

    features.removeAt(featureIndex);

    for (int i = 0; i < cachedSlices.count(); i++)
    {
        if (cachedSlices[i] != nullptr)
        {
            cachedSlices[i]->removeFeature(featureIndex);
        }
    }

    rebuildFeatureIDsInUse();
    resizeCache();
    return true;
}

MLCachedSlice *MLCachedAccess::getSlice(int sliceIndex)
{
    int cacheIndex = cacheIndicesBySlice[sliceIndex];
    if (cacheIndex != -1)
    {
        return cachedSlices[cacheIndex];
    }
    else
    {
        //Assign one
        return cachedSlices[assignCacheSlot(sliceIndex)];
    }
}

void MLCachedAccess::rebuildFeatureIDsInUse()
{
    featureIDsInUse.clear();
    for (int i = 0; i < features.count(); i++)
        if (features[i]->isSelected()) featureIDsInUse.append(i);
}

float MLCachedAccess::getFeatureValueAt(int x, int y, int z, int featureID)
{
    MLCachedSlice *slice = getSlice(z);
    return slice->getFeatureData(x, y, featureID);
}

float MLCachedAccess::getIntensityAsFloat(int x, int y, int z)
{
    MLCachedSlice *slice = getSlice(z);
    return slice->getIntensityGrey(x, y);
}

QColor MLCachedAccess::getRGBFloat(int x, int y, int z)
{
    MLCachedSlice *slice = getSlice(z);
    return slice->getColor(x, y);
}


//Private
uint64_t MLCachedAccess::getMemorySizeOfSlice()
{
    ulong size = (ulong) sourceImageSize;
    size += (ulong) features.count() * (ulong)featureSize;
    return size;
}

void MLCachedAccess::resizeCache()
{
    int newCacheLength = static_cast<int>((static_cast<uint64_t>(appSettings().mlCacheMemoryGB()) * 1024ull * 1024ull * 1024ull) / getMemorySizeOfSlice());

    if (newCacheLength > zSize) newCacheLength = zSize; //no need for more!
    if (newCacheLength < 1 && zSize > 0) newCacheLength = 1;
    int oldCacheLength = cachedSlices.count();

    if (newCacheLength == oldCacheLength) //nothing to do
        return;


    qCDebug(lcMl) << "Resizing cache to " << newCacheLength << "slices from " << oldCacheLength << " slices";

    if (newCacheLength > oldCacheLength)
    {

        //easy case - add new cache entries.
        int entriesToAdd = newCacheLength - oldCacheLength;
        for (int i = 0; i < entriesToAdd; i++)
        {
            cachedSlices.append(new MLCachedSlice(features.count(), -1, this));
            slicesByCacheIndex.append(-1); //points to no slice
        }

        return; //done
    }

    if (newCacheLength < oldCacheLength)
    {
        int entriesToRemove = oldCacheLength - newCacheLength;
        for (int i = 0; i < entriesToRemove; i++)
        {
            int removeIndex = findReusableCacheSlot();

            if (slicesByCacheIndex[removeIndex] != -1)
            {
                //Shuffle all indices in the pointer array by one where needed

                for (int i = 0; i < cacheIndicesBySlice.count(); i++)
                {
                    if (cacheIndicesBySlice[i] > removeIndex)
                    {
                        cacheIndicesBySlice[i]--;
                    }
                    //and remove pointer to this slice if present
                    if (cacheIndicesBySlice[i] == removeIndex)
                    {
                        cacheIndicesBySlice[i] = -1;
                    }
                }
            }

            //and remove this slice from the other list
            slicesByCacheIndex.removeAt(removeIndex);
            delete cachedSlices[removeIndex];
            cachedSlices.removeAt(removeIndex);

        }


        return;
    }

}

int MLCachedAccess::findReusableCacheSlot()
{
    uint64 oldest;
    int useCacheIndex = -1;

    for (int i = 0; i < cachedSlices.count(); i++)
    {
        if (cachedSlices[i]->activeFetchCount > 0)
        {
            continue;
        }

        if (slicesByCacheIndex[i] == -1)
        {
            useCacheIndex = i; //can stop - found an empty one
            break;
        }
        else
        {
            if (useCacheIndex >= 0)
            {
                if (cachedSlices[i]->lastUsed < oldest)
                {
                    useCacheIndex = i;
                    oldest = cachedSlices[i]->lastUsed;
                }
            }
            else
            {
                useCacheIndex = i;
                oldest = cachedSlices[i]->lastUsed;
            }
        }
    }

    if (useCacheIndex < 0)
    {
        throw MLCacheTooSmall();
    }

    if (slicesByCacheIndex[useCacheIndex] != -1)
    {
        //re-using, so clear it
        qCDebug(lcMl) << "Resuing cache index " << useCacheIndex;
        cacheIndicesBySlice[cachedSlices[useCacheIndex]->sliceIndex] = -1;
        slicesByCacheIndex[useCacheIndex] = -1;
        cachedSlices[useCacheIndex]->clear();
    }


    return useCacheIndex;
}

int MLCachedAccess::assignCacheSlot(int sliceIndex)
{
    //find first available slot

    int useCacheIndex = findReusableCacheSlot();

    //And assign
    cachedSlices[useCacheIndex]->sliceIndex = sliceIndex;
    cacheIndicesBySlice[sliceIndex] = useCacheIndex;
    slicesByCacheIndex[useCacheIndex] = sliceIndex;

    return useCacheIndex;
}

