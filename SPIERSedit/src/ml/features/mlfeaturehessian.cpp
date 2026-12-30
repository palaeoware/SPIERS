/**
 * @file
 * Source: Mlfeaturehessian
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
#include "ml/features/mlfeaturehessian.h"

#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/mlroislice.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

#include <cmath>

MLFeatureHessian::MLFeatureHessian(Channel channel, bool is3D, int arg1, HessianMode mode)
    : MLFeature(FeatureType::Hessian, channel, is3D, arg1, static_cast<int>(mode))
{
}

MLFeatureHessian::MLFeatureHessian(Channel channel, bool is3D, int arg1, int arg2)
    : MLFeature(FeatureType::Hessian, channel, is3D, arg1, arg2)
{
}

MLFeatureHessian::HessianMode MLFeatureHessian::getMode() const
{
    return static_cast<HessianMode>(m_arg2);
}

bool MLFeatureHessian::isValidMode() const
{
    HessianMode mode = getMode();

    if (m_is3D)
    {
        switch (mode)
        {
        case HessianMode::XX:
        case HessianMode::YY:
        case HessianMode::ZZ:
        case HessianMode::XY:
        case HessianMode::XZ:
        case HessianMode::YZ:
        case HessianMode::Determinant:
            return true;
        default:
            return false;
        }
    }
    else
    {
        switch (mode)
        {
        case HessianMode::XX:
        case HessianMode::YY:
        case HessianMode::XY:
        case HessianMode::Determinant:
            return true;
        case HessianMode::ZZ:
        case HessianMode::XZ:
        case HessianMode::YZ:
        default:
            return false;
        }
    }
}

QString MLFeatureHessian::getModeString() const
{
    switch (getMode())
    {
    case HessianMode::XX:
        return "xx";
    case HessianMode::YY:
        return "yy";
    case HessianMode::XY:
        return "xy";
    case HessianMode::ZZ:
        return "zz";
    case HessianMode::XZ:
        return "xz";
    case HessianMode::YZ:
        return "yz";
    case HessianMode::Determinant:
        return "det";
    default:
        return "unknown";
    }
}

void MLFeatureHessian::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    Q_ASSERT(isValidMode());

    HessianMode mode = getMode();

    if (mode == HessianMode::Determinant)
    {
        if (m_is3D)
            calcFeatureDeterminant3D(mat, sliceID, data);
        else
            calcFeatureDeterminant2D(mat, sliceID, data);
    }
    else
    {
        if (m_is3D)
            calcFeaturePrimitive3D(mat, sliceID, data);
        else
            calcFeaturePrimitive2D(mat, sliceID, data);
    }
}

bool MLFeatureHessian::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    Q_ASSERT(isValidMode());

    if (getMode() == HessianMode::Determinant)
        calcFeatureDeterminantROI(mat, sliceID, data, roi);
    else
        calcFeaturePrimitiveROI(mat, sliceID, data, roi);

    return false;
}

QList<MLFeature *> MLFeatureHessian::getDependencies()
{
    QList<MLFeature *> deps;

    HessianMode mode = getMode();

    if (mode == HessianMode::Determinant)
    {
        if (m_is3D)
        {
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::XX));
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::YY));
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::ZZ));
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::XY));
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::XZ));
            deps.append(new MLFeatureHessian(m_channel, true, m_arg1, HessianMode::YZ));
        }
        else
        {
            deps.append(new MLFeatureHessian(m_channel, false, m_arg1, HessianMode::XX));
            deps.append(new MLFeatureHessian(m_channel, false, m_arg1, HessianMode::YY));
            deps.append(new MLFeatureHessian(m_channel, false, m_arg1, HessianMode::XY));
        }
    }
    else
    {
        deps.append(new MLFeatureGaussian(m_channel, m_is3D, m_arg1));
    }

    return deps;
}

QString MLFeatureHessian::getPrettyName()
{
    return "hessian";
}

QString MLFeatureHessian::getPrettyArgs()
{
    return QString("Sigma=%1, %2")
           .arg(std::pow(2.0f, static_cast<float>(m_arg1)))
           .arg(getModeString());
}

QString MLFeatureHessian::getPretty3D()
{
    if (m_is3D)
        return "3D";
    else
        return "2D";
}

QString MLFeatureHessian::getTypeCodeForFile()
{
    return "hes";
}

QString MLFeatureHessian::getArgsForFile()
{
    return QString("@%1@%2").arg(m_arg1).arg(m_arg2);
}

QString MLFeatureHessian::get3DForFile()
{
    if (m_is3D)
        return "3";
    else
        return "2";
}

void MLFeatureHessian::calcFeaturePrimitive2D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    float sigma = std::pow(2.0f, static_cast<float>(m_arg1));
    float scaleFactor = sigma * sigma;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, false, m_arg1, 0);
    cv::Mat slice = data->getWholeSliceFeature(sliceID, gauIndex);

    MLProgress::setDetailText(
        QString("Calculating %1")
        .arg(getPrettyFullName())
    );

    switch (getMode())
    {
    case HessianMode::XX:
        calcSecondDerivativeXX(data->project(), mat, slice, scaleFactor);
        break;

    case HessianMode::YY:
        calcSecondDerivativeYY(data->project(), mat, slice, scaleFactor);
        break;

    case HessianMode::XY:
        calcSecondDerivativeXY(data->project(), mat, slice, scaleFactor);
        break;

    default:
        Q_ASSERT(false);
        break;
    }
}

void MLFeatureHessian::calcFeaturePrimitive3D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices sliceList = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    float sigma = std::pow(2.0f, static_cast<float>(m_arg1));
    float scaleFactor = sigma * sigma;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < sliceList.fileCount);

    int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, true, m_arg1, 0);

    int prevSlice = std::max(0, sliceID - 1);
    int nextSlice = std::min(sliceList.fileCount - 1, sliceID + 1);

    QVector<cv::Mat> slices;
    slices.append(data->getWholeSliceFeature(prevSlice, gauIndex));
    slices.append(data->getWholeSliceFeature(sliceID, gauIndex));
    slices.append(data->getWholeSliceFeature(nextSlice, gauIndex));

    const cv::Mat &cur = slices[1];

    MLProgress::setDetailText(
        QString("Calculating %1")
        .arg(getPrettyFullName())
    );

    switch (getMode())
    {
    case HessianMode::XX:
        calcSecondDerivativeXX(data->project(), mat, cur, scaleFactor);
        break;

    case HessianMode::YY:
        calcSecondDerivativeYY(data->project(), mat, cur, scaleFactor);
        break;

    case HessianMode::ZZ:
        calcSecondDerivativeZZ(data->project(), mat, slices, 1, scaleFactor);
        break;

    case HessianMode::XY:
        calcSecondDerivativeXY(data->project(), mat, cur, scaleFactor);
        break;

    case HessianMode::XZ:
        calcSecondDerivativeXZ(data->project(), mat, slices, 1, scaleFactor);
        break;

    case HessianMode::YZ:
        calcSecondDerivativeYZ(data->project(), mat, slices, 1, scaleFactor);
        break;

    default:
        Q_ASSERT(false);
        break;
    }
}

void MLFeatureHessian::calcFeatureDeterminant2D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int xxIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, false, m_arg1,
                                           static_cast<int>(HessianMode::XX));
    int yyIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, false, m_arg1,
                                           static_cast<int>(HessianMode::YY));
    int xyIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, false, m_arg1,
                                           static_cast<int>(HessianMode::XY));

    cv::Mat xx = data->getWholeSliceFeature(sliceID, xxIndex);
    cv::Mat yy = data->getWholeSliceFeature(sliceID, yyIndex);
    cv::Mat xy = data->getWholeSliceFeature(sliceID, xyIndex);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1 %2%")
                .arg(getPrettyFullName())
                .arg((y * 100) / geometry.fheight)
            );

        const float *xxRow = xx.ptr<float>(y);
        const float *yyRow = yy.ptr<float>(y);
        const float *xyRow = xy.ptr<float>(y);
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
            outRow[x] = xxRow[x] * yyRow[x] - xyRow[x] * xyRow[x];
    }
}

void MLFeatureHessian::calcFeatureDeterminant3D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int xxIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::XX));
    int yyIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::YY));
    int zzIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::ZZ));
    int xyIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::XY));
    int xzIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::XZ));
    int yzIndex = data->getIndexForFeature(MLFeature::FeatureType::Hessian, m_channel, true, m_arg1,
                                           static_cast<int>(HessianMode::YZ));

    cv::Mat xx = data->getWholeSliceFeature(sliceID, xxIndex);
    cv::Mat yy = data->getWholeSliceFeature(sliceID, yyIndex);
    cv::Mat zz = data->getWholeSliceFeature(sliceID, zzIndex);
    cv::Mat xy = data->getWholeSliceFeature(sliceID, xyIndex);
    cv::Mat xz = data->getWholeSliceFeature(sliceID, xzIndex);
    cv::Mat yz = data->getWholeSliceFeature(sliceID, yzIndex);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1 %2%")
                .arg(getPrettyFullName())
                .arg((y * 100) / geometry.fheight)
            );

        const float *xxRow = xx.ptr<float>(y);
        const float *yyRow = yy.ptr<float>(y);
        const float *zzRow = zz.ptr<float>(y);
        const float *xyRow = xy.ptr<float>(y);
        const float *xzRow = xz.ptr<float>(y);
        const float *yzRow = yz.ptr<float>(y);
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            float vxx = xxRow[x];
            float vyy = yyRow[x];
            float vzz = zzRow[x];
            float vxy = xyRow[x];
            float vxz = xzRow[x];
            float vyz = yzRow[x];

            outRow[x] =
                vxx * vyy * vzz
                + 2.0f * vxy * vxz * vyz
                - vxx * vyz * vyz
                - vyy * vxz * vxz
                - vzz * vxy * vxy;
        }
    }
}

void MLFeatureHessian::calcFeaturePrimitiveROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    const HessianMode mode = getMode();
    const float sigma =
        std::pow(2.0f, static_cast<float>(m_arg1));
    const float scaleFactor = sigma * sigma;
    const bool usesZ =
        mode == HessianMode::ZZ
        || mode == HessianMode::XZ
        || mode == HessianMode::YZ;
    const bool usesXYNeighbour = mode != HessianMode::ZZ;
    const MLROISlice sourceROI =
        usesXYNeighbour ? roi.expandedByPixels(1) : roi;
    const int gaussianIndex = data->getIndexForFeature(
                                  MLFeature::FeatureType::Gaussian,
                                  m_channel,
                                  m_is3D,
                                  m_arg1,
                                  0);

    const cv::Mat current = data->getROISliceFeature(
                                sliceID,
                                gaussianIndex,
                                sourceROI);
    cv::Mat previous;
    cv::Mat next;
    if (usesZ)
    {
        previous = data->getROISliceFeature(
                       qMax(0, sliceID - 1),
                       gaussianIndex,
                       sourceROI);
        next = data->getROISliceFeature(
                   qMin(slices.fileCount - 1, sliceID + 1),
                   gaussianIndex,
                   sourceROI);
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
                const int previousY = qMax(0, y - 1);
                const int nextY = qMin(geometry.fheight - 1, y + 1);
                const float *currentRow = current.ptr<float>(y);
                const float *previousYRow =
                    current.ptr<float>(previousY);
                const float *nextYRow = current.ptr<float>(nextY);
                const float *previousZRow =
                    usesZ ? previous.ptr<float>(y) : nullptr;
                const float *nextZRow =
                    usesZ ? next.ptr<float>(y) : nullptr;
                const float *previousZPreviousYRow =
                    mode == HessianMode::YZ
                    ? previous.ptr<float>(previousY)
                    : nullptr;
                const float *previousZNextYRow =
                    mode == HessianMode::YZ
                    ? previous.ptr<float>(nextY)
                    : nullptr;
                const float *nextZPreviousYRow =
                    mode == HessianMode::YZ
                    ? next.ptr<float>(previousY)
                    : nullptr;
                const float *nextZNextYRow =
                    mode == HessianMode::YZ
                    ? next.ptr<float>(nextY)
                    : nullptr;
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    const int previousX = qMax(0, x - 1);
                    const int nextX = qMin(geometry.fwidth - 1, x + 1);
                    float derivative = 0.0f;

                    switch (mode)
                    {
                    case HessianMode::XX:
                        derivative =
                            currentRow[nextX]
                            - 2.0f * currentRow[x]
                            + currentRow[previousX];
                        break;
                    case HessianMode::YY:
                        derivative =
                            nextYRow[x]
                            - 2.0f * currentRow[x]
                            + previousYRow[x];
                        break;
                    case HessianMode::XY:
                        derivative =
                            0.25f
                            * (nextYRow[nextX]
                               - previousYRow[nextX]
                               - nextYRow[previousX]
                               + previousYRow[previousX]);
                        break;
                    case HessianMode::ZZ:
                        derivative =
                            nextZRow[x]
                            - 2.0f * currentRow[x]
                            + previousZRow[x];
                        break;
                    case HessianMode::XZ:
                        derivative =
                            0.25f
                            * (nextZRow[nextX]
                               - previousZRow[nextX]
                               - nextZRow[previousX]
                               + previousZRow[previousX]);
                        break;
                    case HessianMode::YZ:
                        derivative =
                            0.25f
                            * (nextZNextYRow[x]
                               - previousZNextYRow[x]
                               - nextZPreviousYRow[x]
                               + previousZPreviousYRow[x]);
                        break;
                    case HessianMode::Determinant:
                        Q_UNREACHABLE();
                        break;
                    }

                    outputRow[x] = scaleFactor * derivative;
                }
            }
        }
    }
}

void MLFeatureHessian::calcFeatureDeterminantROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const auto featureIndex =
        [&](HessianMode mode)
    {
        return data->getIndexForFeature(
                   MLFeature::FeatureType::Hessian,
                   m_channel,
                   m_is3D,
                   m_arg1,
                   static_cast<int>(mode));
    };

    const cv::Mat xx = data->getROISliceFeature(
                           sliceID,
                           featureIndex(HessianMode::XX),
                           roi);
    const cv::Mat yy = data->getROISliceFeature(
                           sliceID,
                           featureIndex(HessianMode::YY),
                           roi);
    const cv::Mat xy = data->getROISliceFeature(
                           sliceID,
                           featureIndex(HessianMode::XY),
                           roi);
    cv::Mat zz;
    cv::Mat xz;
    cv::Mat yz;
    if (m_is3D)
    {
        zz = data->getROISliceFeature(
                 sliceID,
                 featureIndex(HessianMode::ZZ),
                 roi);
        xz = data->getROISliceFeature(
                 sliceID,
                 featureIndex(HessianMode::XZ),
                 roi);
        yz = data->getROISliceFeature(
                 sliceID,
                 featureIndex(HessianMode::YZ),
                 roi);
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

int MLFeatureHessian::getDependencyDepth()
{
    HessianMode mode = getMode();

    if (mode == HessianMode::Determinant)
    {
        if (m_is3D)
            return 4;
        else
            return 3;
    }
    else
    {
        if (m_is3D)
            return 3;
        else
            return 2;
    }
}

QString MLFeatureHessian::getArg1SetupString(int v)
{
    return QString("sigma=%1")
           .arg(std::pow(2.0f, static_cast<float>(v)));
}

QString MLFeatureHessian::getArg2SetupString(int v)
{
    HessianMode mode = static_cast<HessianMode>(v);

    switch (mode)
    {
    case HessianMode::XX:
        return "xx";
    case HessianMode::YY:
        return "yy";
    case HessianMode::XY:
        return "xy";
    case HessianMode::ZZ:
        return "zz";
    case HessianMode::XZ:
        return "xz";
    case HessianMode::YZ:
        return "yz";
    case HessianMode::Determinant:
        return "determinant";
    default:
        return "";
    }
}


int MLFeatureHessian::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1 && !max) return 0;
    if (arg == 1 && max) return 6;
    if (arg == 2 && !max) return 0;
    if (arg == 2 && max) return 6;
    return 0;
}
