/**
 * @file
 * Source: Mlfeaturetensortracelocal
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
#include "ml/features/mlfeaturetensortracelocal.h"
#include "ml/features/mlfeaturetensorcomponentlocal.h"
#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"
#include <cmath>

MLFeatureTensorTraceLocal::MLFeatureTensorTraceLocal(Channel channel, bool is3D, int arg1)
    : MLFeature(FeatureType::Tensor_trace_local, channel, is3D, arg1, 0)
{
}

void MLFeatureTensorTraceLocal::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    using TC = MLFeatureTensorComponentLocal::TensorComponent;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int xxIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1,
                                           static_cast<int>(TC::XX));
    int yyIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1,
                                           static_cast<int>(TC::YY));

    cv::Mat xx = data->getWholeSliceFeature(sliceID, xxIndex);
    cv::Mat yy = data->getWholeSliceFeature(sliceID, yyIndex);

    cv::Mat zz;
    if (m_is3D)
    {
        int zzIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1,
                                               static_cast<int>(TC::ZZ));
        zz = data->getWholeSliceFeature(sliceID, zzIndex);
    }

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1 %2%").arg(getPrettyFullName()).arg((y * 100) / geometry.fheight));

        const float *xxRow = xx.ptr<float>(y);
        const float *yyRow = yy.ptr<float>(y);
        const float *zzRow = m_is3D ? zz.ptr<float>(y) : nullptr;
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = m_is3D ? (xxRow[x] + yyRow[x] + zzRow[x]) : (xxRow[x] + yyRow[x]);
    }
}

bool MLFeatureTensorTraceLocal::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    calcTensorTraceROI(
        mat,
        sliceID,
        data,
        FeatureType::Tensor_component_local,
        roi);
    return false;
}

QList<MLFeature *> MLFeatureTensorTraceLocal::getDependencies()
{
    using TC = MLFeatureTensorComponentLocal::TensorComponent;
    QList<MLFeature *> deps;
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XX));
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::YY));
    if (m_is3D)
        deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::ZZ));
    return deps;
}

QString MLFeatureTensorTraceLocal::getPrettyName()
{
    return "t-trace local";
}
QString MLFeatureTensorTraceLocal::getPrettyArgs()
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(m_arg1)));
}
QString MLFeatureTensorTraceLocal::getPretty3D()
{
    return m_is3D ? "3D" : "2D";
}
int MLFeatureTensorTraceLocal::getDependencyDepth()
{
    return 5;
}
int MLFeatureTensorTraceLocal::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1) return max ? 6 : 0;
    return 0;
}
QString MLFeatureTensorTraceLocal::getTypeCodeForFile()
{
    return "ttl";
}
QString MLFeatureTensorTraceLocal::getArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}
QString MLFeatureTensorTraceLocal::get3DForFile()
{
    return m_is3D ? "3" : "2";
}
QString MLFeatureTensorTraceLocal::getArg1SetupString(int v)
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(v)));
}
QString MLFeatureTensorTraceLocal::getArg2SetupString(int)
{
    return "";
}
