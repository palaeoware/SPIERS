/**
 * @file
 * Source: Histogram View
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

#include "gui/views/histogramview.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/projectmanager.h"

#include <QDebug>
#include <QResizeEvent>

/**
 * @brief HistogramView::HistogramView
 */
HistogramView::HistogramView()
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
 * @brief HistogramView::resizeEvent
 * @param event
 */
void HistogramView::resizeEvent ( QResizeEvent *event )
{
    Q_UNUSED(event);

    fitInView(QRectF(0, 0, 256, 256), Qt::IgnoreAspectRatio);
}

/**
 * @brief HistogramView::Refresh
 */
void HistogramView::Refresh()
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();

    if (!guiState().active()) return;
    int bins[256];

    for (int i = 0; i < 256; i++)
        bins[i] = 0;

    const ProjectGeometry geometry = requireProject()->geometry();

    if (requireProject()->currentSegment() >= greyArrays.count() || !greyArrays[requireProject()->currentSegment()] || greyArrays[requireProject()->currentSegment()]->isNull())
    {
        return;
    }

    uchar *data;
    data = greyArrays[requireProject()->currentSegment()]->bits();
    int max = geometry.fwidth * geometry.fheight;

    if (requireProject()->panelSettings().histogramSelectedOnly)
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
