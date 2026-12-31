/**
 * @file
 * Header: Mlfeaturegaussian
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
#ifndef MLFEATUREGAUSSIAN_H
#define MLFEATUREGAUSSIAN_H

#include <QObject>
#include "ml/features/mlfeature.h"

class MLFeatureGaussian : public MLFeature
{
public:
    MLFeatureGaussian(Channel channel, bool is3D, int arg1);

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
    void calcFeatureGaussian2D(cv::Mat &mat, int sliceID, MLCachedAccess *data);
    void calcFeatureGaussian3D(cv::Mat &mat, int sliceID, MLCachedAccess *data);
    void calcFeatureGaussian2DROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        const MLROISlice &roi);
    void calcFeatureGaussian3DROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        const MLROISlice &roi);

    // MLFeature interface
public:
    QString getArg1SetupString(int v) override;
    QString getArg2SetupString(int v) override;
};

#endif // MLFEATUREGAUSSIAN_H
