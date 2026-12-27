/**
 * @file
 * Source: The markers on the nodes of the selected curve in the slice view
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

#include "gui/views/curvemarkers.h"
#include "app/guistate.h"
#include "project/curve.h"
#include "project/projectmanager.h"

#include <QBrush>
#include <QColor>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QPen>

namespace {

constexpr double MARKER_BASE_SIZE = 10.0; /// On-screen size of an ordinary curve node marker, in pixels before zoom scaling
constexpr double AUTOMATED_MARKER_BASE_SIZE = 13.0; /// On-screen size of an automated curve node marker, in pixels before zoom scaling
constexpr double MARKER_PEN_WIDTH = 3.0; /// Pen width used to draw ordinary curve node markers
constexpr double AUTOMATED_MARKER_PEN_WIDTH = 2.0; /// Pen width used to draw automated curve node markers
constexpr double MARKER_OUTLINE_EXTRA_WIDTH = 4.0; /// Added to the marker pen width to form the outline
constexpr double MARKER_OUTLINE_Z = 1.9; /// Outlines sit just below the markers they outline
constexpr double MARKER_Z = 2.0; /// Z value used by all curve node markers

/**
 *
 * Builds the black outline pen used behind a curve node marker. Markers are
 * drawn with thin cosmetic pens in green or blue, which can be very hard to
 * make out against light or busy datasets. Each marker is therefore drawn
 * twice - once in black at a greater pen width, and once in its own colour on
 * top - leaving a black margin visible around the marker.
 *
 **/
QPen markerOutlinePen(const QPen &markerPen)
{
    QPen outlinePen(QBrush(QColor(0, 0, 0)), markerPen.widthF() + MARKER_OUTLINE_EXTRA_WIDTH);
    outlinePen.setCosmetic(true);
    return outlinePen;
}

/**
 *
 * Adds an outlined ellipse marker to the scene and to the marker list.
 *
 **/
