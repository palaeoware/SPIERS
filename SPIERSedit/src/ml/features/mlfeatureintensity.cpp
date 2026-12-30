/**
 * @file
 * Source: Mlfeatureintensity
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
#include "ml/features/mlfeatureintensity.h"
#include "app/logging.h"
#include "ml/mlprogress.h"
#include "ml/mlcachedaccess.h"
#include "ml/mlroislice.h"
#include "project/projectmanager.h"

#include <QDebug>

MLFeatureIntensity::MLFeatureIntensity(Channel channel)
    : MLFeature(FeatureType::Intensity, channel, false, 0, 0)
{

}

void MLFeatureIntensity::CalculateFeature(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    if (m_channel == MLFeature::Channel::Intensity)
        CalcFeatureIntensity(mat, sliceID, data);
    else
        CalcFeatureColor(mat, sliceID, data);
}

bool MLFeatureIntensity::CalculateFeatureROI(
    cv::Mat &mat,
    int sliceID,
    MLCachedAccess *data,
    const MLROISlice &roi)
{
    Q_ASSERT(mat.type() == CV_32F);
    Q_ASSERT(mat.cols == data->GetXSize());
    Q_ASSERT(mat.rows == data->GetYSize());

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
                float *outRow = mat.ptr<float>(y);
                for (int x = tile.left(); x <= tile.right(); x++)
                {
                    if (m_channel == MLFeature::Channel::Intensity)
                    {
                        outRow[x] =
                            data->GetIntensityAsFloat(x, y, sliceID);
                        continue;
                    }

                    const QColor colour =
                        data->GetRGBFloat(x, y, sliceID);
                    switch (m_channel)
                    {
                    case MLFeature::Channel::Red:
                        outRow[x] = colour.redF();
                        break;
                    case MLFeature::Channel::Green:
                        outRow[x] = colour.greenF();
                        break;
                    case MLFeature::Channel::Blue:
                        outRow[x] = colour.blueF();
                        break;
                    case MLFeature::Channel::R_G:
                        outRow[x] = colour.redF() - colour.greenF();
                        break;
                    case MLFeature::Channel::G_B:
                        outRow[x] = colour.greenF() - colour.blueF();
                        break;
                    case MLFeature::Channel::Intensity:
                        Q_UNREACHABLE();
                        break;
                    }
                }
            }
        }
    }

    return false;
}

void MLFeatureIntensity::CalcFeatureIntensity(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    int xSize = data->GetXSize();
    int ySize = data->GetYSize();

    for (int y = 0; y < ySize; y++)
    {
        if (y % 250 == 0)
            MLProgress::setDetailText(
                QString("Calculating intensity feature for slice %1: %2%").arg(sliceID)
                .arg((y * 100) / ySize)
            );
        for (int x = 0; x < xSize; x++)
        {
            mat.at<float>(y, x) = data->GetIntensityAsFloat(x, y, sliceID);
        }
    }
}

void MLFeatureIntensity::CalcFeatureColor(cv::Mat &mat, int sliceID, MLCachedAccess *data)
{
    int xSize = data->GetXSize();
    int ySize = data->GetYSize();

    switch (m_channel)
    {

    case MLFeature::Channel::Intensity:
        qCWarning(lcMl) << "MLFeatureIntensity::CalcFeatureColor: called for the intensity channel, which is not a colour channel";
        break;
    case MLFeature::Channel::Red:
        for (int y = 0; y < ySize; y++)
        {
            if (y % 250 == 0)
                MLProgress::setDetailText(
                    QString("Calculating red intensity feature for slice %1: %2%")
                    .arg(sliceID)
                    .arg((y * 100) / ySize)
                );
            for (int x = 0; x < xSize; x++)
            {
                mat.at<float>(y, x) = data->GetRGBFloat(x, y, sliceID).redF();
            }
        }
        break;
    case MLFeature::Channel::Green:
        for (int y = 0; y < ySize; y++)
        {
            if (y % 250 == 0)
                MLProgress::setDetailText(
                    QString("Calculating green intensity feature for slice %1: %2%")
                    .arg(sliceID)
                    .arg((y * 100) / ySize)
                );
            for (int x = 0; x < xSize; x++)
            {
                mat.at<float>(y, x) = data->GetRGBFloat(x, y, sliceID).greenF();
            }
        }
        break;
    case MLFeature::Channel::Blue:
        for (int y = 0; y < ySize; y++)
        {
            if (y % 250 == 0)
                MLProgress::setDetailText(
                    QString("Calculating blue intensity feature for slice %1: %2%")
                    .arg(sliceID)
                    .arg((y * 100) / ySize)
                );
            for (int x = 0; x < xSize; x++)
            {
                mat.at<float>(y, x) = data->GetRGBFloat(x, y, sliceID).blueF();
            }
        }
        break;
    case MLFeature::Channel::R_G:
        for (int y = 0; y < ySize; y++)
        {
            if (y % 250 == 0)
                MLProgress::setDetailText(
                    QString("Calculating red-green for slice %1: %2%")
                    .arg(sliceID)
                    .arg((y * 100) / ySize)
                );
            for (int x = 0; x < xSize; x++)
            {
                QColor c = data->GetRGBFloat(x, y, sliceID);
                mat.at<float>(y, x) = c.redF() - c.greenF();
            }
        }
        break;
    case MLFeature::Channel::G_B:
        for (int y = 0; y < ySize; y++)
        {
            if (y % 250 == 0)
                MLProgress::setDetailText(
                    QString("Calculating green-blue for slice %1: %2%")
                    .arg(sliceID)
                    .arg((y * 100) / ySize)
                );
            for (int x = 0; x < xSize; x++)
            {
                QColor c = data->GetRGBFloat(x, y, sliceID);
                mat.at<float>(y, x) = c.greenF() - c.blueF();
            }
        }
        break;
    }


}


QString MLFeatureIntensity::GetPrettyName()
{
    return "intensity";
}

QString MLFeatureIntensity::GetPrettyArgs()
{
    return "";
}

QString MLFeatureIntensity::GetPretty3D()
{
    return "";
}


QString MLFeatureIntensity::Get3DForFile()
{
    return "";
}

QString MLFeatureIntensity::GetTypeCodeForFile()
{
    return "int";
}

QString MLFeatureIntensity::GetArgsForFile()
{
    return "";
}

QList<MLFeature *> MLFeatureIntensity::GetDependencies()
{
    return QList<MLFeature *>();  //no dependecies
}


int MLFeatureIntensity::GetDependencyDepth()
{
    return 0; //intensity never has dependencies
}


QString MLFeatureIntensity::GetArg1SetupString(int)
{
    return "";
}

QString MLFeatureIntensity::GetArg2SetupString(int)
{
    return "";
}


int MLFeatureIntensity::GetMinMaxForArgs(int, bool)
{
    return 0;
}
