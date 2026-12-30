/**
 * @file
 * Header: Mlfeaturedifferenceofgaussians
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
#ifndef MLFEATUREDIFFERENCEOFGAUSSIANS_H
#define MLFEATUREDIFFERENCEOFGAUSSIANS_H

#include <QObject>
#include "ml/features/mlfeature.h"

class MLFeatureDifferenceOfGaussians : public MLFeature
{
public:
    MLFeatureDifferenceOfGaussians(Channel channel, bool is3D, int arg1, int arg2);

    // MLFeature interface
public:
    void calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data) override;
    bool calculateFeatureROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        const MLROISlice &roi) override;
    QList<MLFeature *> getDependencies() override;
    QString getPrettyName() override;
    QString getPrettyArgs() override;
    QString getPretty3D() override;

protected:
    QString getTypeCodeForFile() override;
    QString getArgsForFile() override;
    QString get3DForFile() override;

    // MLFeature interface
public:
    int getDependencyDepth() override;

    // MLFeature interface
public:
    QString getArg1SetupString(int v) override;
    QString getArg2SetupString(int v) override;

    // MLFeature interface
public:
    int getMinMaxForArgs(int arg, bool max) override;
};

#endif // MLFEATUREDIFFERENCEOFGAUSSIANS_H