void addMarkerEllipse(QGraphicsScene *scene, double x, double y, double width, double height, const QPen &markerPen, const QBrush &fillBrush = QBrush(Qt::NoBrush))
{
    QGraphicsEllipseItem *outline = new QGraphicsEllipseItem(x, y, width, height);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsEllipseItem *marker = new QGraphicsEllipseItem(x, y, width, height);
    marker->setPen(markerPen);
    marker->setBrush(fillBrush);
    marker->setZValue(MARKER_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

/**
 *
 * Adds an outlined rectangle marker to the scene and to the marker list.
 *
 **/
void addMarkerRect(QGraphicsScene *scene, double x, double y, double width, double height, const QPen &markerPen)
{
    QGraphicsRectItem *outline = new QGraphicsRectItem(x, y, width, height);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsRectItem *marker = new QGraphicsRectItem(x, y, width, height);
    marker->setPen(markerPen);
    marker->setZValue(MARKER_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

/**
 *
 * Adds an outlined line marker to the scene and to the marker list. Used for
 * the arms of cross-style node markers.
 *
 **/
void addMarkerLine(QGraphicsScene *scene, double x1, double y1, double x2, double y2, const QPen &markerPen)
{
    QGraphicsLineItem *outline = new QGraphicsLineItem(x1, y1, x2, y2);
    outline->setPen(markerOutlinePen(markerPen));
    outline->setZValue(MARKER_OUTLINE_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(outline));
    scene->addItem(outline);

    QGraphicsLineItem *marker = new QGraphicsLineItem(x1, y1, x2, y2);
    marker->setPen(markerPen);
    marker->setZValue(MARKER_Z);
    guiState().curveMarkers().append(static_cast<QGraphicsItem *>(marker));
    scene->addItem(marker);
}

}

void DrawCurveMarkers(QGraphicsScene *scene)
{
    const ProjectDisplaySettings display = requireProject()->displaySettings();
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    if (guiState().curveMarkers().count() > 0)
        foreach (QGraphicsItem *item, guiState().curveMarkers())
        {
            scene->removeItem(item);
            delete item;
        }
    guiState().curveMarkers().clear();

    //redraw all the markers if mode is appropriate
    if (requireProject()->currentMode() != EditMode::Curve) return; //only draw in curve mode
    if (requireProject()->selectedCurve() < 0) return; //need a selected curve


    double size = MARKER_BASE_SIZE / (display.zoom);
    double size2 = size / 2.0;

    PointList *p = curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity];
    QPen mypen = QPen(QBrush(QColor(0, 255, 0)), MARKER_PEN_WIDTH);
    mypen.setCosmetic(true);
    QPen redpen = QPen(QBrush(QColor(0, 100, 255)), MARKER_PEN_WIDTH);
    redpen.setCosmetic(true);

    Curve *selectedCurve = curves[requireProject()->selectedCurve()];
    const int storedSlice = requireProject()->currentFile() * slices.zsparsity;
    if (selectedCurve->AutomaticallyInterpolated
            && storedSlice >= selectedCurve->AutomaticStartSlice
            && storedSlice <= selectedCurve->AutomaticEndSlice
            && p->Fixed.size() == p->Count)
    {
        const double automatedSize = AUTOMATED_MARKER_BASE_SIZE / (display.zoom);
        const double automatedHalf = automatedSize / 2.0;
        const double calculatedSize = automatedSize * 0.58;
        const double calculatedHalf = calculatedSize / 2.0;
        QPen calculatedPen(
            QBrush(QColor(190, 190, 190)),
            AUTOMATED_MARKER_PEN_WIDTH);
        calculatedPen.setCosmetic(true);

        for (int i = 0; i < p->Count; i++)
        {
            const bool fixed = p->Fixed.at(i) != 0;
            const QColor fixedColour =
                i >= p->Count - 2
                ? QColor(0, 100, 255)
                : QColor(0, 255, 0);
            QPen fixedPen(QBrush(fixedColour), AUTOMATED_MARKER_PEN_WIDTH);
            fixedPen.setCosmetic(true);
            const double markerSize =
                fixed ? automatedSize : calculatedSize;
            const double markerHalf =
                fixed ? automatedHalf : calculatedHalf;

            if (requireProject()->editingOptions().curveMarkersAsCrosses)
            {
                const QPen markerPen = fixed ? fixedPen : calculatedPen;
                addMarkerLine(
                    scene,
                    p->X[i] * geometry.colMonoScale - markerHalf,
                    p->Y[i] * geometry.colMonoScale,
                    p->X[i] * geometry.colMonoScale + markerHalf,
                    p->Y[i] * geometry.colMonoScale,
                    markerPen);
                addMarkerLine(
                    scene,
                    p->X[i] * geometry.colMonoScale,
                    p->Y[i] * geometry.colMonoScale - markerHalf,
                    p->X[i] * geometry.colMonoScale,
                    p->Y[i] * geometry.colMonoScale + markerHalf,
                    markerPen);
            }
            else
            {
                addMarkerEllipse(
                    scene,
                    p->X[i] * geometry.colMonoScale - markerHalf,
                    p->Y[i] * geometry.colMonoScale - markerHalf,
                    markerSize,
                    markerSize,
                    fixed ? fixedPen : calculatedPen,
                    fixed ? QBrush(fixedColour) : QBrush(Qt::NoBrush));
            }
        }
        return;
    }


    //First job - delete all existing markers
    if (guiState().curveMarkers().count() > 0)
        foreach (QGraphicsItem *item, guiState().curveMarkers())
        {
            scene->removeItem(item);
            delete item;
        }
    guiState().curveMarkers().clear();

    //OK, plan is - cycle through all the markers
    for (int i = 0; i < p->Count; i++)
    {
        if (requireProject()->editingOptions().curveMarkersAsCrosses)
        {
            if (i == 0)
            {
                //first - green box AND cross
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, mypen);
            }
            else if (i == p->Count - 1)
            {
                //last - red box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, redpen);
            }
            //always do a cross
            const QPen crosspen = (i >= p->Count - 2) ? redpen : mypen;
            addMarkerLine(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale, (p->X[i])*geometry.colMonoScale + size2, (p->Y[i])*geometry.colMonoScale, crosspen);
            addMarkerLine(scene, (p->X[i])*geometry.colMonoScale, (p->Y[i])*geometry.colMonoScale - size2, (p->X[i])*geometry.colMonoScale, (p->Y[i])*geometry.colMonoScale + size2, crosspen);
        }
        else     //plain circle markers
        {
            if (i == 0)
            {
                //first - green box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, mypen);
            }
            else if (i == p->Count - 1)
            {
                //last - red box
                addMarkerRect(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, redpen);
            }
            else
            {
                //otherwise - plain old marker
                addMarkerEllipse(scene, (p->X[i])*geometry.colMonoScale - size2, (p->Y[i])*geometry.colMonoScale - size2, size, size, (i == p->Count - 2) ? redpen : mypen);
            }
        }
    }

}
