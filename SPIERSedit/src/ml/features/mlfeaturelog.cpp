/**
 * @file
 * Source: Mlfeaturelog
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
#include "ml/features/mlfeaturelog.h"
#include "app/globals.h"
#include "ml/mlprogress.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/mlroislice.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

MLFeatureLoG::MLFeatureLoG(Channel channel, bool is3D, int arg1)
    : MLFeature(FeatureType::Laplacian_of_gaussian, channel, is3D, arg1, 0)
{
}

void MLFeatureLoG::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    if (m_is3D)
        calcFeatureLoG3D(mat, sliceID, data);
    else
        calcFeatureLoG2D(mat, sliceID, data);
}

bool MLFeatureLoG::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    const float sigma = std::pow(2.0f, m_arg1);
    const float scaleFactor = sigma * sigma;
    const MLROISlice sourceROI = roi.expandedByPixels(1);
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
    if (m_is3D)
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
                    m_is3D ? previous.ptr<float>(y) : nullptr;
                const float *nextZRow =
                    m_is3D ? next.ptr<float>(y) : nullptr;
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    const int previousX = qMax(0, x - 1);
                    const int nextX = qMin(geometry.fwidth - 1, x + 1);
                    const float centre = currentRow[x];
                    float laplacian =
                        currentRow[previousX]
                        + currentRow[nextX]
                        + previousYRow[x]
                        + nextYRow[x]
                        - 4.0f * centre;
                    if (m_is3D)
                    {
                        laplacian +=
                            nextZRow[x]
                            - 2.0f * centre
                            + previousZRow[x];
                    }
                    outputRow[x] = scaleFactor * laplacian;
                }
            }
        }
    }

    return false;
}

QList<MLFeature *> MLFeatureLoG::getDependencies()
{
    QList<MLFeature *> deps;
    deps.append(new MLFeatureGaussian(m_channel, m_is3D, m_arg1));
    return deps;
}

QString MLFeatureLoG::getPrettyName()
{
    return "lapl. gauss.";
}

QString MLFeatureLoG::getPrettyArgs()
{
    return QString("sigma=%1").arg(std::pow(2.0f, m_arg1));
}

QString MLFeatureLoG::getPretty3D()
{
    if (m_is3D)
        return "3D";
    else
        return "2D";
}

QString MLFeatureLoG::getTypeCodeForFile()
{
    return "log";
}

QString MLFeatureLoG::getArgsForFile()
{
    return QString("@%1").arg(m_arg1);
}

QString MLFeatureLoG::get3DForFile()
{
    if (m_is3D)
        return "3";
    else
        return "2";
}

void MLFeatureLoG::calcFeatureLoG2D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    float sigma = std::pow(2.0f, m_arg1);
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

    calcLaplacian2D(data->project(), mat, slice, scaleFactor);
}

void MLFeatureLoG::calcFeatureLoG3D(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices sliceList = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    float sigma = std::pow(2.0f, m_arg1);
    float scaleFactor = sigma * sigma;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < sliceList.fileCount);

    int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, true, m_arg1, 0);

    int z0 = std::max(0, sliceID - 1);
    int z1 = std::min(sliceList.fileCount - 1, sliceID + 1);

    QVector<cv::Mat> slices;
    for (int z = z0; z <= z1; ++z)
        slices.append(data->getWholeSliceFeature(z, gauIndex));

    int centralSliceIndex = sliceID - z0;

    cv::Mat xyTerm(geometry.fheight, geometry.fwidth, CV_32F);
    cv::Mat zTerm(geometry.fheight, geometry.fwidth, CV_32F);

    calcLaplacian2D(data->project(), xyTerm, slices[centralSliceIndex], scaleFactor);
    calcSecondDerivativeZZ(data->project(), zTerm, slices, centralSliceIndex, scaleFactor);

    MLProgress::setDetailText(
        QString("Combining %1")
        .arg(getPrettyFullName())
    );

    cv::add(xyTerm, zTerm, mat);
}

int MLFeatureLoG::getDependencyDepth()
{
    if (m_is3D)
        return 3;
    else
        return 2;
}

QString MLFeatureLoG::getArg1SetupString(int v)
{
    return QString("sigma=%1")
           .arg(std::pow(2.0f, v));
}

QString MLFeatureLoG::getArg2SetupString(int)
{
    return "";
}
