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
#include "gui/dialogs/mlupdateblockingdialog.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"
#include <cmath>

MLFeatureTensorCoherenceLocal::MLFeatureTensorCoherenceLocal(Channel channel, int arg1)
    : MLFeature(FeatureType::Tensor_coherence_local, channel, false, arg1, 0)
{
}

void MLFeatureTensorCoherenceLocal::CalculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    using TC = MLFeatureTensorComponentLocal::TensorComponent;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int xxIndex = data->GetIndexForFeature(MLFeature::FeatureType::Tensor_component_local, _channel, false, _arg1, static_cast<int>(TC::XX));
    int yyIndex = data->GetIndexForFeature(MLFeature::FeatureType::Tensor_component_local, _channel, false, _arg1, static_cast<int>(TC::YY));
    int xyIndex = data->GetIndexForFeature(MLFeature::FeatureType::Tensor_component_local, _channel, false, _arg1, static_cast<int>(TC::XY));

    cv::Mat xx = data->GetWholeSliceFeature(sliceID, xxIndex);
    cv::Mat yy = data->GetWholeSliceFeature(sliceID, yyIndex);
    cv::Mat xy = data->GetWholeSliceFeature(sliceID, xyIndex);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLUpdateBlockingDialog::updateDetailText(
                QString("Calculating %1 %2%").arg(GetPrettyFullName()).arg((y * 100) / geometry.fheight));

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

bool MLFeatureTensorCoherenceLocal::CalculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    CalcTensorCoherenceROI(
        mat,
        sliceID,
        data,
        FeatureType::Tensor_component_local,
        roi);
    return false;
}

QList<MLFeature *> MLFeatureTensorCoherenceLocal::GetDependencies()
{
    using TC = MLFeatureTensorComponentLocal::TensorComponent;
    QList<MLFeature *> deps;
    deps.append(new MLFeatureTensorComponentLocal(_channel, _arg1, TC::XX));
    deps.append(new MLFeatureTensorComponentLocal(_channel, _arg1, TC::YY));
    deps.append(new MLFeatureTensorComponentLocal(_channel, _arg1, TC::XY));
    return deps;
}

QString MLFeatureTensorCoherenceLocal::GetPrettyName()
{
    return "t-coherence local";
}
QString MLFeatureTensorCoherenceLocal::GetPrettyArgs()
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(_arg1)));
}
QString MLFeatureTensorCoherenceLocal::GetPretty3D()
{
    return "";
}
int MLFeatureTensorCoherenceLocal::GetDependencyDepth()
{
    return 5;
}
int MLFeatureTensorCoherenceLocal::GetMinMaxForArgs(int arg, bool max)
{
    if (arg == 1) return max ? 6 : 0;
    return 0;
}
QString MLFeatureTensorCoherenceLocal::GetTypeCodeForFile()
{
    return "tol";
}
QString MLFeatureTensorCoherenceLocal::GetArgsForFile()
{
    return QString("@%1").arg(_arg1);
}
QString MLFeatureTensorCoherenceLocal::Get3DForFile()
{
    return "2";
}
QString MLFeatureTensorCoherenceLocal::GetArg1SetupString(int v)
{
    return QString("sigma=%1").arg(std::pow(2.0f, static_cast<float>(v)));
}
QString MLFeatureTensorCoherenceLocal::GetArg2SetupString(int)
{
    return "";
}
