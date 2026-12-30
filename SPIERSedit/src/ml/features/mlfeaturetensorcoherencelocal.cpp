/**
 * @file
 * Source: Mlfeaturetensorcoherencelocal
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
#include "ml/features/mlfeaturetensorcoherencelocal.h"
#include "ml/features/mlfeaturetensorcomponentlocal.h"
#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"
#include <cmath>

MLFeatureTensorCoherenceLocal::MLFeatureTensorCoherenceLocal(Channel channel, int arg1)
    : MLFeature(FeatureType::Tensor_coherence_local, channel, false, arg1, 0)
{
}

void MLFeatureTensorCoherenceLocal::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    using TC = MLFeatureTensorComponentLocal::TensorComponent;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int xxIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::XX));
    int yyIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::YY));
    int xyIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::XY));

    cv::Mat xx = data->getWholeSliceFeature(sliceID, xxIndex);
    cv::Mat yy = data->getWholeSliceFeature(sliceID, yyIndex);
    cv::Mat xy = data->getWholeSliceFeature(sliceID, xyIndex);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1 %2%").arg(getPrettyFullName()).arg((y * 100) / geometry.fheight));

        const float *xxRow = xx.ptr<float>(y);
        const float *yyRow = yy.ptr<float>(y);
        const float *xyRow = xy.ptr<float>(y);
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            float a = xxRow[x];
            float b = yyRow[x];
            float c = xyRow[x];
            float denom = a + b;

            if (denom < 1e-6f)
            {
                outRow[x] = 0.0f;
            }
            else
            {
                float num = std::sqrt((a - b) * (a - b) + 4.0f * c * c);
                outRow[x] = std::min(1.0f, num / denom);
            }
        }
    }
}

bool MLFeatureTensorCoherenceLocal::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    calcTensorCoherenceROI(
        mat,
        sliceID,
        data,
        FeatureType::Tensor_component_local,
        roi);
    return false;
}

QList<MLFeature *> MLFeatureTensorCoherenceLocal::getDependencies()
{
    using TC = MLFeatureTensorComponentLocal::TensorComponent;
    QList<MLFeature *> deps;
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XX));
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::YY));
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XY));
    return deps;
}

QString MLFeatureTensorCoherenceLocal::getPrettyName()
{
    return "t-coherence local";
}
QString MLFeatureTensorCoherenceLocal::getPrettyArgs()
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(m_arg1)));
}
QString MLFeatureTensorCoherenceLocal::getPretty3D()
{
    return "";
}
int MLFeatureTensorCoherenceLocal::getDependencyDepth()
{
    return 5;
}
int MLFeatureTensorCoherenceLocal::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1) return max ? 6 : 0;
    return 0;
}
QString MLFeatureTensorCoherenceLocal::getTypeCodeForFile()
{
    return "tol";
}
QString MLFeatureTensorCoherenceLocal::getArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}
QString MLFeatureTensorCoherenceLocal::get3DForFile()
{
    return "2";
}
QString MLFeatureTensorCoherenceLocal::getArg1SetupString(int v)
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(v)));
}
QString MLFeatureTensorCoherenceLocal::getArg2SetupString(int)
{
    return "";
}
