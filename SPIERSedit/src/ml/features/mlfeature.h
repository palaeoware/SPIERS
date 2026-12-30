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
    virtual void CalculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data) = 0; //makes class abstract
    virtual bool CalculateFeatureROI(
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
    virtual QList<MLFeature *>GetDependencies() = 0;
    virtual QString GetPrettyName() = 0;
    virtual QString GetPrettyArgs() = 0;
    QString GetPrettyChannel();
    static QString GetPrettyChannel(Channel i);
    virtual QString GetPretty3D() = 0;
    virtual int GetDependencyDepth() = 0;
    virtual QString GetArg1SetupString(int v) = 0;
    virtual QString GetArg2SetupString(int v) = 0;
    bool IsSelected();
    void SetSelected(bool selected);
    FeatureType GetType();
    Channel GetChannel();
    int GetArg1();
    int GetArg2();
    bool is3D();
    QString GetEncodedNameForFile();

    QString GetPrettyFullName();
    bool Compare(FeatureType type, Channel channel, bool is3D, int arg1, int arg2);
    bool Compare(MLFeature *other);
    QString Dump();
    void SetImportance(int percent);
    int GetImportance();
    int GetXYSupportRadius() const;
    static MLFeature *CreateFromData(FeatureType type, Channel channel, bool is3D, int arg1, int arg2);
    virtual int GetMinMaxForArgs(int arg, bool max);
protected:
    FeatureType m_type;
    Channel m_channel;
    bool m_isSelected = false;
    bool m_is3D;
    int m_arg1;
    int m_arg2;
    int m_importancePercent;

    virtual QString GetTypeCodeForFile() = 0;
    QString GetChannelCodeForFile();
    virtual QString GetArgsForFile() = 0;
    virtual QString Get3DForFile() = 0;

    void CalcFeatureDifferenceOfFeatures(cv::Mat &mat, int sliceID,
                                         MLCachedAccess *data, int featureIndex1, int featureIndex2);
    void CalcFeatureDifferenceOfFeaturesROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        int featureIndex1,
        int featureIndex2,
        const MLROISlice &roi);
    void CalcLocalMean2D(Project &project, cv::Mat &out, const cv::Mat &in, int radiusLog2);
    void CalcZMean(Project &project, cv::Mat &out, const QVector<cv::Mat> &slicesIn, int centralSliceIndex, int radiusLog2);

    void CalcLaplacian2D(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);

    void CalcSecondDerivativeXX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void CalcSecondDerivativeYY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void CalcSecondDerivativeXY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);

    void CalcSecondDerivativeZZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void CalcSecondDerivativeXZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void CalcSecondDerivativeYZ(Project &project, cv::Mat &out,
                                const QVector<cv::Mat> &slicesIn,
                                int centralSliceIndex,
                                float scaleFactor = 1.0f);

    void CalcGaussian1DKernel(QVector<float> &kernel, float sigma);
    void CalcGaussian2D(Project &project, cv::Mat &out, const cv::Mat &in, float sigma);
    void CalcFirstDerivativeX(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void CalcFirstDerivativeY(Project &project, cv::Mat &out, const cv::Mat &in, float scaleFactor = 1.0f);
    void CalcFirstDerivativeZ(Project &project, cv::Mat &out, const QVector<cv::Mat> &slicesIn, int centralSliceIndex, float scaleFactor = 1.0f);
    void CalcFeatureProductOfFeatures(cv::Mat &mat, int sliceID,
                                      MLCachedAccess *data, int featureIndex1, int featureIndex2);
    void CalcTensorComponentROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        int component,
        int radiusLog2,
        const MLROISlice &roi);
    void CalcTensorTraceROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);
    void CalcTensorDeterminantROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);
    void CalcTensorCoherenceROI(
        cv::Mat &mat,
        int sliceID,
        MLCachedAccess *data,
        FeatureType componentType,
        const MLROISlice &roi);

    void CalcMatrixProduct(Project &project, cv::Mat &out, const cv::Mat &in1, const cv::Mat &in2);

};
