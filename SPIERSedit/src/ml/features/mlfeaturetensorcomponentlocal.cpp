/**
 * @file
 * Source: Mlfeaturetensorcomponentlocal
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
#include "ml/features/mlfeaturetensorcomponentlocal.h"

#include "app/globals.h"
#include "ml/features/mlfeaturegradientcomponent.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "project/projectmanager.h"

#include <cmath>

MLFeatureTensorComponentLocal::MLFeatureTensorComponentLocal(Channel channel,  int arg1, TensorComponent component)
    : MLFeature(FeatureType::Tensor_component_local, channel, false, arg1, static_cast<int>(component))
{
}

MLFeatureTensorComponentLocal::MLFeatureTensorComponentLocal(Channel channel, int arg1, int arg2)
    : MLFeature(FeatureType::Tensor_component_local, channel, false, arg1, arg2)
{
}

MLFeatureTensorComponentLocal::TensorComponent MLFeatureTensorComponentLocal::getComponent() const
{
    return static_cast<TensorComponent>(m_arg2);
}

QString MLFeatureTensorComponentLocal::getComponentString() const
{
    switch (getComponent())
    {
    case TensorComponent::XX:
        return "xx";
    case TensorComponent::YY:
        return "yy";
    case TensorComponent::ZZ:
        return "zz";
    case TensorComponent::XY:
        return "xy";
    case TensorComponent::XZ:
        return "xz";
    case TensorComponent::YZ:
        return "yz";
    default:
        return "?";
    }
}

int MLFeatureTensorComponentLocal::getIntegrationRadiusLog2() const
{
    return m_arg1;   // local flavour: rho = sigma
}

void MLFeatureTensorComponentLocal::calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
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

    using GD = MLFeatureGradientComponent::GradientDirection;

    switch (getComponent())
    {
    case TensorComponent::XX:
    {
        int gxIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::X));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gxIndex, gxIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    case TensorComponent::YY:
    {
        int gyIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Y));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gyIndex, gyIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    case TensorComponent::ZZ:
    {
        int gzIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Z));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gzIndex, gzIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    case TensorComponent::XY:
    {
        int gxIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::X));
        int gyIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Y));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gxIndex, gyIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    case TensorComponent::XZ:
    {
        int gxIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::X));
        int gzIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Z));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gxIndex, gzIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    case TensorComponent::YZ:
    {
        int gyIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Y));
        int gzIndex = data->getIndexForFeature(MLFeature::FeatureType::Gradient_component, m_channel, false, m_arg1,
                                               static_cast<int>(GD::Z));

        cv::Mat prod(geometry.fheight, geometry.fwidth, CV_32F);
        calcFeatureProductOfFeatures(prod, sliceID, data, gyIndex, gzIndex);
        calcLocalMean2D(data->project(), mat, prod, getIntegrationRadiusLog2());
        break;
    }

    default:
        Q_ASSERT(false);
        break;
    }
}

bool MLFeatureTensorComponentLocal::calculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    calcTensorComponentROI(
        mat,
        sliceID,
        data,
        static_cast<int>(getComponent()),
        getIntegrationRadiusLog2(),
        roi);
    return false;
}

QList<MLFeature *> MLFeatureTensorComponentLocal::getDependencies()
{
    QList<MLFeature *> deps;

    using GD = MLFeatureGradientComponent::GradientDirection;

    switch (getComponent())
    {
    case TensorComponent::XX:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::X));
        break;

    case TensorComponent::YY:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Y));
        break;

    case TensorComponent::ZZ:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Z));
        break;

    case TensorComponent::XY:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::X));
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Y));
        break;

    case TensorComponent::XZ:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::X));
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Z));
        break;

    case TensorComponent::YZ:
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Y));
        deps.append(new MLFeatureGradientComponent(m_channel, m_arg1, GD::Z));
        break;

    default:
        Q_ASSERT(false);
        break;
    }

    return deps;
}

QString MLFeatureTensorComponentLocal::getPrettyName()
{
    return "tensor local";
}

QString MLFeatureTensorComponentLocal::getPrettyArgs()
{
    return QString("sigma=%1, %2")
           .arg(std::pow(2.0f, static_cast<float>(m_arg1)))
           .arg(getComponentString());
}

QString MLFeatureTensorComponentLocal::getPretty3D()
{
    return "";
}

QString MLFeatureTensorComponentLocal::getTypeCodeForFile()
{
    return "tcl";
}

QString MLFeatureTensorComponentLocal::getArgsForFile()
{
    return QString("@%1@%2").arg(m_arg1).arg(m_arg2);
}

QString MLFeatureTensorComponentLocal::get3DForFile()
{
    return "";
}

int MLFeatureTensorComponentLocal::getDependencyDepth()
{
    return 4;
}

int MLFeatureTensorComponentLocal::getMinMaxForArgs(int arg, bool max)
{
    if (arg == 1)
        return max ? 6 : 0;

    if (arg == 2)
        return max ? 5 : 0;

    return 0;
}

QString MLFeatureTensorComponentLocal::getArg1SetupString(int v)
{
    return QString("sigma=%1")
           .arg(std::pow(2.0f, static_cast<float>(v)));
}

QString MLFeatureTensorComponentLocal::getArg2SetupString(int v)
{
    TensorComponent component = static_cast<TensorComponent>(v);

    switch (component)
    {
    case TensorComponent::XX:
        return "xx";
    case TensorComponent::YY:
        return "yy";
    case TensorComponent::ZZ:
        return "zz";
    case TensorComponent::XY:
        return "xy";
    case TensorComponent::XZ:
        return "xz";
    case TensorComponent::YZ:
        return "yz";
    default:
        return "";
    }
}
