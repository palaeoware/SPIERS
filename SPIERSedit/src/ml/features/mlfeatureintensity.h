/**
 * @file
 * Header: Mlfeatureintensity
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
#ifndef MLFEATUREINTENSITY_H
#define MLFEATUREINTENSITY_H

#include "ml/features/mlfeature.h"

class MLFeatureIntensity : public MLFeature
{
public:
    MLFeatureIntensity(Channel channel);
    void calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data) override;
    bool calculateFeatureROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        const MLROISlice &roi) override;
private:
    void calcFeatureIntensity(cv::Mat &mat, int sliceID, MLCachedAccess *data);
    void calcFeatureColor(cv::Mat &mat, int sliceID, MLCachedAccess *data);

    // MLFeature interface
public:
    QString getPrettyName() override;
    QString getPrettyArgs() override;
    QString getPretty3D() override;

protected:
    QString getTypeCodeForFile() override;
    QString getArgsForFile() override;
    QString get3DForFile() override;
    // MLFeature interface
public:
    QList<MLFeature *> getDependencies() override;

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

#endif // MLFEATUREINTENSITY_H
