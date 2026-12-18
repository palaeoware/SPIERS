/**
 * @file
 * Source: Histogram
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "histogram.h"
#include "globals.h"
#include "projectmanager.h"

#include <QDebug>
histgv *GVHist;
#include <QResizeEvent>

/**
 * @brief histgv::histgv
 */
histgv::histgv()
{
    histscene = new QGraphicsScene();

    for (int i = 0; i < 256; i++)
    {
        histscene->addItem(&(Hist_Grey[i]));
    }
    ThreshLine.setLine(128, 0, 128, 255);
    ThreshLine.setPen(QPen(Qt::magenta));
    histscene->addItem(&ThreshLine);
    setHorizontalScrollBarPolicy ( Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy ( Qt::ScrollBarAlwaysOff);
    setScene(histscene);
    Refresh();
}

/**
 * @brief histgv::resizeEvent
 * @param event
 */
void histgv::resizeEvent ( QResizeEvent *event )
{
    Q_UNUSED(event);

    fitInView(QRectF(0, 0, 256, 256), Qt::IgnoreAspectRatio);
}

/**
 * @brief histgv::Refresh
 */
void histgv::Refresh()
{
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();

    if (!Active) return;
    int bins[256];

    for (int i = 0; i < 256; i++)
        bins[i] = 0;

    // GA[CurrentSegment] is shared with the PreviewBuilderWorker thread, which
    // calls LoadGreyData() (replacing the pointer or rewriting the image data)
    // under the legacy mutex.  Hold the mutex here for the entire read so we
    // never touch a pointer that the worker is in the process of replacing.
    ProjectManager::legacyMutex().lock();
    const ProjectGeometry geometry = requireProject()->geometry();

    if (CurrentSegment >= greyArrays.count() || !greyArrays[CurrentSegment] || greyArrays[CurrentSegment]->isNull())
    {
        ProjectManager::legacyMutex().unlock();
        return;
    }

    uchar *data;
    data = greyArrays[CurrentSegment]->bits();
    int max = geometry.fwidth * geometry.fheight;

    if (MenuHistSelectedOnly)
        for (int i = 0; i < max; i++)
        {
            if (lockBuffer[i * 2]) bins[data[i]]++;
        }
    else
        for (int ix = 0; ix < geometry.fwidth; ix++)
            for (int iy = 0; iy < geometry.fheight; iy++)
            {
                bins[data[geometry.fwidth4 * iy + ix]]++;
            }

    ProjectManager::legacyMutex().unlock();


    int bmax = 0;
    for (int i = 0; i < 256; i++)
        if (bins[i] > bmax)
            bmax = bins[i];

    bmax /= 240;
    if (bmax == 0) bmax = 1;
    for (int i = 0; i < 256; i++)
    {
        Hist_Grey[i].setLine(i, 256, i, 256 - (bins[i] / bmax));
    }
}
