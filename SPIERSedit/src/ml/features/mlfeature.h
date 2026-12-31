/**
 * @file
 * Header: Mlfeature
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
#pragma once

#include <QObject>
#include "opencv2/core.hpp"

class MLCachedAccess;
class MLROISlice;
class Project;
class MLFeature
{
public:
    virtual ~MLFeature() = default;
    virtual void calculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data) = 0; //makes class abstract
    virtual bool calculateFeatureROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        const MLROISlice &roi);
    enum class FeatureType
    {
        Gaussian,
        Difference_of_gaussians,
        Intensity,
        Contrast,
        Gradient_magnitude,
        Laplacian_of_gaussian,
        Local_variance,
        Tensor_component_local,
        Tensor_component_wide,
        Tensor_determinant_local,
        Tensor_determinant_wide,
        Tensor_coherence_local,
        Tensor_coherence_wide,
        Tensor_trace_local,
        Tensor_trace_wide,

        Hessian,
        Square,
        Gradient_component
    };

    enum class Channel
    {
        Intensity,
        Red,
        Green,
        Blue,
        R_G,
        G_B
    };

    MLFeature(FeatureType type, Channel channel, bool is3D, int arg1 = 0, int arg2 = 0);
    virtual QList<MLFeature *> getDependencies() = 0;
    virtual QString getPrettyName() = 0;
    virtual QString getPrettyArgs() = 0;
    QString getPrettyChannel();
    static QString getPrettyChannel(Channel i);
    virtual QString getPretty3D() = 0;
    virtual int getDependencyDepth() = 0;
    virtual QString getArg1SetupString(int v) = 0;
    virtual QString getArg2SetupString(int v) = 0;
    bool isSelected();
    void setSelected(bool selected);
    FeatureType getType();
    Channel getChannel();
    int getArg1();
    int getArg2();
    bool is3D();
    QString getEncodedNameForFile();

    QString getPrettyFullName();
    bool compare(FeatureType type, Channel channel, bool is3D, int arg1, int arg2);
    bool compare(MLFeature *other);
    QString dump();
    void setImportance(int percent);
    int getImportance();
    int getXYSupportRadius() const;
    static MLFeature *createFromData(FeatureType type, Channel channel, bool is3D, int arg1, int arg2);
    virtual int getMinMaxForArgs(int arg, bool max);
protected:
    FeatureType m_type;
    Channel m_channel;
    bool m_isSelected = false;
    bool m_is3D;
    int m_arg1;
    int m_arg2;
    int m_importancePercent;

    virtual QString getTypeCodeForFile() = 0;
    QString getChannelCodeForFile();
    virtual QString getArgsForFile() = 0;
    virtual QString get3DForFile() = 0;

    void calcFeatureDifferenceOfFeatures(cv::Mat &mat, int sliceID,
                                         MLCachedAccess *data, int featureIndex1, int featureIndex2);
    void calcFeatureDifferenceOfFeaturesROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        int featureIndex1,
        int featureIndex2,
        const MLROISlice &roi);
    void calcLocalMean2D(Project &project, cv::Mat &out, const cv::Mat &in, int radiusLog2);
    void calcZMean(Project &project, cv::Mat &out, const QVector<cv::Mat> &slicesIn, int centralSliceIndex, int radiusLog2);

    void calcLaplacian2D(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);

    void calcSecondDerivativeXX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void calcSecondDerivativeYY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void calcSecondDerivativeXY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);

    void calcSecondDerivativeZZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void calcSecondDerivativeXZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void calcSecondDerivativeYZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void calcGaussian1DKernel(QVector<float> &kernel, float sigma);
    void calcGaussian2D(Project &project, cv::Mat &out, const cv::Mat &in, float sigma);
    void calcFirstDerivativeX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void calcFirstDerivativeY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void calcFirstDerivativeZ(Project &project, cv::Mat &out, const QVector<cv::Mat> &slicesIn, int centralSliceIndex, float scaleFactor = 1.0f);
    void calcFeatureProductOfFeatures(cv::Mat &mat, int sliceID,
                                      MLCachedAccess *data, int featureIndex1, int featureIndex2);
    void calcTensorComponentROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        int component,
        int radiusLog2,
        const MLROISlice &roi);
    void calcTensorTraceROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);
    void calcTensorDeterminantROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);
    void calcTensorCoherenceROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);

    void calcMatrixProduct(Project &project, cv::Mat &out, const cv::Mat &in1, const cv::Mat &in2);

};
