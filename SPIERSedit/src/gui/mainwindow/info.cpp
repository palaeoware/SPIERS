/**
 * @file
 * Source: Info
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

#include "gui/mainwindow/info.h"
#include "app/globals.h"
#include "app/logging.h"
#include "project/mask.h"
#include "project/segment.h"
#include "project/projectmanager.h"
#include "gui/mainwindow/mainwindow.h"

#include <QLabel>

extern void showInfoAt(int x, int y)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QVector<int> &segmentMapBuffer = project->segmentMap();
    QByteArray &lockBuffer = project->locks();
    QByteArray &maskBuffer = project->masks();
    const QList<Mask *> maskSettings = project->maskSettings();
    const QList<Segment *> segments = project->segments();
    const ProjectGeometry geometry = project->geometry();

    //x and y are in HiRes
    int lx, ly;
    lx = x / geometry.colMonoScale;
    ly = y / geometry.colMonoScale;
    //first find pointer to the text label!
    QLabel *label = g_mainWindow->InfoLabel;
    QString out;
    QTextStream o(&out);

    if (lx < 0 || lx >= geometry.fwidth || ly < 0 || ly >= geometry.fheight)
    {
        o << "(--,--) [--,--]\n------ (------)\n";

    }
    else
    {
        o << "(" << x << "," << y << ") ";
        o << "[" << lx << "," << ly << "]\n";
        qCDebug(lcGui) << "Pos" << (geometry.fheight - ly - 1) * geometry.fwidth + lx << "Mask len" << maskBuffer.size();
        if (maskBuffer.isEmpty())
        {
            label->setText(QString("Masks empty!"));
            return;
        }
        qCDebug(lcGui) << "Mask" << maskBuffer[(geometry.fheight - ly - 1) * geometry.fwidth + lx];
        qCDebug(lcGui) << "MaskSettings len" << maskSettings.count();
        QString mn = maskSettings[static_cast<quint8>(maskBuffer[(geometry.fheight - ly - 1) * geometry.fwidth + lx])]->Name;
        if (mn.length() >= 15) mn = mn.left(12) + "...";
        o << mn << " (";

        int seg = segmentMapBuffer[ly * geometry.fwidth + lx];


        if (seg == -1) o << "None";
        else
        {
            QString nm = segments[seg]->Name;
            if (nm.length() >= 15) nm = nm.left(12) + "...";
            o << nm;
        }
        o << ")";
        if (lockBuffer[((geometry.fheight - ly - 1) * geometry.fwidth + lx) * 2]) o << " [Yes]\n";
        else o << "\n";
    }
    //now do general image details
    //Source - size, format
    if (geometry.greyImage) o << "Greyscale, ";
    else o << "RGB Colour, ";
    o << geometry.cwidth << "x" << geometry.cheight << "\n";
    o << "1:" << geometry.colMonoScale << ", " << geometry.fwidth << "x" << geometry.fheight;
    label->setText(out);

}
// place your code here
