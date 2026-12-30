/**
 * @file
 * Source: Mlfeaturegradientcomponent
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
#include "ml/features/mlfeaturegradientcomponent.h"

#include "app/globals.h"
#include "ml/features/mlfeaturegaussian.h"
#include "ml/mlroislice.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

#include <cmath>

MLFeatureGradientComponent::MLFeatureGradientComponent(Channel channel, int arg1, GradientDirection dir)
    : MLFeature(FeatureType::Gradient_component, channel, false, arg1, static_cast<int>(dir))
{
}

MLFeatureGradientComponent::MLFeatureGradientComponent(Channel channel, int arg1, int arg2)
    : MLFeature(FeatureType::Gradient_component, channel, false, arg1, arg2)
{
}

MLFeatureGradientComponent::GradientDirection MLFeatureGradientComponent::getDirection() const
{
    return static_cast<GradientDirection>(m_arg2);
}

QString MLFeatureGradientComponent::getDirectionString() const
{
    switch (getDirection())
    {
    case GradientDirection::X:
        return "x";
    case GradientDirection::Y:
        return "y";
    case GradientDirection::Z:
        return "z";
    default:
        return "?";
    }
}

void MLFeatureGradientComponent::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    const ProjectSlices sliceList = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    float sigma = std::pow(2.0f, static_cast<float>(m_arg1));
    float scaleFactor = sigma;

    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == geometry.fwidth);
    Q_ASSERT(mat.rows == geometry.fheight);
    Q_ASSERT(sliceID >= 0 && sliceID < sliceList.fileCount);

    MLProgress::setDetailText(
        QString("Calculating %1")
        .arg(getPrettyFullName())
    );

    switch (getDirection())
    {
    case GradientDirection::X:
    {
        int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, false, m_arg1, 0);
        cv::Mat slice = data->getWholeSliceFeature(sliceID, gauIndex);
        calcFirstDerivativeX(data->project(), mat, slice, scaleFactor);
        break;
    }

    case GradientDirection::Y:
    {
        int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, false, m_arg1, 0);
        cv::Mat slice = data->getWholeSliceFeature(sliceID, gauIndex);
        calcFirstDerivativeY(data->project(), mat, slice, scaleFactor);
        break;
    }

    case GradientDirection::Z:
    {
        int gauIndex = data->getIndexForFeature(MLFeature::FeatureType::Gaussian, m_channel, true, m_arg1, 0);

        int prevSlice = std::max(0, sliceID - 1);
        int nextSlice = std::min(sliceList.fileCount - 1, sliceID + 1);

        QVector<cv::Mat> slices;
        slices.append(data->getWholeSliceFeature(prevSlice, gauIndex));
        slices.append(data->getWholeSliceFeature(sliceID, gauIndex));
        slices.append(data->getWholeSliceFeature(nextSlice, gauIndex));

        calcFirstDerivativeZ(data->project(), mat, slices, 1, scaleFactor);
        break;
    }

    default:
        Q_ASSERT(false);
        break;
    }
}

bool MLFeatureGradientComponent::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    const ProjectSlices slices = data->project().slices();
    const ProjectGeometry geometry = data->project().geometry();
    const float scaleFactor =
        std::pow(2.0f, static_cast<float>(m_arg1));
    const GradientDirection direction = getDirection();
    const bool zDirection = direction == GradientDirection::Z;
    const MLROISlice sourceROI =
        zDirection ? roi : roi.expandedByPixels(1);
    const int gaussianIndex = data->getIndexForFeature(
                                  MLFeature::FeatureType::Gaussian,
                                  m_channel,
                                  zDirection,
                                  m_arg1,
                                  0);

    cv::Mat current;
    cv::Mat previous;
    cv::Mat next;
    if (zDirection)
    {
        const int previousSlice = qMax(0, sliceID - 1);
        const int nextSlice = qMin(slices.fileCount - 1, sliceID + 1);
        previous = data->getROISliceFeature(
                       previousSlice,
                       gaussianIndex,
                       sourceROI);
        next = data->getROISliceFeature(
                   nextSlice,
                   gaussianIndex,
                   sourceROI);
    }
    else
    {
        current = data->getROISliceFeature(
                      sliceID,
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
                const float *currentRow =
                    zDirection ? nullptr : current.ptr<float>(y);
                const float *previousYRow =
                    direction == GradientDirection::Y
                    ? current.ptr<float>(previousY)
                    : nullptr;
                const float *nextYRow =
                    direction == GradientDirection::Y
                    ? current.ptr<float>(nextY)
                    : nullptr;
                const float *previousZRow =
                    zDirection ? previous.ptr<float>(y) : nullptr;
                const float *nextZRow =
                    zDirection ? next.ptr<float>(y) : nullptr;
                float *outputRow = mat.ptr<float>(y);

                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    switch (direction)
                    {
                    case GradientDirection::X:
                    {
                        const int previousX = qMax(0, x - 1);
                        const int nextX = qMin(geometry.fwidth - 1, x + 1);
                        outputRow[x] =
                            scaleFactor * 0.5f
                            * (currentRow[nextX]
                               - currentRow[previousX]);
                        break;
                    }
                    case GradientDirection::Y:
                        outputRow[x] =
                            scaleFactor * 0.5f
                            * (nextYRow[x] - previousYRow[x]);
                        break;
                    case GradientDirection::Z:
                        outputRow[x] =
                            scaleFactor * 0.5f
                            * (nextZRow[x] - previousZRow[x]);
                        break;
                    }
                }
            }
        }
    }

    return false;
}

QList<MLFeature *> MLFeatureGradientComponent::getDependencies()
{
    QList<MLFeature *> deps;

    switch (getDirection())
    {
    case GradientDirection::X:
    case GradientDirection::Y:
        deps.append(new MLFeatureGaussian(m_channel, false, m_arg1));
        break;

    case GradientDirection::Z:
        deps.append(new MLFeatureGaussian(m_channel, true, m_arg1));
        break;

    default:
        Q_ASSERT(false);
        break;
    }

    return deps;
}

QString MLFeatureGradientComponent::getPrettyName()
{
    return "grad. comp.";
}

QString MLFeatureGradientComponent::getPrettyArgs()
{
    return QString("sigma=%1, %2")
           .arg(std::pow(2.0f, static_cast<float>(m_arg1)))
           .arg(getDirectionString());
}

QString MLFeatureGradientComponent::getPretty3D()
{
    return "";
}

QString MLFeatureGradientComponent::getTypeCodeForFile()
{
    return "grc";
}

QString MLFeatureGradientComponent::getArgsForFile()
{
    return QString("@%1@%2").arg(m_arg1).arg(m_arg2);
}

QString MLFeatureGradientComponent::get3DForFile()
{
    return "";
}

int MLFeatureGradientComponent::getDependencyDepth()
{
    switch (getDirection())
    {
    case GradientDirection::X:
    case GradientDirection::Y:
        return 2; // Gaussian2D -> gradient
    case GradientDirection::Z:
        return 3; // Gaussian3D -> gradient
    default:
        Q_ASSERT(false);
        return 0;
    }
}

QString MLFeatureGradientComponent::getArg1SetupString(int v)
{
    return QString("sigma=%1")
           .arg(std::pow(2.0f, static_cast<float>(v)));
}

QString MLFeatureGradientComponent::getArg2SetupString(int v)
{
    GradientDirection dir = static_cast<GradientDirection>(v);

    switch (dir)
    {
    case GradientDirection::X:
        return "x";
    case GradientDirection::Y:
        return "y";
    case GradientDirection::Z:
        return "z";
    default:
        return "";
    }
}


int MLFeatureGradientComponent::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1 && !max) return 0;
    if (arg == 1 && max) return 6;
    if (arg == 2 && !max) return 0;
    if (arg == 2 && max) return 2;
    return 0;
}
