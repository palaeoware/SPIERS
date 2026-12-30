/**
 * @file
 * Source: Mlfeaturetensordeterminantlocal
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
#include "ml/features/mlfeaturetensordeterminantlocal.h"
#include "ml/features/mlfeaturetensorcomponentlocal.h"
#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"
#include <cmath>

MLFeatureTensorDeterminantLocal::MLFeatureTensorDeterminantLocal(Channel channel, bool is3D, int arg1)
    : MLFeature(FeatureType::Tensor_determinant_local, channel, is3D, arg1, 0)
{
}

void MLFeatureTensorDeterminantLocal::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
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

    cv::Mat zz, xz, yz;
    if (m_is3D)
    {
        int zzIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::ZZ));
        int xzIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::XZ));
        int yzIndex = data->getIndexForFeature(MLFeature::FeatureType::Tensor_component_local, m_channel, false, m_arg1, static_cast<int>(TC::YZ));
        zz = data->getWholeSliceFeature(sliceID, zzIndex);
        xz = data->getWholeSliceFeature(sliceID, xzIndex);
        yz = data->getWholeSliceFeature(sliceID, yzIndex);
    }

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1 %2%").arg(getPrettyFullName()).arg((y * 100) / geometry.fheight));

        const float *xxRow = xx.ptr<float>(y);
        const float *yyRow = yy.ptr<float>(y);
        const float *xyRow = xy.ptr<float>(y);
        const float *zzRow = m_is3D ? zz.ptr<float>(y) : nullptr;
        const float *xzRow = m_is3D ? xz.ptr<float>(y) : nullptr;
        const float *yzRow = m_is3D ? yz.ptr<float>(y) : nullptr;
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            if (m_is3D)
            {
                float vxx = xxRow[x], vyy = yyRow[x], vzz = zzRow[x];
                float vxy = xyRow[x], vxz = xzRow[x], vyz = yzRow[x];
                outRow[x] = vxx * vyy * vzz
                            + 2.0f * vxy * vxz * vyz
                            - vxx * vyz * vyz
                            - vyy * vxz * vxz
                            - vzz * vxy * vxy;
            }
            else
            {
                outRow[x] = xxRow[x] * yyRow[x] - xyRow[x] * xyRow[x];
            }
        }
    }
}

bool MLFeatureTensorDeterminantLocal::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    calcTensorDeterminantROI(
        mat,
        sliceID,
        data,
        FeatureType::Tensor_component_local,
        roi);
    return false;
}

QList<MLFeature *> MLFeatureTensorDeterminantLocal::getDependencies()
{
    using TC = MLFeatureTensorComponentLocal::TensorComponent;
    QList<MLFeature *> deps;
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XX));
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::YY));
    deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XY));
    if (m_is3D)
    {
        deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::ZZ));
        deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::XZ));
        deps.append(new MLFeatureTensorComponentLocal(m_channel, m_arg1, TC::YZ));
    }
    return deps;
}

QString MLFeatureTensorDeterminantLocal::getPrettyName()
{
    return "t-determinant local";
}
QString MLFeatureTensorDeterminantLocal::getPrettyArgs()
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(m_arg1)));
}
QString MLFeatureTensorDeterminantLocal::getPretty3D()
{
    return m_is3D ? "3D" : "2D";
}
int MLFeatureTensorDeterminantLocal::getDependencyDepth()
{
    return 5;
}
int MLFeatureTensorDeterminantLocal::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1) return max ? 6 : 0;
    return 0;
}
QString MLFeatureTensorDeterminantLocal::getTypeCodeForFile()
{
    return "tdl";
}
QString MLFeatureTensorDeterminantLocal::getArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}
QString MLFeatureTensorDeterminantLocal::get3DForFile()
{
    return m_is3D ? "3" : "2";
}
QString MLFeatureTensorDeterminantLocal::getArg1SetupString(int v)
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(v)));
}
QString MLFeatureTensorDeterminantLocal::getArg2SetupString(int)
{
    return "";
}
