/**
 * @file
 * Header: Mlfeaturegradient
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
#ifndef MLFEATUREGRADIENT_H
#define MLFEATUREGRADIENT_H

#include "ml/features/mlfeature.h"

class MLFeatureGradient : public MLFeature
{
public:
    MLFeatureGradient(Channel channel, bool is3D, int arg1);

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
    int getDependencyDepth() override;

protected:
    QString getTypeCodeForFile() override;
    QString getArgsForFile() override;
    QString get3DForFile() override;

private:
    void calcFeatureGradient2D(cv::Mat &mat, int sliceID, MLCachedAccess *data);
    void calcFeatureGradient3D(cv::Mat &mat, int sliceID, MLCachedAccess *data);

public:
    QString getArg1SetupString(int v) override;
    QString getArg2SetupString(int v) override;
};

#endif // MLFEATUREGRADIENT_H
