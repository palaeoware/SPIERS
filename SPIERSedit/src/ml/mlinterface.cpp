/**
 * @file
 * Source: Mlinterface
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
#include "app/failurereport.h"
#include "app/logging.h"
#include "project/mask.h"
#include "ml/mlinterface.h"
#include "project/segment.h"

#include "processing/display.h"
#include "app/globals.h"
#include "project/projectmanager.h"
#include "project/labelledpoint.h"
#include "ml/features/mlfeaturecontrast.h"
#include "ml/features/mlfeaturedifferenceofgaussians.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/features/mlfeatureintensity.h"
#include "ml/mlfeaturepresets.h"
#include "ml/mlfileio.h"
#include "ml/mlparallelforest.h"
#include "ml/mlroislice.h"
#include "ml/mlsegmentvalues.h"
#include "ml/mlprogress.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"

#include <QDebug>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMutexLocker>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <opencv2/imgproc.hpp>

#include <cstring>
#include <vector>

bool MLInterface::enabled;



MLInterface::MLInterface()
{
    data = nullptr;
    rf = std::make_unique<MLParallelForest>();
}

MLInterface::~MLInterface() = default;

//This should be called after new dataset is loaded or created
//Or after operations that break everything, e.g. change to resampling
void MLInterface::setListener(MLInterfaceListener *listener)
{
    m_listener = listener;
}

void MLInterface::setProject(ProjectPtr project)
{
    m_project = std::move(project);
    if (data != nullptr) data->setProject(m_project); //until initialise() makes a cache for it: nothing keeps the old project
}

void MLInterface::initialise()
{
    if (data != nullptr)
        delete data;

    if (m_listener)
    {
        m_listener->featureDataReplaced();
    }

    //remake things - nullptr triggers this
    data = nullptr;
    createSingletonsIfNeeded();
    resetRFAndSample();
    updateStatusLabel();
    data->resizeCache();
    invalidateProbabilityCache();
}

void MLInterface::removeAllCacheFiles(bool override, const std::function<bool(int)> &confirm)
{
    QDir dir(MLFileIO::getWorkingPath(*m_project));

    qCDebug(lcMl) << MLFileIO::getWorkingPath(*m_project);
    QStringList files = dir.entryList({"ml_*"}, QDir::Files);

    if (override)
    {

        for (const QString &file : files)
        {
            dir.remove(file);
        }

    }
    else
    {
        if (confirm && confirm(static_cast<int>(files.count())))
        {
            MLProgress::show("", "", "Deleting files");

            for (const QString &file : files)
            {
                dir.remove(file);
            }
            MLProgress::hide();
        }
    }
}

QByteArray MLInterface::dumpFeaturesToByteArray()
{
    QByteArray outArray;
    QDataStream out(&outArray, QIODevice::WriteOnly);

    out << data->getFeatureCount();
    for (int i = 0; i < data->getFeatureCount(); i++)
    {
        MLFeature *feature = data->getFeature(i);
        out << static_cast<uchar>(feature->getType());
        out << static_cast<uchar>(feature->getChannel());
        out << feature->is3D();
        out << feature->getArg1();
        out << feature->getArg2();
        out << feature->isSelected();
    }
    return outArray;
}

void MLInterface::retrieveFeaturesFromByteArray(QByteArray &byteArray)
{
    data->clearFeatures();
    QDataStream in(&byteArray, QIODevice::ReadOnly);
    QList<MLFeature *> newFeatures;
    int itemCount;
    in >> itemCount;
    for (int i = 0; i < itemCount; i++)
    {
        uchar dummy;

        bool is3D, isSelected;
        int arg1, arg2;

        in >> dummy;
        MLFeature::FeatureType type = (MLFeature::FeatureType)dummy;

        in >> dummy;
        MLFeature::Channel channel = (MLFeature::Channel)dummy;

        in >> is3D;
        in >> arg1;
        in >> arg2;
        in >> isSelected;

        MLFeature *feature = MLFeature::createFromData
                             (type, channel, is3D, arg1, arg2);

        if (feature != nullptr)
        {
            feature->setSelected(isSelected);
            newFeatures.append(feature);
        }
    }

    data->setFeatures(newFeatures);
    if (m_listener)
    {
        m_listener->featuresChanged();
    }
    resetRFAndSample();
}

void MLInterface::saveFeaturesToFile(const QString &filename)
{
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly)) return;

    QDataStream out(&file);
    out << dumpFeaturesToByteArray();
    file.close();
}

void MLInterface::loadFeaturesFromFile(const QString &filename)
{
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) return;

    QDataStream in(&file);
    QByteArray dummy;
    in >> dummy;
    file.close();

    retrieveFeaturesFromByteArray(dummy);

}

/// What the user is told when the machine-learning cache is too small for the features in use
static QString cacheTooSmallMessage()
{
    return QStringLiteral("The machine-learning cache is too small for the features in use, so machine learning stopped. "
                          "Raise the machine-learning cache size in Settings, or use features with smaller radii.");
}

void MLInterface::resetRFAndSample()
{
    m_probabilitiesTooBigFor = -1;
    createSingletonsIfNeeded();
    //reset rf
    rf->clear();
    labels.clear();
    m_trainedSegments.clear();
    m_trainedDescription.clear();
    invalidateProbabilityCache();
    updateStatusLabel();
}

void MLInterface::resetCachedData()
{
    data->reset();
    invalidateProbabilityCache();
}


//static test method - run by main on startup.
bool MLInterface::testML()
{
    cv::Mat m = cv::Mat::eye(3, 3, CV_32F);
    auto rf = cv::ml::RTrees::create();

    //rf is reference counted and will auto delete when it goes out of scope

    if (m.rows == 3 && rf != nullptr)
    {
        enabled = true;
        return true;
    }
    else
    {
        enabled = false;
        return false;
    }
}

void MLInterface::generate(const QList<int> &selectedSlices, const std::function<bool(const QStringList &)> &confirmZeroing)
{
    CacheFailureBatch cacheFailures; // one warning for the run
    runStoppingIfCacheTooSmall([&]()
    {
        const QList<Segment *> segments = m_project->segments();
        const int segmentCount = m_project->segmentCount();
        const ProjectSlices slices = m_project->slices();
        createSingletonsIfNeeded();
        saveChangedSliceData(*m_project, m_project->currentFile());

        if (!rf->isValid())
        {
            showMessageBox("ML model is not trained");
            return;
        }

        if (!visibilityMatchesTrainedSegments())
        {
            showMessageBox("Segment visibility has changed since the ML model was trained. Retrain (Sample/Train) before generating.");
            return;
        }

        //Hidden segments are absent from the model - warn that generation will zero them
        const QVector<bool> writable = writableSegments();
        QStringList zeroedNames;
        for (int s = 0; s < segmentCount; s++)
        {
            if (!m_trainedSegments.at(s) && writable.at(s))
                zeroedNames.append(segments[s]->name);
        }

        if (!zeroedNames.isEmpty())
        {
            if (!confirmZeroing(zeroedNames))
                return;
        }

        MLProgress::show("", "", "Creating segments using ML data");

        for (int i = 0; i < slices.files.count(); i++)
        {

            if (selectedSlices.contains(i))
            {
                MLProgress::setHighLevelText(QString("Slice %1").arg(i));
                MLProgress::setDetailText(QString("Fetching slice data"));
                loadLocks(*m_project, i);
                loadMasks(*m_project, i);
                for (int s = 0; s < segmentCount; s++)
                {
                    loadSegmentImage(*m_project, i, s);
                }

                computeSliceProbabilitiesFromVotes(i);

                MLProgress::setDetailText(QString("Storing slice data"));
                for (int s = 0; s < segmentCount; s++)
                {
                    if (writable.at(s))
                        saveSegmentImage(*m_project, i, s);
                }
            }

            if (MLProgress::isCancelled())
                break;

        }

        loadSliceData(*m_project, m_project->currentFile());
        MLProgress::hide();
    }, true);
}

void MLInterface::addFeatureInUse(MLFeature *feature)
{
    data->setFeatureInUse(data->addFeature(feature), true);
    resetRFAndSample();
    if (m_listener)
    {
        m_listener->featuresChanged();
    }
}

void MLInterface::setSamplePercent(int v)
{
    samplePercent = v;
}

void MLInterface::setMinSampleCount(int v)
{
    minSampleCount = v;
}

void MLInterface::setTreeCount(int v)
{
    treeCount = v;
}

void MLInterface::setTreeDepth(int v)
{
    treeDepth = v;
}

int MLInterface::getSamplePercent()
{
    return samplePercent;
}

int MLInterface::getMinSampleCount()
{
    return minSampleCount;
}

int MLInterface::getTreeCount()
{
    return treeCount;
}

int MLInterface::getTreeDepth()
{
    return treeDepth;
}

void MLInterface::computeSliceProbabilitiesFromVotes(int sliceID)
{
    PixelBuffersLocker pixelsLocker(*m_project);
    QList<QImage *> &greyArrays = m_project->greyArrays();
    const int segmentCount = m_project->segmentCount();
    const ProjectGeometry geometry = m_project->geometry();
    if (!rf || !rf->isValid())
        return;

    MLProgress::setDetailText(QString("Running ML model"));

    MLROISlice roi(geometry.fwidth, geometry.fheight, doMaskLocking(*m_project));
    if (!roi.isValid())
    {
        qCWarning(lcMl) << "Could not create ML ROI for slice" << sliceID;
        return;
    }
    const QByteArray &newLocks = roi.excludedPixels();

    if (!ensureSliceProbabilityCache(sliceID, &roi))
        return;

    MLProgress::setDetailText(QString("Calculating segments from model outputs"));

    //Segments absent from the model get 0; locked segments are never written
    const QVector<bool> writable = writableSegments();
    QVector<int> segmentValues(segmentCount);

    int sampleRow = 0;
    for (int y = 0; y < geometry.fheight; ++y)
    {
        QVector<uchar *> outRows(segmentCount);
        for (int c = 0; c < segmentCount; ++c)
            outRows[c] = greyArrays[c]->scanLine(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            if (!newLocks[geometry.fwidth * y + x])
            {
                const float *probRow = cachedSliceProbabilities.ptr<float>(sampleRow);

                MLSegmentValues::probabilitiesToSegmentValues(
                    probRow,
                    segmentCount,
                    m_trainedSegments,
                    writable,
                    segmentValues.data());

                for (int c = 0; c < segmentCount; ++c)
                {
                    if (writable.at(c))
                        outRows[c][x] = static_cast<uchar>(segmentValues.at(c));
                }
                sampleRow++;
            }
        }
    }
    Q_ASSERT(sampleRow == cachedSliceProbabilities.rows);
}

//Describes the labels actually used to train the model; absent (hidden) segments shown as '-'
QString MLInterface::describeSample(const QVector<LabelledPoint> &trainingLabels, const QVector<bool> &trained) const
{
    const QList<Segment *> segments = m_project->segments();
    const int segmentCount = m_project->segmentCount();
    if (trainingLabels.count() == 0)
    {
        return "[Not Defined]";
    }
    else
    {
        int minSlice = 9999999;
        int maxSlice = -1;
        QVector<int> counts(segmentCount, 0);

        for (int i = 0; i < trainingLabels.count(); i++)
        {
            if (trainingLabels[i].z < minSlice)
                minSlice = trainingLabels[i].z;
            if (trainingLabels[i].z > maxSlice)
                maxSlice = trainingLabels[i].z;
            counts[trainingLabels[i].segment]++;
        }

        QStringList parts;
        QStringList absentNames;
        for (int s = 0; s < segmentCount; s++)
        {
            if (trained.at(s))
            {
                parts << QString::number(counts.at(s));
            }
            else
            {
                parts << QStringLiteral("-");
                absentNames << segments[s]->name;
            }
        }

        QString details = parts.join(",");

        QString description;
        if (minSlice < maxSlice)
            description = QString("%1 samples (%2) slices %3-%4")
                          .arg(trainingLabels.count())
                          .arg(details)
                          .arg(minSlice + 1)
                          .arg(maxSlice + 1);
        else
            description = QString("%1 samples (%2) slice %3")
                          .arg(trainingLabels.count())
                          .arg(details)
                          .arg(minSlice + 1);

        if (!absentNames.isEmpty())
            description += QString("; absent: %1").arg(absentNames.join(", "));

        return description;
    }
}

void MLInterface::updateStatusLabel()
{
    if (!m_listener)
    {
        return;
    }
    if (rf->isValid())
        m_listener->statusChanged(QString("Trained on ") + m_trainedDescription);
    else
        m_listener->statusChanged("Not trained, no sample");
}


void MLInterface::createSingletonsIfNeeded()
{
    PixelBuffersLocker pixelsLocker(*m_project);
    QImage &colourBuffer = m_project->colourArray();
    const ProjectSlices slices = m_project->slices();
    const ProjectGeometry geometry = m_project->geometry();
    if (data == nullptr)
    {
        bool isGrey = false;
        if (colourBuffer.format() == QImage::Format_Indexed8)
        {
            if (colourBuffer.allGray()) isGrey = true;
        }
        else
        {
            if (colourBuffer.isGrayscale()) isGrey = true;
        }

        data = new MLCachedAccess(m_project, slices.fileCount, !isGrey, geometry.fwidth, geometry.fheight, geometry.colMonoScale, m_project->outputSettings().zDownsample);
        data->setFeaturesInUseChanged([this]()
        {
            resetRFAndSample();
        });

        if (m_listener)
        {
            m_listener->featureDataReplaced();
        }
    }

    if (m_listener)
    {
        m_listener->featureTableNeeded(data);
    }
}


void MLInterface::calculateFeatureData(const QList<int> &selectedSlices)
{
    CacheFailureBatch cacheFailures; // one warning for the run
    runStoppingIfCacheTooSmall([&]()
    {
        const ProjectSlices slices = m_project->slices();
        createSingletonsIfNeeded();
        saveChangedSliceData(*m_project, m_project->currentFile());

        MLProgress::show("Initialising", "", "Calculating Feature Data");
        int featureCount = data->getFeatureCount();
        for (int k = 0; k < slices.files.count(); k++)
        {
            if (selectedSlices.contains(k))
            {
                for (int i = 0; i < featureCount; i++)
                {
                    MLProgress::setHighLevelText(QString("Slice %1 Feature: %2").arg(k).arg(data->getFeature(i)->getPrettyFullName()));

                    float dummy = data->getFeatureValueAt(0, 0, k, i);
                    Q_UNUSED(dummy);
                }
            }
            if (MLProgress::isCancelled())
                break;
        }
        MLProgress::hide();
    }, true);
}

void MLInterface::autoSampleTrainAndGenerate(const QList<int> &selectedSlices)
{
    CacheFailureBatch cacheFailures; // one warning for the run
    runStoppingIfCacheTooSmall([&]()
    {
        const QList<Segment *> segments = m_project->segments();
        const int segmentCount = m_project->segmentCount();
        if (selectedSlices.count() != 1)
            return;

        if (!selectedSlices.contains(m_project->currentFile()))
            return;


        if (!sample(selectedSlices, true, false))
            return;

        if (!train(false))
            return;

        computeSliceProbabilitiesFromVotes(m_project->currentFile());

        for (int i = 0; i < segmentCount; i++)
        {
            if (!segments[i]->locked)
                saveSegmentImage(*m_project, m_project->currentFile(), i);
        }

        if (m_listener)
        {
            m_listener->currentSliceGenerated();
        }
        updateStatusLabel();
        MLProgress::hide();
    }, true);
}

void MLInterface::resizeCache()
{
    m_probabilitiesTooBigFor = -1; // a larger cache may hold it now
    if (data != nullptr)
        data->resizeCache();
}

void MLInterface::dropStandInsIfFilesReadAgain()
{
    const QSet<QString> unreadableNow = m_project->unreadableFiles();
    QSet<QString> readAgain = m_unreadableFilesSeen;
    readAgain.subtract(unreadableNow);
    if (!readAgain.isEmpty())
    {
        resetCachedData(); // its black stand-in, and what was worked out from it, go
    }
    m_unreadableFilesSeen = unreadableNow;
}

bool MLInterface::runStoppingIfCacheTooSmall(const std::function<void()> &work, bool reloadCurrentSlice)
{
    dropStandInsIfFilesReadAgain();
    const auto noteUnreadable = qScopeGuard([this]()
    {
        m_unreadableFilesSeen.unite(m_project->unreadableFiles());
    });
    try
    {
        work();
        return true;
    }
    catch (const MLCacheTooSmall &)
    {
        MLProgress::hide();
        resetCachedData(); // no slice left half worked out
        if (reloadCurrentSlice)
        {
            loadSliceData(*m_project, m_project->currentFile());
        }
        showMessageBox(cacheTooSmallMessage());
        return false;
    }
}



bool MLInterface::sample(const QList<int> &selectedSlices, bool incremental, bool noMessages)
{
    const int segmentCount = m_project->segmentCount();
    const ProjectSlices slices = m_project->slices();
    if (segmentCount < 2)
    {
        if (!noMessages) showMessageBox(QString("You need at least two segments to perform training"));
        return false;
    }

    qCDebug(lcMl) << "Feature count " << data->getFeaturesInUse().count();
    if (data->getFeaturesInUse().count() == 0)
    {
        if (!noMessages) showMessageBox("At least one active feature is required to perform training");
        return false;
    }

    MLProgress::show("Collecting training data", "", "Train");

    if (incremental)
    {
        //remove any labels in selected files
        for (int k = 0; k < slices.files.count(); k++)
        {
            if (selectedSlices.contains(k))
            {
                labels.removeIf([k](const LabelledPoint & item)
                {
                    return item.z == k;
                });

            }
        }
    }
    else
    {
        labels.clear();
    }

    auto newLabels = generateLabels(*m_project, selectedSlices, samplePercent, [](int slice)
    {
        MLProgress::setDetailText(QString("Slice %1").arg(slice));
    });
    labels.append(newLabels);
    return true;

}


bool MLInterface::train(bool noMessages)
{
    const QList<Segment *> segments = m_project->segments();
    const int segmentCount = m_project->segmentCount();
    const ProjectSlices slices = m_project->slices();
    const ProjectGeometry geometry = m_project->geometry();
    //Hidden segments are absent from ML work - only labels for visible segments are used
    const QVector<bool> active = activeSegments();
    if (active.count(true) < 2)
    {
        MLProgress::hide();
        if (!noMessages) showMessageBox("At least two visible segments are required for ML training. Hidden segments are treated as absent.");
        return false;
    }

    QVector<LabelledPoint> trainingLabels;
    {
        //scoped so the temporary index vectors are freed before feature extraction
        QVector<int> labelSegments;
        labelSegments.reserve(labels.count());
        for (const LabelledPoint &point : std::as_const(labels))
            labelSegments.append(point.segment);

        QVector<int> counts;
        const QVector<int> trainingRows = MLSegmentValues::selectTrainingRows(labelSegments, active, &counts);

        const QList<int> shortSegments = MLSegmentValues::segmentsShortOfSamples(counts, active, 2);
        if (!shortSegments.isEmpty())
        {
            QStringList names;
            for (int s : shortSegments)
                names.append(segments[s]->name);

            MLProgress::hide();
            if (!noMessages)
                showMessageBox(QString("You need at least two samples in each visible segment to perform training. Too few samples: %1. "
                                "Add samples, or hide any segment that is absent from the region of interest.")
                        .arg(names.join(", ")));
            return false;
        }

        trainingLabels.reserve(trainingRows.count());
        for (int row : trainingRows)
            trainingLabels.append(labels.at(row));
    }

    QList<int> featureIDs = data->getFeaturesInUse();
    int featureCount = featureIDs.count();

    cv::Mat trainingDataMat(trainingLabels.count(), featureCount, CV_32F);
    cv::Mat labelsMat(trainingLabels.count(), 1, CV_32S);

    QVector<QVector<int>> sampleRowsBySlice(slices.fileCount);
    for (int i = 0; i < trainingLabels.count(); i++)
    {
        const LabelledPoint &point = trainingLabels.at(i);
        Q_ASSERT(point.x >= 0 && point.x < geometry.fwidth);
        Q_ASSERT(point.y >= 0 && point.y < geometry.fheight);
        Q_ASSERT(point.z >= 0 && point.z < slices.fileCount);
        labelsMat.at<int>(i, 0) = point.segment;
        sampleRowsBySlice[point.z].append(i);
    }

    qint64 trainingTargetTiles = 0;
    qint64 trainingPossibleTiles = 0;
    qint64 uniqueTrainingPixels = 0;
    int sampledSliceCount = 0;
    int processedSampleCount = 0;
    int trainingTileSize = 0;

    {
        const bool oldPartialTileLogging =
            data->isPartialFeatureTileLoggingEnabled();
        data->setPartialFeatureTileLoggingEnabled(false);
        const auto restorePartialTileLogging = qScopeGuard(
                                                   [&]()
        {
            data->setPartialFeatureTileLoggingEnabled(
                oldPartialTileLogging);
        });

        for (int sliceID = 0;
                sliceID < sampleRowsBySlice.size();
                sliceID++)
        {
            const QVector<int> &sampleRows =
                sampleRowsBySlice.at(sliceID);
            if (sampleRows.isEmpty())
                continue;

            QByteArray excludedPixels(
                static_cast<qsizetype>(geometry.fwidth) * geometry.fheight,
                static_cast<char>(1));
            for (int sampleRow : sampleRows)
            {
                const LabelledPoint &point =
                    trainingLabels.at(sampleRow);
                excludedPixels[
                    static_cast<qsizetype>(point.y) * geometry.fwidth
                    + point.x] = 0;
            }

            const MLROISlice roi(
                geometry.fwidth,
                geometry.fheight,
                excludedPixels);
            if (!roi.isValid())
            {
                MLProgress::hide();
                if (!noMessages)
                {
                    showMessageBox(
                        QString(
                            "Could not create training ROI for "
                            "slice %1")
                        .arg(sliceID + 1));
                }
                return false;
            }

            sampledSliceCount++;
            uniqueTrainingPixels += roi.activePixelCount();
            trainingTargetTiles += roi.targetTileCount();
            trainingPossibleTiles += roi.totalTileCount();
            trainingTileSize = roi.tileSize();

            MLProgress::setHighLevelText(
                QString("Fetching features for training %1%")
                .arg(
                    (processedSampleCount * 100)
                    / trainingLabels.count()));
            MLProgress::setDetailText(
                QString(
                    "Slice %1: %2 samples in %3 feature tiles")
                .arg(sliceID + 1)
                .arg(sampleRows.count())
                .arg(roi.targetTileCount()));

            QVector<cv::Mat> featureSlices;
            featureSlices.reserve(featureCount);
            for (int featureID : featureIDs)
            {
                featureSlices.append(
                    data->getROISliceFeature(
                        sliceID,
                        featureID,
                        roi));
            }

            for (int sampleRow : sampleRows)
            {
                const LabelledPoint &point =
                    trainingLabels.at(sampleRow);
                for (int feature = 0;
                        feature < featureCount;
                        feature++)
                {
                    trainingDataMat.at<float>(
                        sampleRow,
                        feature) =
                            featureSlices.at(feature)
                            .at<float>(point.y, point.x);
                }
            }

            processedSampleCount += sampleRows.count();
        }
    }

    qCDebug(lcMl) << "ML training feature ROIs:"
             << trainingLabels.count() << "samples at"
             << uniqueTrainingPixels << "unique pixels"
             << "- target tiles:" << trainingTargetTiles
             << "of" << trainingPossibleTiles
             << "across" << sampledSliceCount << "slices"
             << "- tile size:" << trainingTileSize;

    MLProgress::setHighLevelText(QString("Training..."));
    MLProgress::setDetailText(QString(""));

    invalidateProbabilityCache();

    rf.reset(new MLParallelForest());
    rf->setShardCount(qMax(1, QThread::idealThreadCount() / 2));
    rf->setTreeCount(treeCount);
    rf->setMinSampleCount(minSampleCount);
    rf->setMaxDepth(treeDepth);

    if (!rf->train(*m_project, trainingDataMat, labelsMat, segmentCount))
    {
        m_trainedSegments.clear();
        m_trainedDescription.clear();
        updateStatusLabel();
        if (!noMessages) MLProgress::hide();
        if (!noMessages) showMessageBox("Training failed");
        return false;
    }

    m_trainedSegments = active;
    m_trainedDescription = describeSample(trainingLabels, active);
    invalidateProbabilityCache();
    return true;
}

void MLInterface::doImportances()
{
    for (int i = 0; i < data->getFeatureCount(); i++)
        data->getFeature(i)->setImportance(-1);

    if (!rf || !rf->isValid())
    {
        if (m_listener)
        {
            m_listener->importancesChanged();
        }
        return;
    }

    cv::Mat importances = rf->getVarImportance();
    if (importances.empty())
    {
        if (m_listener)
        {
            m_listener->importancesChanged();
        }
        return;
    }

    double total = cv::sum(importances)[0];
    if (total <= 0.0)
    {
        if (m_listener)
        {
            m_listener->importancesChanged();
        }
        return;
    }

    auto featureIDs = data->getFeaturesInUse();

    for (int i = 0; i < importances.rows; ++i)
    {
        float score = importances.at<float>(i, 0);
        float pct = 100.0f * score / static_cast<float>(total);
        data->getFeature(featureIDs[i])->setImportance(static_cast<int>(pct));
    }

    if (m_listener)
    {
        m_listener->importancesChanged();
    }
}

void MLInterface::sampleAndTrain(const QList<int> &selectedSlices, bool incremental, bool autoGen)
{
    CacheFailureBatch cacheFailures; // one warning for the run
    runStoppingIfCacheTooSmall([&]()
    {
        createSingletonsIfNeeded();
        saveChangedSliceData(*m_project, m_project->currentFile());

        if (autoGen)
        {
            autoSampleTrainAndGenerate(selectedSlices);
        }
        else
        {
            if (!sample(selectedSlices, incremental, false))
                return;

            if (!train(false))
                return;

            updateStatusLabel();

            //zero all old importances
            doImportances();
            MLProgress::hide();
        }
    }, true);
}

void MLInterface::doPreset(int presetCode, const std::function<bool()> &confirmReplace)
{
    MLFeaturePresets::Preset preset = (MLFeaturePresets::Preset)presetCode;

    if (data == nullptr) return;

    if (data->getFeatureCount() != 0)
    {
        if (!confirmReplace())
            return;
    }

    data->clearFeatures();

    //Use a loop and add features to include them all along with their prereqs
    QList<MLFeature *> newList = MLFeaturePresets::getPresetFeatureList(preset);

    // addFeature() deletes a feature already present (one added earlier as another's dependency) and
    // returns the index of the one kept: use that index, never the listed object, which may be gone
    QList<int> featureIndexes;
    for (int i = 0; i < newList.count(); i++)
    {
        featureIndexes.append(data->addFeature(newList[i]));
    }

    for (int featureIndex : featureIndexes)
    {
        data->setFeatureInUse(featureIndex, true);
    }
    if (m_listener)
    {
        m_listener->featuresChanged();
    }

    resetRFAndSample();
}



//Recalc brush stuff


void MLInterface::invalidateProbabilityCache()
{
    cachedSliceProbabilities.release();
    cachedProbabilityExcludedPixels.clear();
    cachedProbabilitySliceID = -1;
    cachedProbabilitySliceValid = false;
    cachedProbabilityRestricted = false;
}

bool MLInterface::buildSliceSampleMatrix(
    int sliceID,
    cv::Mat &samples,
    const MLROISlice *roi)
{
    const ProjectGeometry geometry = m_project->geometry();
    if (data == nullptr)
        return false;

    QList<int> featureIndices = data->getFeaturesInUse();
    const int numFeatures = featureIndices.count();
    const int numPixels = geometry.fwidth * geometry.fheight;

    if (numFeatures < 1 || numPixels < 1)
        return false;

    if (roi != nullptr
            && (!roi->isValid()
                || roi->width() != geometry.fwidth
                || roi->height() != geometry.fheight))
    {
        return false;
    }

    const int numSamples =
        roi != nullptr ? roi->activePixelCount() : numPixels;
    const QByteArray *excludedPixels =
        roi != nullptr ? &roi->excludedPixels() : nullptr;

    QVector<cv::Mat> featureSlices;
    featureSlices.reserve(numFeatures);

    for (int f = 0; f < numFeatures; ++f)
    {
        if (roi != nullptr)
        {
            featureSlices.append(
                data->getROISliceFeature(
                    sliceID,
                    featureIndices[f],
                    *roi));
        }
        else
        {
            featureSlices.append(
                data->getWholeSliceFeature(sliceID, featureIndices[f]));
        }
    }

    samples.create(numSamples, numFeatures, CV_32F);

    int sampleRow = 0;
    for (int y = 0; y < geometry.fheight; ++y)
    {
        for (int x = 0; x < geometry.fwidth; ++x)
        {
            const int pixel = y * geometry.fwidth + x;
            if (excludedPixels != nullptr && excludedPixels->at(pixel) != 0)
                continue;

            float *sample = samples.ptr<float>(sampleRow);

            for (int f = 0; f < numFeatures; ++f)
            {
                const float *srcRow = featureSlices[f].ptr<float>(y);
                sample[f] = srcRow[x];
            }
            sampleRow++;
        }
    }
    Q_ASSERT(sampleRow == samples.rows);

    return true;
}

bool MLInterface::ensureSliceProbabilityCache(
    int sliceID,
    const MLROISlice *roi)
{
    if (data == nullptr)
        return false;

    if (!rf || !rf->isValid())
        return false;

    const bool restricted = roi != nullptr;
    if (cachedProbabilitySliceValid
            && cachedProbabilitySliceID == sliceID
            && cachedProbabilityRestricted == restricted)
    {
        if (!restricted
                || cachedProbabilityExcludedPixels == roi->excludedPixels())
        {
            return true;
        }
    }

    if (sliceID == m_probabilitiesTooBigFor)
        return false; // already found too big for the cache: the user has been told

    //Read only on a cache miss: the brush calls this once per pixel
    const int segmentCount = m_project->segmentCount();
    const ProjectGeometry geometry = m_project->geometry();

    cv::Mat samples;
    try
    {
        if (!buildSliceSampleMatrix(sliceID, samples, roi))
            return false;
    }
    catch (const MLCacheTooSmall &)
    {
        resetCachedData();
        m_probabilitiesTooBigFor = sliceID;
        showMessageBox(cacheTooSmallMessage());
        return false;
    }

    if (restricted)
    {
        MLROISlice featureROI = *roi;
        const int xyHalo = data->getRequiredXYHalo();
        featureROI.addHaloPixels(xyHalo);

        qCDebug(lcMl) << "ML prediction pixels:" << samples.rows
                 << "of" << roi->totalPixelCount()
                 << "- target tiles:" << roi->targetTileCount()
                 << "of" << roi->totalTileCount()
                 << "- tile size:" << roi->tileSize()
                 << "- feature halo:" << featureROI.haloTileCount()
                 << "tiles for"
                 << (xyHalo < 0 ? QStringLiteral("global support")
                     : QStringLiteral("%1 px").arg(xyHalo));
    }

    cv::Mat probabilities;
    if (samples.rows > 0)
    {
        MLProgress::setDetailText(
            QStringLiteral("Running ML model on %1 of %2 pixels")
            .arg(samples.rows)
            .arg(geometry.fwidth * geometry.fheight));

        if (!rf->predictProbabilities(samples, probabilities))
            return false;
    }
    else
    {
        probabilities.create(0, segmentCount, CV_32F);
    }

    cachedSliceProbabilities = probabilities;
    cachedProbabilityExcludedPixels =
        restricted ? roi->excludedPixels() : QByteArray();
    cachedProbabilitySliceID = sliceID;
    cachedProbabilitySliceValid = true;
    cachedProbabilityRestricted = restricted;

    return true;
}

//Returns false if no values could be computed - the caller must then write nothing
//Called per pixel: the caller passes its own copies of the project values
bool MLInterface::getProbabilitiesAllSegments(int x, int y, int z, int *segBuffer, const ProjectGeometry &geometry,
                                              const QList<Segment *> &segments, int segmentCount)
{
    if (segBuffer == nullptr)
        return false;

    for (int i = 0; i < segmentCount; i++)
        segBuffer[i] = 0;

    if (data == nullptr || !rf || !rf->isValid())
        return false;

    if (x < 0 || x >= geometry.fwidth || y < 0 || y >= geometry.fheight)
        return false;

    if (!visibilityMatchesTrainedSegments(segments, segmentCount))
        return false;

    if (!ensureSliceProbabilityCache(z))
        return false;

    const int row = y * geometry.fwidth + x;
    const float *probRow = cachedSliceProbabilities.ptr<float>(row);

    //Called per pixel, so refill a reused buffer rather than allocating
    m_writableScratch.resize(segmentCount);
    for (int s = 0; s < segmentCount; s++)
        m_writableScratch[s] = !segments[s]->locked;

    //Caller (recalc brush) writes only unlocked segments
    MLSegmentValues::probabilitiesToSegmentValues(
        probRow,
        segmentCount,
        m_trainedSegments,
        m_writableScratch,
        segBuffer);
    return true;
}

bool MLInterface::visibilityMatchesTrainedSegments() const
{
    return visibilityMatchesTrainedSegments(m_project->segments(), m_project->segmentCount());
}

bool MLInterface::visibilityMatchesTrainedSegments(const QList<Segment *> &segments, int segmentCount) const
{
    if (m_trainedSegments.size() != segmentCount)
        return false;

    for (int s = 0; s < segmentCount; s++)
    {
        if (m_trainedSegments.at(s) != segments[s]->activated)
            return false;
    }
    return true;
}

QVector<bool> MLInterface::activeSegments() const
{
    const QList<Segment *> segments = m_project->segments();
    const int segmentCount = m_project->segmentCount();
    QVector<bool> active(segmentCount, false);
    for (int s = 0; s < segmentCount; s++)
        active[s] = segments[s]->activated;
    return active;
}

QVector<bool> MLInterface::writableSegments() const
{
    const QList<Segment *> segments = m_project->segments();
    const int segmentCount = m_project->segmentCount();
    QVector<bool> writable(segmentCount, false);
    for (int s = 0; s < segmentCount; s++)
        writable[s] = !segments[s]->locked;
    return writable;
}

bool MLInterface::floodFillMask(
    int x,
    int y,
    int maskId,
    int seedRadius,
    int segmentationInfluencePercent,
    int grabCutIterations,
    bool fillHoles,
    QString *errorMessage)
{
    CacheFailureBatch cacheFailures; // one warning for the run
    const auto fill = [&]() -> bool
    {
        PixelBuffersLocker pixelsLocker(*m_project);
        QList<QImage *> &greyArrays = m_project->greyArrays();
        QImage &colourBuffer = m_project->colourArray();
        QByteArray &maskBuffer = m_project->masks();
        const QList<Mask *> maskSettings = m_project->maskSettings();
        const int maxUsedMask = m_project->maxUsedMask();
        const int segmentCount = m_project->segmentCount();
        const ProjectGeometry geometry = m_project->geometry();
        if (errorMessage != nullptr)
        {
            errorMessage->clear();
        }

        if (x < 0 || x >= geometry.fwidth || y < 0 || y >= geometry.fheight)
        {
            return false;
        }
        if (maskId < 0 || maskId > maxUsedMask || maskId >= maskSettings.count())
        {
            if (errorMessage != nullptr)
            {
                *errorMessage = QStringLiteral("The destination mask is invalid");
            }
            return false;
        }
        if (maskBuffer.size() != geometry.fwidth * geometry.fheight
                || greyArrays.count() != segmentCount
                || colourBuffer.isNull())
        {
            if (errorMessage != nullptr)
            {
                *errorMessage = QStringLiteral("The current slice data is unavailable");
            }
            return false;
        }

        cv::Mat sourceProbability = cv::Mat::zeros(geometry.fheight, geometry.fwidth, CV_8UC1);
        QImage ctImage;
        int sourceSegment = -1;
        {
            const QVector<int> segmentAssignments = getSegmentMap(*m_project);
            sourceSegment = segmentAssignments.at(y * geometry.fwidth + x);
            if (sourceSegment < 0 || sourceSegment >= segmentCount)
            {
                if (errorMessage != nullptr)
                {
                    *errorMessage = QStringLiteral("The clicked pixel is not assigned to an active segment");
                }
                return false;
            }

            for (int rowIndex = 0; rowIndex < geometry.fheight; rowIndex++)
            {
                const uchar *sourceRow = greyArrays[sourceSegment]->constScanLine(rowIndex);
                memcpy(
                    sourceProbability.ptr<uchar>(rowIndex),
                    sourceRow,
                    static_cast<size_t>(geometry.fwidth));
            }

            ctImage = colourBuffer.convertToFormat(QImage::Format_Grayscale8).scaled(
                          geometry.fwidth,
                          geometry.fheight,
                          Qt::IgnoreAspectRatio,
                          Qt::SmoothTransformation);
        }

        if (ctImage.isNull())
        {
            if (errorMessage != nullptr)
            {
                *errorMessage = QStringLiteral("The current CT image could not be prepared");
            }
            return false;
        }

        cv::Mat ctIntensity = cv::Mat::zeros(geometry.fheight, geometry.fwidth, CV_8UC1);
        for (int rowIndex = 0; rowIndex < geometry.fheight; rowIndex++)
        {
            memcpy(
                ctIntensity.ptr<uchar>(rowIndex),
                ctImage.constScanLine(rowIndex),
                static_cast<size_t>(geometry.fwidth));
        }

        const int influence = qBound(0, segmentationInfluencePercent, 100);
        cv::Mat weightedProbability = cv::Mat::zeros(geometry.fheight, geometry.fwidth, CV_8UC1);
        for (int rowIndex = 0; rowIndex < geometry.fheight; rowIndex++)
        {
            const uchar *sourceRow = sourceProbability.ptr<uchar>(rowIndex);
            uchar *weightedRow = weightedProbability.ptr<uchar>(rowIndex);
            for (int columnIndex = 0; columnIndex < geometry.fwidth; columnIndex++)
            {
                const int centredValue = static_cast<int>(sourceRow[columnIndex]) - 128;
                weightedRow[columnIndex] = static_cast<uchar>(
                                               qBound(0, 128 + qRound(centredValue * influence / 100.0), 255));
            }
        }

        cv::Mat smoothedProbability;
        cv::GaussianBlur(
            weightedProbability,
            smoothedProbability,
            cv::Size(),
            1.2,
            1.2,
            cv::BORDER_REPLICATE);

        std::vector<cv::Mat> grabCutChannels
        {
            ctIntensity,
            weightedProbability,
            smoothedProbability
        };
        cv::Mat grabCutImage;
        cv::merge(grabCutChannels, grabCutImage);

        cv::Mat grabCutMask(
            geometry.fheight,
            geometry.fwidth,
            CV_8UC1,
            cv::Scalar(cv::GC_PR_BGD));
        cv::circle(
            grabCutMask,
            cv::Point(x, y),
            qMax(2, seedRadius * 3),
            cv::Scalar(cv::GC_PR_FGD),
            cv::FILLED);
        for (int rowIndex = 0; rowIndex < geometry.fheight; rowIndex++)
        {
            const uchar *sourceRow = sourceProbability.ptr<uchar>(rowIndex);
            uchar *maskRow = grabCutMask.ptr<uchar>(rowIndex);
            for (int columnIndex = 0; columnIndex < geometry.fwidth; columnIndex++)
            {
                if (sourceRow[columnIndex] <= 25)
                {
                    maskRow[columnIndex] = cv::GC_BGD;
                }
            }
        }

        grabCutMask.row(0).setTo(cv::GC_BGD);
        grabCutMask.row(geometry.fheight - 1).setTo(cv::GC_BGD);
        grabCutMask.col(0).setTo(cv::GC_BGD);
        grabCutMask.col(geometry.fwidth - 1).setTo(cv::GC_BGD);
        cv::circle(
            grabCutMask,
            cv::Point(x, y),
            qMax(1, seedRadius),
            cv::Scalar(cv::GC_FGD),
            cv::FILLED);

        cv::Mat backgroundModel;
        cv::Mat foregroundModel;
        try
        {
            cv::grabCut(
                grabCutImage,
                grabCutMask,
                cv::Rect(),
                backgroundModel,
                foregroundModel,
                qMax(1, grabCutIterations),
                cv::GC_INIT_WITH_MASK);
        }
        catch (const cv::Exception &exception)
        {
            if (errorMessage != nullptr)
            {
                *errorMessage = QStringLiteral("The flood fill failed: %1")
                                .arg(QString::fromUtf8(exception.what()));
            }
            return false;
        }

        cv::Mat foregroundPixels;
        cv::compare(grabCutMask, cv::GC_FGD, foregroundPixels, cv::CMP_EQ);
        cv::Mat probableForeground;
        cv::compare(grabCutMask, cv::GC_PR_FGD, probableForeground, cv::CMP_EQ);
        cv::bitwise_or(foregroundPixels, probableForeground, foregroundPixels);

        cv::Mat componentLabels;
        cv::connectedComponents(foregroundPixels, componentLabels, 8, CV_32S);
        const int componentLabel = componentLabels.at<int>(y, x);
        if (componentLabel == 0)
        {
            if (errorMessage != nullptr)
            {
                *errorMessage = QStringLiteral("The flood fill did not retain the clicked position");
            }
            return false;
        }

        cv::Mat selectedComponent;
        cv::compare(componentLabels, componentLabel, selectedComponent, cv::CMP_EQ);
        if (fillHoles)
        {
            std::vector<std::vector<cv::Point>> contours;
            cv::findContours(
                selectedComponent.clone(),
                contours,
                cv::RETR_EXTERNAL,
                cv::CHAIN_APPROX_SIMPLE);
            selectedComponent.setTo(0);
            cv::drawContours(
                selectedComponent,
                contours,
                -1,
                cv::Scalar(255),
                cv::FILLED);
        }

        bool changed = false;
        {
            uchar *maskData = reinterpret_cast<uchar *>(maskBuffer.data());
            for (int rowIndex = 0; rowIndex < geometry.fheight; rowIndex++)
            {
                const uchar *componentRow = selectedComponent.ptr<uchar>(rowIndex);
                const int maskRow = geometry.fheight - rowIndex - 1;
                for (int columnIndex = 0; columnIndex < geometry.fwidth; columnIndex++)
                {
                    if (componentRow[columnIndex] == 0)
                    {
                        continue;
                    }

                    const int maskPosition = maskRow * geometry.fwidth + columnIndex;
                    const int oldMaskId = maskData[maskPosition];
                    if (oldMaskId <= maxUsedMask
                            && !maskSettings[oldMaskId]->lock
                            && oldMaskId != maskId)
                    {
                        maskData[maskPosition] = static_cast<uchar>(maskId);
                        changed = true;
                    }
                }
            }

            if (changed)
            {
                m_project->setMasksDirty(true);
                m_project->setMasksUndoDirty(true);
            }
        }

        return changed;
    };
    try
    {
        return fill();
    }
    catch (const MLCacheTooSmall &)
    {
        resetCachedData();
        if (errorMessage != nullptr)
        {
            *errorMessage = cacheTooSmallMessage();
        }
        return false;
    }
}
