/**
 * @file
 * Header: Mlparallelforest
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
#ifndef MLPARALLELFOREST_H
#define MLPARALLELFOREST_H

#include <QList>
#include <QVector>

#include <opencv2/core.hpp>
#include <opencv2/ml.hpp>

class Project;

class MLParallelForest
{
public:
    MLParallelForest();
    ~MLParallelForest();

    void clear();
    bool isValid() const;

    void setShardCount(int shardCount);
    int getShardCount() const;

    void setTreeCount(int treeCount);
    int getTreeCount() const;

    void setMinSampleCount(int minSampleCount);
    int getMinSampleCount() const;

    void setMaxDepth(int maxDepth);
    int getMaxDepth() const;

    int getClassCount() const;
    int getTotalTreeCount() const;

    bool train(Project &project, const cv::Mat &trainData,
               const cv::Mat &labels,
               int classCount);

    bool predictProbabilities(const cv::Mat &samples,
                              cv::Mat &probabilities) const;

    cv::Mat getVarImportance() const;

private:
    struct Shard
    {
        cv::Ptr<cv::ml::RTrees> model;
        int treeCount = 0;
    };

    static Shard trainOneShard(Project &project, const cv::Mat &trainData,
                               const cv::Mat &labels,
                               int treeCount,
                               int minSampleCount,
                               int maxDepth);

    static QList<int> splitTreeCounts(int totalTreeCount, int shardCount);

    static bool convertRawVotesToSampleClassVotes(const cv::Mat &rawVotes,
                                                  int classCount,
                                                  cv::Mat &sampleVotes);

private:
    QVector<Shard> m_shards;

    int m_shardCount = 4;
    int m_treeCount = 100;
    int m_minSampleCount = 10;
    int m_maxDepth = 10;
    int m_classCount = 0;
};

#endif // MLPARALLELFOREST_H