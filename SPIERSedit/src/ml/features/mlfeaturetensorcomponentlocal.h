/**
 * @file
 * Header: Mlfeaturetensorcomponentlocal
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
#ifndef MLFEATURETENSORCOMPONENTLOCAL_H
#define MLFEATURETENSORCOMPONENTLOCAL_H

#include <QObject>
#include "ml/features/mlfeature.h"

class MLFeatureTensorComponentLocal : public MLFeature
{
public:
    enum class TensorComponent
    {
        XX = 0,
        YY,
        ZZ,
        XY,
        XZ,
        YZ
    };

    MLFeatureTensorComponentLocal(Channel channel, int arg1, TensorComponent component);
    MLFeatureTensorComponentLocal(Channel channel, int arg1, int arg2);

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
    int getMinMaxForArgs(int arg, bool max) override;

protected:
    QString getTypeCodeForFile() override;
    QString getArgsForFile() override;
    QString get3DForFile() override;

private:
    TensorComponent getComponent() const;
    QString getComponentString() const;
    int getIntegrationRadiusLog2() const;

public:
    QString getArg1SetupString(int v) override;
    QString getArg2SetupString(int v) override;
};

#endif // MLFEATURETENSORCOMPONENTLOCAL_H
