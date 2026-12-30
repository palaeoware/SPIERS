/**
 * @file
 * Source: Mlparallelforest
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
#include "ml/mlparallelforest.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QDebug>
#include "app/globals.h"
#include "app/logging.h"
#include "project/projectmanager.h"

MLParallelForest::MLParallelForest()
{
}

MLParallelForest::~MLParallelForest()
{
    clear();
}

void MLParallelForest::clear()
{
    m_shards.clear();
    m_classCount = 0;
}

bool MLParallelForest::isValid() const
{
    if (m_shards.isEmpty())
        return false;

    for (const Shard &shard : m_shards)
    {
        if (shard.model.empty())
            return false;
    }

    return true;
}

void MLParallelForest::setShardCount(int shardCount)
{
    if (shardCount < 1)
        shardCount = 1;

    m_shardCount = shardCount;

    qCDebug(lcMl) << "Shard count now " << shardCount;
}

int MLParallelForest::getShardCount() const
{
    return m_shardCount;
}

void MLParallelForest::setTreeCount(int treeCount)
{
    if (treeCount < 1)
        treeCount = 1;

    m_treeCount = treeCount;
}

int MLParallelForest::getTreeCount() const
{
    return m_treeCount;
}

void MLParallelForest::setMinSampleCount(int minSampleCount)
{
    if (minSampleCount < 1)
        minSampleCount = 1;

    m_minSampleCount = minSampleCount;
}

int MLParallelForest::getMinSampleCount() const
{
    return m_minSampleCount;
}

void MLParallelForest::setMaxDepth(int maxDepth)
{
    if (maxDepth < 1)
        maxDepth = 1;

    m_maxDepth = maxDepth;
}

int MLParallelForest::getMaxDepth() const
{
    return m_maxDepth;
}

int MLParallelForest::getClassCount() const
{
    return m_classCount;
}

int MLParallelForest::getTotalTreeCount() const
{
    int total = 0;
    for (const Shard &shard : m_shards)
        total += shard.treeCount;
    return total;
}

QList<int> MLParallelForest::splitTreeCounts(int totalTreeCount, int shardCount)
{
    QList<int> counts;

    if (shardCount < 1)
        shardCount = 1;
    if (totalTreeCount < 1)
        totalTreeCount = 1;

    counts.reserve(shardCount);

    const int base = totalTreeCount / shardCount;
    const int remainder = totalTreeCount % shardCount;

    for (int i = 0; i < shardCount; ++i)
    {
        int count = base;
        if (i < remainder)
            ++count;

        if (count < 1)
            count = 1;

        counts.append(count);
    }

    return counts;
}

MLParallelForest::Shard MLParallelForest::trainOneShard(Project &project, const cv::Mat &trainData,
                                                        const cv::Mat &labels,
                                                        int treeCount,
                                                        int minSampleCount,
                                                        int maxDepth)
{
    const int segmentCount = project.segmentCount();
    Shard shard;
    shard.treeCount = treeCount;
    shard.model = cv::ml::RTrees::create();

    shard.model->setCalculateVarImportance(true);
    shard.model->setMaxDepth(maxDepth);
    shard.model->setMinSampleCount(minSampleCount);
    shard.model->setRegressionAccuracy(0.0f);
    shard.model->setUseSurrogates(false);
    shard.model->setMaxCategories(segmentCount);
    shard.model->setTermCriteria(cv::TermCriteria(cv::TermCriteria::MAX_ITER, treeCount, 0));

    cv::Ptr<cv::ml::TrainData> td = cv::ml::TrainData::create(
                                        trainData,
                                        cv::ml::ROW_SAMPLE,
                                        labels
                                    );

    shard.model->train(td);

    return shard;
}

bool MLParallelForest::train(Project &project, const cv::Mat &trainData,
                             const cv::Mat &labels,
                             int classCount)
{
    clear();

    if (trainData.empty())
        return false;
    if (labels.empty())
        return false;
    if (trainData.rows != labels.rows)
        return false;
    if (labels.cols != 1)
        return false;
    if (classCount < 1)
        return false;

    QList<int> treeCounts = splitTreeCounts(m_treeCount, m_shardCount);

    QVector<QFuture<Shard>> futures;
    futures.reserve(treeCounts.count());

    for (int i = 0; i < treeCounts.count(); ++i)
    {
        const int shardTreeCount = treeCounts[i];

        futures.append(QtConcurrent::run(
                           [trainData, labels, shardTreeCount, &project, this]() -> Shard
        {
            return trainOneShard(project,
                       trainData,
                       labels,
                       shardTreeCount,
                       m_minSampleCount,
                       m_maxDepth
                   );
        }));
    }

    m_shards.reserve(treeCounts.count());

    for (int i = 0; i < futures.count(); ++i)
    {
        futures[i].waitForFinished();
        Shard shard = futures[i].result();

        if (shard.model.empty())
        {
            clear();
            return false;
        }

        m_shards.append(shard);
    }

    m_classCount = classCount;
    return true;
}

bool MLParallelForest::convertRawVotesToSampleClassVotes(const cv::Mat &rawVotes,
                                                         int classCount,
                                                         cv::Mat &sampleVotes)
{
    if (rawVotes.empty())
        return false;
    if (rawVotes.rows < 2)
        return false;
    if (classCount < 1)
        return false;
    if (rawVotes.type() != CV_32S)
        return false;

    const int voteCols = rawVotes.cols;
    const int sampleCount = rawVotes.rows - 1;

    sampleVotes = cv::Mat::zeros(sampleCount, classCount, CV_32S);

    const int *labelRow = rawVotes.ptr<int>(0);

    for (int sample = 0; sample < sampleCount; ++sample)
    {
        const int *srcRow = rawVotes.ptr<int>(sample + 1);
        int *dstRow = sampleVotes.ptr<int>(sample);

        for (int col = 0; col < voteCols; ++col)
        {
            const int label = labelRow[col];

            if (label >= 0 && label < classCount)
                dstRow[label] += srcRow[col];
        }
    }

    return true;
}

bool MLParallelForest::predictProbabilities(const cv::Mat &samples,
                                            cv::Mat &probabilities) const
{
    probabilities.release();

    if (!isValid())
        return false;
    if (samples.empty())
        return false;
    if (m_classCount < 1)
        return false;

    QVector<QFuture<cv::Mat>> futures;
    futures.reserve(m_shards.count());

    for (int i = 0; i < m_shards.count(); ++i)
    {
        const Shard shard = m_shards[i];

        futures.append(QtConcurrent::run(
                           [shard, samples]() -> cv::Mat
        {
            cv::Mat rawVotes;
            shard.model->getVotes(samples, rawVotes, 0);
            return rawVotes;
        }));
    }

    cv::Mat totalVotes = cv::Mat::zeros(samples.rows, m_classCount, CV_32S);

    for (int i = 0; i < futures.count(); ++i)
    {
        futures[i].waitForFinished();
        cv::Mat rawVotes = futures[i].result();

        cv::Mat shardVotes;
        if (!convertRawVotesToSampleClassVotes(rawVotes, m_classCount, shardVotes))
        {
            probabilities.release();
            return false;
        }

        totalVotes += shardVotes;
    }

    const int totalTreeCount = getTotalTreeCount();
    if (totalTreeCount < 1)
    {
        probabilities.release();
        return false;
    }

    probabilities.create(samples.rows, m_classCount, CV_32F);

    const float denom = static_cast<float>(totalTreeCount);

    for (int row = 0; row < samples.rows; ++row)
    {
        const int *srcRow = totalVotes.ptr<int>(row);
        float *dstRow = probabilities.ptr<float>(row);

        for (int c = 0; c < m_classCount; ++c)
            dstRow[c] = static_cast<float>(srcRow[c]) / denom;
    }

    return true;
}

cv::Mat MLParallelForest::getVarImportance() const
{
    if (!isValid())
        return cv::Mat();

    cv::Mat accum;
    int totalTrees = 0;

    for (const Shard &shard : m_shards)
    {
        if (shard.model.empty())
            return cv::Mat();

        cv::Mat imp = shard.model->getVarImportance();
        if (imp.empty())
            return cv::Mat();

        cv::Mat imp32f;
        if (imp.type() != CV_32F)
            imp.convertTo(imp32f, CV_32F);
        else
            imp32f = imp;

        if (accum.empty())
        {
            accum = cv::Mat::zeros(imp32f.rows, imp32f.cols, CV_32F);
        }
        else
        {
            if (accum.rows != imp32f.rows || accum.cols != imp32f.cols)
                return cv::Mat();
        }

        accum += imp32f * static_cast<float>(shard.treeCount);
        totalTrees += shard.treeCount;
    }

    if (totalTrees < 1)
        return cv::Mat();

    accum /= static_cast<float>(totalTrees);
    return accum;
}