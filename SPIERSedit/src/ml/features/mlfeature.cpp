/**
 * @file
 * Source: Mlfeature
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
#include "ml/features/mlfeature.h"
#include <QDebug>
#include "app/globals.h"
#include "app/logging.h"
#include "ml/mlprogress.h"
#include <QString>
#include <cmath>
#include "opencv2/imgproc.hpp"
#include "ml/features/mlfeaturecontrast.h"
#include "ml/features/mlfeaturedifferenceofgaussians.h"
#include "ml/features/mlfeatureintensity.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/features/mlfeaturegradient.h"
#include "ml/features/mlfeaturesquareintensity.h"
#include "ml/features/mlfeaturevariance.h"
#include "ml/features/mlfeaturelog.h"
#include "ml/features/mlfeaturehessian.h"
#include "ml/features/mlfeaturegradientcomponent.h"
#include "ml/features/mlfeaturetensorcomponentlocal.h"
#include "ml/features/mlfeaturetensorcomponentwide.h"
#include "ml/features/mlfeaturetensortracelocal.h"
#include "ml/features/mlfeaturetensortracewide.h"
#include "ml/features/mlfeaturetensordeterminantlocal.h"
#include "ml/features/mlfeaturetensordeterminantwide.h"
#include "ml/features/mlfeaturetensorcoherencelocal.h"
#include "ml/features/mlfeaturetensorcoherencewide.h"
#include "ml/mlroislice.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

MLFeature::MLFeature(FeatureType type, Channel channel, bool is3D, int arg1, int arg2)
{
    m_type = type;
    m_channel = channel;
    m_is3D = is3D;
    m_arg1 = arg1;
    m_arg2 = arg2;
    m_isSelected = false;
    m_importancePercent = -1; //not calced
}


bool MLFeature::isSelected()
{
    return m_isSelected;
}

void MLFeature::setSelected(bool selected)
{
    m_isSelected = selected;
}

MLFeature::FeatureType MLFeature::getType()
{
    return m_type;
}

MLFeature::Channel MLFeature::getChannel()
{
    return m_channel;
}

int MLFeature::getArg1()
{
    return m_arg1;
}

int MLFeature::getArg2()
{
    return m_arg2;
}

bool MLFeature::is3D()
{
    return m_is3D;
}


QString MLFeature::getEncodedNameForFile()
{
    return QString("%1%2@%3%4")
           .arg(getTypeCodeForFile())
           .arg(get3DForFile())
           .arg(getChannelCodeForFile())
           .arg(getArgsForFile());
}

QString MLFeature::getPrettyFullName()
{
    return QString("%1 %2 (%3) %4")
           .arg(getPrettyName())
           .arg(getPretty3D())
           .arg(getPrettyChannel())
           .arg(getPrettyArgs());
}

//returns true if they are the same
bool MLFeature::compare(FeatureType type, Channel channel, bool is3D, int arg1, int arg2)
{
    if (type != m_type) return false;
    if (channel != m_channel) return false;
    if (is3D != m_is3D) return false;
    if (arg1 != m_arg1) return false;
    if (arg2 != m_arg2) return false;
    return true;
}

bool MLFeature::compare(MLFeature *other)
{
    return compare(other->getType(), other->getChannel(), other->is3D(), other->getArg1(), other->getArg2());
}

QString MLFeature::dump()
{
    return QString("type:%1 channel:%2  3d:%3  arg1:%4")
           .arg(static_cast<int>(m_type))
           .arg(static_cast<int>(m_channel))
           .arg(m_is3D)
           .arg(m_arg1);
}

void MLFeature::setImportance(int percent)
{
    m_importancePercent = percent;
}


int MLFeature::getImportance()
{
    return m_importancePercent;
}

bool MLFeature::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &)
{
    calculateFeature(mat, sliceID, data);
    return true;
}

int MLFeature::getXYSupportRadius() const
{
    switch (m_type)
    {
    case FeatureType::Gaussian:
        return m_is3D
               ? 0
               : static_cast<int>(
                   std::ceil(3.0 * std::pow(2.0, m_arg1)));

    case FeatureType::Gradient_magnitude:
    case FeatureType::Laplacian_of_gaussian:
        return 1;

    case FeatureType::Hessian:
        // ZZ and determinant are pointwise in XY. Other primitive Hessian
        // modes use an adjacent X and/or Y sample.
        return m_arg2 == 3 || m_arg2 == 6 ? 0 : 1;

    case FeatureType::Local_variance:
    case FeatureType::Tensor_component_local:
        return static_cast<int>(std::pow(2.0, m_arg1));

    case FeatureType::Tensor_component_wide:
        return static_cast<int>(std::pow(2.0, m_arg1 + 1));

    case FeatureType::Gradient_component:
        // X and Y derivatives use adjacent pixels. The Z derivative does not.
        return m_arg2 == 2 ? 0 : 1;

    default:
        return 0;
    }
}

MLFeature *MLFeature::createFromData(FeatureType type, Channel channel, bool is3D, int arg1, int arg2)
{
    switch (type)
    {
    case MLFeature::FeatureType::Gaussian:
        return new MLFeatureGaussian(channel, is3D, arg1);

    case MLFeature::FeatureType::Difference_of_gaussians:
        return new MLFeatureDifferenceOfGaussians(channel, is3D, arg1, arg2);

    case MLFeature::FeatureType::Intensity:
        return new MLFeatureIntensity(channel);

    case MLFeature::FeatureType::Contrast:
        return new MLFeatureContrast(channel, is3D, arg1);

    case MLFeature::FeatureType::Gradient_magnitude:
        return new MLFeatureGradient(channel, is3D, arg1);

    case MLFeature::FeatureType::Local_variance:
        return new MLFeatureVariance(channel, is3D, arg1);

    case MLFeature::FeatureType::Square:
        return new MLFeatureSquareIntensity(channel);

    case MLFeature::FeatureType::Laplacian_of_gaussian:
        return new MLFeatureLoG(channel, is3D, arg1);

    case MLFeature::FeatureType::Hessian:
        return new MLFeatureHessian(channel, is3D, arg1, arg2);

    case MLFeature::FeatureType::Gradient_component:
        return new MLFeatureGradientComponent(channel, arg1, arg2);

    case MLFeature::FeatureType::Tensor_component_local:
        return new MLFeatureTensorComponentLocal(channel, arg1, arg2);

    case MLFeature::FeatureType::Tensor_component_wide:
        return new MLFeatureTensorComponentWide(channel, arg1, arg2);

    case MLFeature::FeatureType::Tensor_trace_local:
        return new MLFeatureTensorTraceLocal(channel, is3D, arg1);
    case MLFeature::FeatureType::Tensor_trace_wide:
        return new MLFeatureTensorTraceWide(channel, is3D, arg1);


    case MLFeature::FeatureType::Tensor_coherence_local:
        return new MLFeatureTensorCoherenceLocal(channel, arg1);
    case MLFeature::FeatureType::Tensor_coherence_wide:
        return new MLFeatureTensorCoherenceWide(channel, arg1);

    case MLFeature::FeatureType::Tensor_determinant_local:
        return new MLFeatureTensorDeterminantLocal(channel, is3D, arg1);
    case MLFeature::FeatureType::Tensor_determinant_wide:
        return new MLFeatureTensorDeterminantWide(channel, is3D, arg1);

    default:
        qCWarning(lcMl) << "MLFeature::CreateFromData: no feature class for type" << static_cast<int>(type);
        return nullptr;
    }
}

//Default - works for one sigma-like argument
int MLFeature::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1 && !max) return 0;
    if (arg == 1 && max) return 6;
    if (arg == 2) return 0;
    return 0;
}

QString MLFeature::getChannelCodeForFile()
{
    switch (m_channel)
    {
    case Channel::Intensity:
        return "t";
    case Channel::Red:
        return "r";
    case Channel::Green:
        return "g";
    case Channel::Blue:
        return "b";
    case Channel::G_B:
        return "gb";
    case Channel::R_G:
        return "rg";
    default:
        qCWarning(lcMl) << "MLFeature::GetChannelCodeForFile: no file code for channel" << static_cast<int>(m_channel);
        return "";
    }
}

QString MLFeature::getPrettyChannel()
{
    return getPrettyChannel(m_channel);
}

QString MLFeature::getPrettyChannel(Channel ch)
{
    switch (ch)
    {
    case Channel::Intensity:
        return "grey";
    case Channel::Red:
        return "r";
    case Channel::Green:
        return "g";
    case Channel::Blue:
        return "b";
    case Channel::G_B:
        return "g-b";
    case Channel::R_G:
        return "r-g";
    default:
        qCWarning(lcMl) << "MLFeature::GetPrettyChannel: no name for channel" << static_cast<int>(ch);
        return "";
    }
}

void MLFeature::calcFeatureDifferenceOfFeatures(cv::Mat &mat, int sliceID,
                                                MLCachedAccess *data, int featureIndex1, int featureIndex2)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    MLProgress::setDetailText(
        QString("Calculating %1")
        .arg(getPrettyFullName())
    );

    cv::Mat data1, data2;

    data1 = data->getWholeSliceFeature(sliceID, featureIndex1);
    data2 = data->getWholeSliceFeature(sliceID, featureIndex2);

    cv::subtract(data1, data2, mat);
}

void MLFeature::calcFeatureDifferenceOfFeaturesROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    int featureIndex1,
    int featureIndex2,
    const MLROISlice &roi)
{
    const cv::Mat data1 =
        data->getROISliceFeature(sliceID, featureIndex1, roi);
    const cv::Mat data2 =
        data->getROISliceFeature(sliceID, featureIndex2, roi);

    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const QRect tile = roi.tileRect(tileX, tileY);
            for (int y = tile.top(); y <= tile.bottom(); y++)
            {
                const float *row1 = data1.ptr<float>(y);
                const float *row2 = data2.ptr<float>(y);
                float *outputRow = mat.ptr<float>(y);
                for (int x = tile.left(); x <= tile.right(); x++)
                    outputRow[x] = row1[x] - row2[x];
            }
        }
    }
}

void MLFeature::calcTensorComponentROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    int component,
    int radiusLog2,
    const MLROISlice &roi)
{
    const ProjectGeometry geometry = data->project().geometry();
    static constexpr int X = 0;
    static constexpr int Y = 1;
    static constexpr int Z = 2;
    int direction1 = -1;
    int direction2 = -1;
    switch (component)
    {
    case 0:
        direction1 = X;
        direction2 = X;
        break;
    case 1:
        direction1 = Y;
        direction2 = Y;
        break;
    case 2:
        direction1 = Z;
        direction2 = Z;
        break;
    case 3:
        direction1 = X;
        direction2 = Y;
        break;
    case 4:
        direction1 = X;
        direction2 = Z;
        break;
    case 5:
        direction1 = Y;
        direction2 = Z;
        break;
    default:
        Q_UNREACHABLE();
        break;
    }

    const int featureIndex1 = data->getIndexForFeature(
                                  FeatureType::Gradient_component,
                                  m_channel,
                                  false,
                                  m_arg1,
                                  direction1);
    const int featureIndex2 = data->getIndexForFeature(
                                  FeatureType::Gradient_component,
                                  m_channel,
                                  false,
                                  m_arg1,
                                  direction2);
    const int radius =
        static_cast<int>(std::pow(2.0f, radiusLog2));
    const MLROISlice sourceROI =
        roi.expandedByPixels(radius);
    const cv::Mat feature1 = data->getROISliceFeature(
                                 sliceID,
                                 featureIndex1,
                                 sourceROI);
    const cv::Mat feature2 = data->getROISliceFeature(
                                 sliceID,
                                 featureIndex2,
                                 sourceROI);

    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const QRect tile = roi.tileRect(tileX, tileY);
            for (int y = tile.top(); y <= tile.bottom(); y++)
            {
                const int firstY = qMax(0, y - radius);
                const int lastY = qMin(geometry.fheight - 1, y + radius);
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    const int firstX = qMax(0, x - radius);
                    const int lastX = qMin(geometry.fwidth - 1, x + radius);
                    double sum = 0.0;
                    int sampleCount = 0;

                    for (int sourceY = firstY;
                            sourceY <= lastY;
                            sourceY++)
                    {
                        const float *feature1Row =
                            feature1.ptr<float>(sourceY);
                        const float *feature2Row =
                            feature2.ptr<float>(sourceY);
                        for (int sourceX = firstX;
                                sourceX <= lastX;
                                sourceX++)
                        {
                            sum +=
                                feature1Row[sourceX]
                                * feature2Row[sourceX];
                            sampleCount++;
                        }
                    }

                    outputRow[x] =
                        sampleCount > 0
                        ? static_cast<float>(sum / sampleCount)
                        : 0.0f;
                }
            }
        }
    }
}

void MLFeature::calcTensorTraceROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    FeatureType componentType,
    const MLROISlice &roi)
{
    const int xxIndex = data->getIndexForFeature(
                            componentType, m_channel, false, m_arg1, 0);
    const int yyIndex = data->getIndexForFeature(
                            componentType, m_channel, false, m_arg1, 1);
    const cv::Mat xx = data->getROISliceFeature(
                           sliceID, xxIndex, roi);
    const cv::Mat yy = data->getROISliceFeature(
                           sliceID, yyIndex, roi);
    cv::Mat zz;
    if (m_is3D)
    {
        const int zzIndex = data->getIndexForFeature(
                                componentType, m_channel, false, m_arg1, 2);
        zz = data->getROISliceFeature(
                 sliceID, zzIndex, roi);
    }

    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const QRect tile = roi.tileRect(tileX, tileY);
            for (int y = tile.top(); y <= tile.bottom(); y++)
            {
                const float *xxRow = xx.ptr<float>(y);
                const float *yyRow = yy.ptr<float>(y);
                const float *zzRow =
                    m_is3D ? zz.ptr<float>(y) : nullptr;
                float *outputRow = mat.ptr<float>(y);
                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    outputRow[x] =
                        m_is3D
                        ? xxRow[x] + yyRow[x] + zzRow[x]
                        : xxRow[x] + yyRow[x];
                }
            }
        }
    }
}

void MLFeature::calcTensorDeterminantROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    FeatureType componentType,
    const MLROISlice &roi)
{
    const auto componentIndex =
        [&](int component)
    {
        return data->getIndexForFeature(
                   componentType,
                   m_channel,
                   false,
                   m_arg1,
                   component);
    };

    const cv::Mat xx = data->getROISliceFeature(
                           sliceID, componentIndex(0), roi);
    const cv::Mat yy = data->getROISliceFeature(
                           sliceID, componentIndex(1), roi);
    const cv::Mat xy = data->getROISliceFeature(
                           sliceID, componentIndex(3), roi);
    cv::Mat zz;
    cv::Mat xz;
    cv::Mat yz;
    if (m_is3D)
    {
        zz = data->getROISliceFeature(
                 sliceID, componentIndex(2), roi);
        xz = data->getROISliceFeature(
                 sliceID, componentIndex(4), roi);
        yz = data->getROISliceFeature(
                 sliceID, componentIndex(5), roi);
    }

    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const QRect tile = roi.tileRect(tileX, tileY);
            for (int y = tile.top(); y <= tile.bottom(); y++)
            {
                const float *xxRow = xx.ptr<float>(y);
                const float *yyRow = yy.ptr<float>(y);
                const float *xyRow = xy.ptr<float>(y);
                const float *zzRow =
                    m_is3D ? zz.ptr<float>(y) : nullptr;
                const float *xzRow =
                    m_is3D ? xz.ptr<float>(y) : nullptr;
                const float *yzRow =
                    m_is3D ? yz.ptr<float>(y) : nullptr;
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    if (!m_is3D)
                    {
                        outputRow[x] =
                            xxRow[x] * yyRow[x]
                            - xyRow[x] * xyRow[x];
                        continue;
                    }

                    const float valueXX = xxRow[x];
                    const float valueYY = yyRow[x];
                    const float valueZZ = zzRow[x];
                    const float valueXY = xyRow[x];
                    const float valueXZ = xzRow[x];
                    const float valueYZ = yzRow[x];
                    outputRow[x] =
                        valueXX * valueYY * valueZZ
                        + 2.0f * valueXY * valueXZ * valueYZ
                        - valueXX * valueYZ * valueYZ
                        - valueYY * valueXZ * valueXZ
                        - valueZZ * valueXY * valueXY;
                }
            }
        }
    }
}

void MLFeature::calcTensorCoherenceROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    FeatureType componentType,
    const MLROISlice &roi)
{
    const cv::Mat xx = data->getROISliceFeature(
                           sliceID,
                           data->getIndexForFeature(
                               componentType, m_channel, false, m_arg1, 0),
                           roi);
    const cv::Mat yy = data->getROISliceFeature(
                           sliceID,
                           data->getIndexForFeature(
                               componentType, m_channel, false, m_arg1, 1),
                           roi);
    const cv::Mat xy = data->getROISliceFeature(
                           sliceID,
                           data->getIndexForFeature(
                               componentType, m_channel, false, m_arg1, 3),
                           roi);

    for (int tileY = 0; tileY < roi.tileRows(); tileY++)
    {
        for (int tileX = 0; tileX < roi.tileColumns(); tileX++)
        {
            if (roi.tileState(tileX, tileY)
                    == MLROISlice::TileState::Inactive)
            {
                continue;
            }

            const QRect tile = roi.tileRect(tileX, tileY);
            for (int y = tile.top(); y <= tile.bottom(); y++)
            {
                const float *xxRow = xx.ptr<float>(y);
                const float *yyRow = yy.ptr<float>(y);
                const float *xyRow = xy.ptr<float>(y);
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    const float xxValue = xxRow[x];
                    const float yyValue = yyRow[x];
                    const float xyValue = xyRow[x];
                    const float denominator =
                        xxValue + yyValue;
                    if (denominator < 1e-6f)
                    {
                        outputRow[x] = 0.0f;
                        continue;
                    }

                    const float difference =
                        xxValue - yyValue;
                    const float numerator = std::sqrt(
                                                difference * difference
                                                + 4.0f * xyValue * xyValue);
                    outputRow[x] = std::min(
                                       1.0f,
                                       numerator / denominator);
                }
            }
        }
    }
}

void MLFeature::calcLocalMean2D(Project &project, cv::Mat &out, const cv::Mat &in, int radiusLog2)
{
    const ProjectGeometry geometry = project.geometry();
    int r = pow(2.0f, radiusLog2);

    for (int y = 0; y < geometry.fheight; ++y)
    {

        if (y % 150 == 0)
            MLProgress::setDetailText(
                QString("Calculating 2D mean: %1%")
                .arg((y * 100) / geometry.fheight)
            );
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            double sum = 0.0;
            int count = 0;

            int y0 = std::max(0, y - r);
            int y1 = std::min(geometry.fheight - 1, y + r);

            int x0 = std::max(0, x - r);
            int x1 = std::min(geometry.fwidth - 1, x + r);


            for (int yy = y0; yy <= y1; ++yy)
            {
                const float *row = in.ptr<float>(yy);
                for (int xx = x0; xx <= x1; ++xx)
                {
                    sum += row[xx];
                    ++count;
                }
            }


            outRow[x] = (count > 0) ? static_cast<float>(sum / count) : 0.0f;
        }
    }
}

//assumed slicesIn contains slice data in z order, but not necessarily the full volume
//centralSliceIndex is index of slicesIn for the central slice
void MLFeature::calcZMean(Project &project, cv::Mat &out,
                          const QVector<cv::Mat> &slicesIn,
                          int centralSliceIndex,
                          int radiusLog2)
{
    const ProjectGeometry geometry = project.geometry();
    int r = pow(2.0f, radiusLog2);

    int z0 = centralSliceIndex - r;
    int z1 = centralSliceIndex + r;

    Q_ASSERT(z0 >= 0);
    Q_ASSERT(z1 < slicesIn.count());

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating mean Z %1%")
                .arg((y * 100) / geometry.fheight)
            );

        float *outRow = out.ptr<float>(y);

        // cache row pointers for this y across slices
        QVector<const float *> rows;
        rows.reserve(z1 - z0 + 1);

        for (int z = z0; z <= z1; ++z)
            rows.append(slicesIn[z].ptr<float>(y));

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            double sum = 0.0;
            int count = 0;

            for (int i = 0; i < rows.size(); ++i)
            {
                sum += rows[i][x];
                ++count;
            }

            outRow[x] = (count > 0) ? static_cast<float>(sum / count) : 0.0f;
        }
    }
}


void MLFeature::calcLaplacian2D(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    MLProgress::setDetailText(
        QString("Calculating Laplacian XY")
    );

    cv::Laplacian(in, out, CV_32F, 1, scaleFactor, 0.0, cv::BORDER_REPLICATE);
}


void MLFeature::calcSecondDerivativeXX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative XX %1%")
                .arg((y * 100) / geometry.fheight)
            );

        const float *inRow = in.ptr<float>(y);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            int xm1 = std::max(0, x - 1);
            int xp1 = std::min(geometry.fwidth - 1, x + 1);

            outRow[x] = scaleFactor * (inRow[xp1] - 2.0f * inRow[x] + inRow[xm1]);
        }
    }
}


void MLFeature::calcSecondDerivativeYY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative YY %1%")
                .arg((y * 100) / geometry.fheight)
            );

        int ym1 = std::max(0, y - 1);
        int yp1 = std::min(geometry.fheight - 1, y + 1);

        const float *rowM1 = in.ptr<float>(ym1);
        const float *row0  = in.ptr<float>(y);
        const float *rowP1 = in.ptr<float>(yp1);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = scaleFactor * (rowP1[x] - 2.0f * row0[x] + rowM1[x]);
    }
}


void MLFeature::calcSecondDerivativeXY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative XY %1%")
                .arg((y * 100) / geometry.fheight)
            );

        int ym1 = std::max(0, y - 1);
        int yp1 = std::min(geometry.fheight - 1, y + 1);

        const float *rowM1 = in.ptr<float>(ym1);
        const float *rowP1 = in.ptr<float>(yp1);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            int xm1 = std::max(0, x - 1);
            int xp1 = std::min(geometry.fwidth - 1, x + 1);

            float v =
                rowP1[xp1]
                - rowM1[xp1]
                - rowP1[xm1]
                + rowM1[xm1];

            outRow[x] = scaleFactor * 0.25f * v;
        }
    }
}


// assumed slicesIn contains slice data in z order
// centralSliceIndex is the index of the central slice within slicesIn
void MLFeature::calcSecondDerivativeZZ(Project &project, cv::Mat &out,
                                       const QVector<cv::Mat> &slicesIn,
                                       int centralSliceIndex,
                                       float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(!slicesIn.isEmpty());
    Q_ASSERT(centralSliceIndex >= 0);
    Q_ASSERT(centralSliceIndex < slicesIn.count());

    int prevIndex = std::max(0, centralSliceIndex - 1);
    int nextIndex = std::min(static_cast<int>(slicesIn.count()) - 1, centralSliceIndex + 1);

    const cv::Mat &prev = slicesIn[prevIndex];
    const cv::Mat &cur  = slicesIn[centralSliceIndex];
    const cv::Mat &next = slicesIn[nextIndex];

    Q_ASSERT(prev.type() == CV_32F);
    Q_ASSERT(cur.type() == CV_32F);
    Q_ASSERT(next.type() == CV_32F);

    Q_ASSERT(prev.cols == geometry.fwidth && prev.rows == geometry.fheight);
    Q_ASSERT(cur.cols == geometry.fwidth && cur.rows == geometry.fheight);
    Q_ASSERT(next.cols == geometry.fwidth && next.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative ZZ %1%")
                .arg((y * 100) / geometry.fheight)
            );

        const float *prevRow = prev.ptr<float>(y);
        const float *curRow  = cur.ptr<float>(y);
        const float *nextRow = next.ptr<float>(y);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = scaleFactor * (nextRow[x] - 2.0f * curRow[x] + prevRow[x]);
    }
}


void MLFeature::calcSecondDerivativeXZ(Project &project, cv::Mat &out,
                                       const QVector<cv::Mat> &slicesIn,
                                       int centralSliceIndex,
                                       float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(!slicesIn.isEmpty());
    Q_ASSERT(centralSliceIndex >= 0);
    Q_ASSERT(centralSliceIndex < slicesIn.count());

    int prevIndex = std::max(0, centralSliceIndex - 1);
    int nextIndex = std::min(static_cast<int>(slicesIn.count()) - 1, static_cast<int>(centralSliceIndex) + 1);

    const cv::Mat &prev = slicesIn[prevIndex];
    const cv::Mat &next = slicesIn[nextIndex];

    Q_ASSERT(prev.type() == CV_32F);
    Q_ASSERT(next.type() == CV_32F);
    Q_ASSERT(prev.cols == geometry.fwidth && prev.rows == geometry.fheight);
    Q_ASSERT(next.cols == geometry.fwidth && next.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative XZ %1%")
                .arg((y * 100) / geometry.fheight)
            );

        const float *prevRow = prev.ptr<float>(y);
        const float *nextRow = next.ptr<float>(y);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            int xm1 = std::max(0, x - 1);
            int xp1 = std::min(geometry.fwidth - 1, x + 1);

            float v =
                nextRow[xp1]
                - prevRow[xp1]
                - nextRow[xm1]
                + prevRow[xm1];

            outRow[x] = scaleFactor * 0.25f * v;
        }
    }
}


void MLFeature::calcSecondDerivativeYZ(Project &project, cv::Mat &out,
                                       const QVector<cv::Mat> &slicesIn,
                                       int centralSliceIndex,
                                       float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(!slicesIn.isEmpty());
    Q_ASSERT(centralSliceIndex >= 0);
    Q_ASSERT(centralSliceIndex < slicesIn.count());

    int prevIndex = std::max(0, centralSliceIndex - 1);
    int nextIndex = std::min(static_cast<int>(slicesIn.count()) - 1, centralSliceIndex + 1);

    const cv::Mat &prev = slicesIn[prevIndex];
    const cv::Mat &next = slicesIn[nextIndex];

    Q_ASSERT(prev.type() == CV_32F);
    Q_ASSERT(next.type() == CV_32F);
    Q_ASSERT(prev.cols == geometry.fwidth && prev.rows == geometry.fheight);
    Q_ASSERT(next.cols == geometry.fwidth && next.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating second derivative YZ %1%")
                .arg((y * 100) / geometry.fheight)
            );

        int ym1 = std::max(0, y - 1);
        int yp1 = std::min(geometry.fheight - 1, y + 1);

        const float *prevRowM1 = prev.ptr<float>(ym1);
        const float *prevRowP1 = prev.ptr<float>(yp1);
        const float *nextRowM1 = next.ptr<float>(ym1);
        const float *nextRowP1 = next.ptr<float>(yp1);

        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            float v =
                nextRowP1[x]
                - prevRowP1[x]
                - nextRowM1[x]
                + prevRowM1[x];

            outRow[x] = scaleFactor * 0.25f * v;
        }
    }
}


void MLFeature::calcGaussian1DKernel(QVector<float> &kernel, float sigma)
{
    Q_ASSERT(sigma > 0.0f);

    int r = static_cast<int>(std::ceil(3.0f * sigma));
    int ksize = 2 * r + 1;

    kernel.resize(ksize);

    double sum = 0.0;
    for (int k = -r; k <= r; ++k)
    {
        double v = std::exp(-(k * k) / (2.0 * sigma * sigma));
        kernel[k + r] = static_cast<float>(v);
        sum += v;
    }

    if (sum > 0.0)
    {
        for (int i = 0; i < kernel.size(); ++i)
            kernel[i] = static_cast<float>(kernel[i] / sum);
    }
}

void MLFeature::calcGaussian2D(Project &project, cv::Mat &out, const cv::Mat &in, float sigma)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);
    Q_ASSERT(sigma > 0.0f);

    QVector<float> kernel;
    calcGaussian1DKernel(kernel, sigma);

    int r = (kernel.size() - 1) / 2;

    cv::Mat temp(geometry.fheight, geometry.fwidth, CV_32F);

    // horizontal pass
    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating Gaussian 2D: %1%")
                .arg((y * 50) / geometry.fheight)
            );

        const float *inRow = in.ptr<float>(y);
        float *tempRow = temp.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            double acc = 0.0;

            for (int k = -r; k <= r; ++k)
            {
                int xx = std::max(0, std::min(geometry.fwidth - 1, x + k));
                acc += kernel[k + r] * inRow[xx];
            }

            tempRow[x] = static_cast<float>(acc);
        }
    }

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    // vertical pass
    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating Gaussian 2D: %1%")
                .arg(50 + (y * 50) / geometry.fheight)
            );

        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            double acc = 0.0;

            for (int k = -r; k <= r; ++k)
            {
                int yy = std::max(0, std::min(geometry.fheight - 1, y + k));
                const float *tempRow = temp.ptr<float>(yy);
                acc += kernel[k + r] * tempRow[x];
            }

            outRow[x] = static_cast<float>(acc);
        }
    }
}

void MLFeature::calcFirstDerivativeX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating first derivative X %1%")
                .arg((y * 100) / geometry.fheight)
            );

        const float *inRow = in.ptr<float>(y);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            int xm1 = std::max(0, x - 1);
            int xp1 = std::min(geometry.fwidth - 1, x + 1);

            outRow[x] = scaleFactor * 0.5f * (inRow[xp1] - inRow[xm1]);
        }
    }
}

void MLFeature::calcFirstDerivativeY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in.type() == CV_32F);
    Q_ASSERT(in.cols == geometry.fwidth);
    Q_ASSERT(in.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating first derivative Y %1%")
                .arg((y * 100) / geometry.fheight)
            );

        int ym1 = std::max(0, y - 1);
        int yp1 = std::min(geometry.fheight - 1, y + 1);

        const float *rowM1 = in.ptr<float>(ym1);
        const float *rowP1 = in.ptr<float>(yp1);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = scaleFactor * 0.5f * (rowP1[x] - rowM1[x]);
    }
}

void MLFeature::calcFirstDerivativeZ(Project &project, cv::Mat &out,
                                     const QVector<cv::Mat> &slicesIn,
                                     int centralSliceIndex,
                                     float scaleFactor)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(!slicesIn.isEmpty());
    Q_ASSERT(centralSliceIndex >= 0);
    Q_ASSERT(centralSliceIndex < slicesIn.count());

    int prevIndex = std::max(0, centralSliceIndex - 1);
    int nextIndex = std::min(static_cast<int>(slicesIn.count()) - 1, centralSliceIndex + 1);

    const cv::Mat &prev = slicesIn[prevIndex];
    const cv::Mat &next = slicesIn[nextIndex];

    Q_ASSERT(prev.type() == CV_32F);
    Q_ASSERT(next.type() == CV_32F);
    Q_ASSERT(prev.cols == geometry.fwidth && prev.rows == geometry.fheight);
    Q_ASSERT(next.cols == geometry.fwidth && next.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating first derivative Z %1%")
                .arg((y * 100) / geometry.fheight)
            );

        const float *prevRow = prev.ptr<float>(y);
        const float *nextRow = next.ptr<float>(y);
        float *outRow = out.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = scaleFactor * 0.5f * (nextRow[x] - prevRow[x]);
    }
}

void MLFeature::calcFeatureProductOfFeatures(cv::Mat &mat, int sliceID,
                                             MLCachedAccess *data, int featureIndex1, int featureIndex2)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    MLProgress::setDetailText(
        QString("Calculating %1")
        .arg(getPrettyFullName())
    );

    cv::Mat data1 = data->getWholeSliceFeature(sliceID, featureIndex1);
    cv::Mat data2 = data->getWholeSliceFeature(sliceID, featureIndex2);

    cv::multiply(data1, data2, mat);
}

void MLFeature::calcMatrixProduct(Project &project, cv::Mat &out, const cv::Mat &in1, const cv::Mat &in2)
{
    const ProjectGeometry geometry = project.geometry();
    Q_ASSERT(in1.type() == CV_32F);
    Q_ASSERT(in2.type() == CV_32F);
    Q_ASSERT(in1.cols == geometry.fwidth && in1.rows == geometry.fheight);
    Q_ASSERT(in2.cols == geometry.fwidth && in2.rows == geometry.fheight);

    out.create(geometry.fheight, geometry.fwidth, CV_32F);
    cv::multiply(in1, in2, out);
}
