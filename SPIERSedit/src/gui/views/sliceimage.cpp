/**
 * @file
 * Source: The slice image in the main view: making its scene, showing the current slice and saving it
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

#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/curvemarkers.h"
#include "gui/views/histogramview.h"
#include "gui/views/slicescene.h"
#include "processing/display.h"
#include "project/projectmanager.h"

#include <QGraphicsPixmapItem>
#include <QGraphicsView>
#include <QImage>
#include <QTransform>

void saveMainImage(QString fname)
{
    guiState().mainImage()->pixmap().save(fname);
}

void clearImages()
{
    //called to reset on a reload
    delete guiState().mainImage();
    delete guiState().scene();
}

void initImage(QGraphicsView *gv)
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    //Set up all display objects after a load


    QGraphicsPixmapItem *mainImage = new QGraphicsPixmapItem(slices.files.at(0));
    guiState().setMainImage(mainImage);
    guiState().setScene(new SliceScene);

    resetGreyArrays(*project);

    // The source image size (the main image's pixmap) is stored by the caller,
    // MainWindow::start(), together with the working size in one step.

    mainImage->setCursor(Qt::BlankCursor);
    mainImage->setZValue(0);
    guiState().scene()->addItem(mainImage);

    gv->setScene(guiState().scene());
    gv->show();

}

void showImage(QGraphicsView *gv)
{
    const ProjectPtr project = requireProject();
    const ProjectGeometry geometry = project->geometry();
    QTransform identity; //will default to this
    if (guiState().active() == false) return;
    QImage myimage(geometry.cwidth, geometry.cheight, QImage::Format_RGB32);


    alterImage(*project, &myimage); //Preprocess original image (contrast, transparency), add new one
    guiState().mainImage()->setPixmap(QPixmap::fromImage(myimage));

    gv->setSceneRect(myimage.rect()); //keep scene size to this image - in case of curve markers for instance dragging it out
    const double zoom = project->displaySettings().zoom;
    if (guiState().viewZoom() != zoom)
    {
        gv->setTransform(identity);
        gv->scale(zoom, zoom);
        guiState().setViewZoom(zoom);
    }


    guiState().histogram()->refresh();

    //Do curve markers

    drawCurveMarkers(gv->scene());

    MainWindow *mw = static_cast<MainWindow *>(gv->parent()->parent());
    if (geometry.greyImage)
    {
        mw->generationPanel->linearRedSpinBox->setVisible(false);
        mw->generationPanel->linearGreenSpinBox->setVisible(false);
        mw->generationPanel->linearBlueSpinBox->setVisible(false);
    }
    else
    {
        mw->generationPanel->linearRedSpinBox->setVisible(true);
        mw->generationPanel->linearGreenSpinBox->setVisible(true);
        mw->generationPanel->linearBlueSpinBox->setVisible(true);
    }

}
