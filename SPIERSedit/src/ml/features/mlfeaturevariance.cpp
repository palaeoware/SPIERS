/**
 * @file
 * Source: Mlfeaturevariance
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
#include "ml/features/mlfeaturevariance.h"
#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/features/mlfeatureintensity.h"
#include "ml/features/mlfeaturesquareintensity.h"
#include "ml/mlroislice.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

#include <cmath>

MLFeatureVariance::MLFeatureVariance(Channel channel, bool is3D, int arg1)
    : MLFeature(FeatureType::Local_variance, channel, is3D, arg1, 0)
{}

void MLFeatureVariance::CalculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    if (m_is3D)
        CalcFeatureVariance3D(mat, sliceID, data);
    else
        CalcFeatureVariance2D(mat, sliceID, data);
}

bool MLFeatureVariance::CalculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    const int radius =
        static_cast<int>(std::pow(2.0f, m_arg1));
    const MLROISlice sourceROI =
        roi.expandedByPixels(radius);
    const int intensityIndex = data->GetIndexForFeature(
                                   MLFeature::FeatureType::Intensity,
                                   m_channel,
                                   false,
                                   0,
                                   0);
    const int squareIndex = data->GetIndexForFeature(
                                MLFeature::FeatureType::Square,
                                m_channel,
                                false,
                                0,
                                0);
    const int firstZOffset = m_is3D ? -radius : 0;
    const int lastZOffset = m_is3D ? radius : 0;

    QVector<cv::Mat> intensitySlices;
    QVector<cv::Mat> squareSlices;
    intensitySlices.reserve(lastZOffset - firstZOffset + 1);
    squareSlices.reserve(lastZOffset - firstZOffset + 1);
    for (int zOffset = firstZOffset;
            zOffset <= lastZOffset;
            zOffset++)
    {
        const int z = qBound(
                          0,
                          sliceID + zOffset,
                          slices.fileCount - 1);
        intensitySlices.append(data->GetROISliceFeature(
                                   z,
                                   intensityIndex,
                                   sourceROI));
        squareSlices.append(data->GetROISliceFeature(
                                z,
                                squareIndex,
                                sourceROI));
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
                const int firstY = qMax(0, y - radius);
                const int lastY = qMin(geometry.fheight - 1, y + radius);
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    const int firstX = qMax(0, x - radius);
                    const int lastX = qMin(geometry.fwidth - 1, x + radius);
                    const int xySampleCount =
                        (lastX - firstX + 1)
                        * (lastY - firstY + 1);
                    double intensityMeanSum = 0.0;
                    double squareMeanSum = 0.0;

                    for (int z = 0;
                            z < intensitySlices.size();
                            z++)
                    {
                        double intensitySum = 0.0;
                        double squareSum = 0.0;
                        for (int sourceY = firstY;
                                sourceY <= lastY;
                                sourceY++)
                        {
                            const float *intensityRow =
                                intensitySlices[z].ptr<float>(
                                    sourceY);
                            const float *squareRow =
                                squareSlices[z].ptr<float>(
                                    sourceY);
                            for (int sourceX = firstX;
                                    sourceX <= lastX;
                                    sourceX++)
                            {
                                intensitySum +=
                                    intensityRow[sourceX];
                                squareSum += squareRow[sourceX];
                            }
                        }

                        // Preserve the full calculation's intermediate
                        // per-slice float means before averaging in Z.
                        intensityMeanSum += static_cast<float>(
                                                intensitySum / xySampleCount);
                        squareMeanSum += static_cast<float>(
                                             squareSum / xySampleCount);
                    }

                    const float mean = static_cast<float>(
                                           intensityMeanSum
                                           / intensitySlices.size());
                    const float squareMean = static_cast<float>(
                                                 squareMeanSum / squareSlices.size());
                    outputRow[x] =
                        qMax(0.0f, squareMean - mean * mean);
                }
            }
        }
    }

    return false;
}

QList<MLFeature *> MLFeatureVariance::GetDependencies()
{
    QList<MLFeature *> deps;
    deps.append(new MLFeatureIntensity(m_channel));
    deps.append(new MLFeatureSquareIntensity(m_channel));
    return deps;
}

QString MLFeatureVariance::GetPrettyName()
{
    return "variance";
}

QString MLFeatureVariance::GetPrettyArgs()
{
    return QString("Radius=%1").arg(pow(2.0f, m_arg1));
}

QString MLFeatureVariance::GetPretty3D()
{
    if (m_is3D)
        return "3D";
    else
        return "2D";
}

int MLFeatureVariance::GetDependencyDepth()
{
    if (m_is3D)
        return 3;
    else
        return 2;
}

QString MLFeatureVariance::GetTypeCodeForFile()
{
    return "var";
}

QString MLFeatureVariance::GetArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}

QString MLFeatureVariance::Get3DForFile()
{
    if (m_is3D)
        return "3";
    else
        return "2";
}

void MLFeatureVariance::CalcFeatureVariance2D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int idxIntensity = data->GetIndexForFeature(MLFeature::FeatureType::Intensity, m_channel, false, 0, 0);
    int idxSquare    = data->GetIndexForFeature(MLFeature::FeatureType::Square, m_channel, false, 0, 0);

    cv::Mat intensity = data->GetWholeSliceFeature(sliceID, idxIntensity);
    cv::Mat square    = data->GetWholeSliceFeature(sliceID, idxSquare);

    cv::Mat meanI(geometry.fheight, geometry.fwidth, CV_32F);
    cv::Mat meanI2(geometry.fheight, geometry.fwidth, CV_32F);

    CalcLocalMean2D(data->project(), meanI, intensity, m_arg1);
    CalcLocalMean2D(data->project(), meanI2, square, m_arg1);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1: %2%")
                .arg(GetPrettyFullName())
                .arg((y * 100) / geometry.fheight)
            );

        const float *rowMeanI  = meanI.ptr<float>(y);
        const float *rowMeanI2 = meanI2.ptr<float>(y);
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            float m  = rowMeanI[x];
            float m2 = rowMeanI2[x];

            float var = m2 - m * m;
            if (var < 0.0f)
                var = 0.0f;

            outRow[x] = var;
        }
    }
}

void MLFeatureVariance::CalcFeatureVariance3D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < slices.fileCount);

    int idxIntensity = data->GetIndexForFeature(MLFeature::FeatureType::Intensity, m_channel, false, 0, 0);
    int idxSquare    = data->GetIndexForFeature(MLFeature::FeatureType::Square, m_channel, false, 0, 0);

    int r = static_cast<int>(pow(2.0f, m_arg1));



    QVector<cv::Mat> intensitySlices2DMean;
    QVector<cv::Mat> squareSlices2DMean;

    intensitySlices2DMean.reserve(r * 2 + 1);
    squareSlices2DMean.reserve(r * 2 + 1);

    for (int i = -r; i <= r; ++i)
    {
        int z = sliceID + i;
        if (z < 0) z = 0;
        if (z > slices.fileCount - 1) z = slices.fileCount - 1;
        cv::Mat intensity = data->GetWholeSliceFeature(z, idxIntensity);
        cv::Mat square    = data->GetWholeSliceFeature(z, idxSquare);

        cv::Mat meanI2D(geometry.fheight, geometry.fwidth, CV_32F);
        cv::Mat meanI22D(geometry.fheight, geometry.fwidth, CV_32F);

        CalcLocalMean2D(data->project(), meanI2D, intensity, m_arg1);
        CalcLocalMean2D(data->project(), meanI22D, square, m_arg1);

        intensitySlices2DMean.append(meanI2D);
        squareSlices2DMean.append(meanI22D);
    }

    cv::Mat meanI3D(geometry.fheight, geometry.fwidth, CV_32F);
    cv::Mat meanI23D(geometry.fheight, geometry.fwidth, CV_32F);

    CalcZMean(data->project(), meanI3D, intensitySlices2DMean, r, m_arg1);
    CalcZMean(data->project(), meanI23D, squareSlices2DMean, r, m_arg1);

    for (int y = 0; y < geometry.fheight; ++y)
    {
        if (y % 50 == 0)
            MLProgress::setDetailText(
                QString("Calculating %1: %2%")
                .arg(GetPrettyFullName())
                .arg((y * 100) / geometry.fheight)
            );

        const float *rowMeanI  = meanI3D.ptr<float>(y);
        const float *rowMeanI2 = meanI23D.ptr<float>(y);
        float *outRow = mat.ptr<float>(y);

        for (int x = 0; x < geometry.fwidth; ++x)
        {
            float m  = rowMeanI[x];
            float m2 = rowMeanI2[x];

            float var = m2 - m * m;
            if (var < 0.0f)
                var = 0.0f;

            outRow[x] = var;
        }
    }
}

QString MLFeatureVariance::GetArg1SetupString(int v)
{
    return QString("radius=%1")
           .arg(pow(2.0f, v));
}

QString MLFeatureVariance::GetArg2SetupString(int)
{
    return "";
}
