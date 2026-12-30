/**
 * @file
 * Source: Mlfeaturecontrast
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
#include "ml/features/mlfeaturecontrast.h"
#include "ml/features/mlfeatureintensity.h"
#include "ml/features/mlfeaturegaussian.h"
#include "app/globals.h"
#include "ml/mlcachedaccess.h"

MLFeatureContrast::MLFeatureContrast(Channel channel, bool is3D, int arg1)
    : MLFeature(FeatureType::Contrast, channel, is3D, arg1, 0)
{}

void MLFeatureContrast::CalculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    int intensity = data->GetIndexForFeature(MLFeature::FeatureType::Intensity,
                                             m_channel, false, 0, 0);
    int gaussian = data->GetIndexForFeature(MLFeature::FeatureType::Gaussian,
                                            m_channel, m_is3D, m_arg1, 0);
    CalcFeatureDifferenceOfFeatures(mat, sliceID, data, intensity, gaussian);
}

bool MLFeatureContrast::CalculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const int intensity = data->GetIndexForFeature(
                              MLFeature::FeatureType::Intensity,
                              m_channel,
                              false,
                              0,
                              0);
    const int gaussian = data->GetIndexForFeature(
                             MLFeature::FeatureType::Gaussian,
                             m_channel,
                             m_is3D,
                             m_arg1,
                             0);
    CalcFeatureDifferenceOfFeaturesROI(
        mat,
        sliceID,
        data,
        intensity,
        gaussian,
        roi);
    return false;
}

QList<MLFeature *> MLFeatureContrast::GetDependencies()
{
    QList<MLFeature *> deps;
    deps.append(new MLFeatureIntensity(m_channel));
    deps.append(new MLFeatureGaussian(m_channel, m_is3D, m_arg1));

    return deps;
}

QString MLFeatureContrast::GetPrettyName()
{
    return "contrast";
}

QString MLFeatureContrast::GetPrettyArgs()
{
    return QString("sigma=%1").arg(pow(2.0f, m_arg1));
}

QString MLFeatureContrast::GetPretty3D()
{
    if (m_is3D)
        return "3D";
    else
        return "2D";
}

QString MLFeatureContrast::GetTypeCodeForFile()
{
    return "cnt";
}

QString MLFeatureContrast::GetArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}

QString MLFeatureContrast::Get3DForFile()
{
    if (m_is3D)
        return "3";
    else
        return "2";
}


int MLFeatureContrast::GetDependencyDepth()
{
    if (m_is3D)
        return 3;  //=>gau3=>gau2>=int
    else
        return 2;
}


QString MLFeatureContrast::GetArg1SetupString(int v)
{
    return QString("sigma=%1")
           .arg(pow(2.0f, v));
}

QString MLFeatureContrast::GetArg2SetupString(int)
{
    return "";
}
