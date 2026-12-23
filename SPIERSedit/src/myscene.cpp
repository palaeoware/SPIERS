/**
 * @file
 * Source: MyScene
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

#include "myscene.h"
#include "guistate.h"
#include "globals.h"
#include "mainwindow.h"
#include "brush.h"
#include "display.h"
#include "curves.h"
#include "copyingimpl.h"
#include "info.h"
#include "fileio.h"
#include <QPointF>
#include <QGraphicsView>

myscene *scene;
int Counter2;
int dx, dy;
QPointF mouseDownViewCenter;


myscene::myscene() : QGraphicsScene()
{
    button = 0;
    mouse_down = false;
    got_LCE_sample = false;
    mousetimer.start();
    setBackgroundBrush(QColor(35, 35, 35));
    CurrentClosestNode = -1;
    automaticCurveDrag = false;
    automaticCurveDragCurve = -1;
    automaticCurveDragNode = -1;
    automaticCurveDragWholeCurve = false;
    maskFloodFillStroke = false;
}

void myscene::DoMouse(int x, int y, int PressedButton)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const ProjectGeometry geometry = requireProject()->geometry();

    if (PressedButton != 0) mouse_down = true;

    //if I'm in LCE mode and don't have a sample - grab one
    //MIGHT have swapped into this mode mid mouse-action - so not always on mousedown
    if (!got_LCE_sample && tabwidget->currentIndex() == 3 && requireProject()->currentMode() == 5 && mouse_down)
    {
        //ensure correct size
        if (LCE_sample.size() != geometry.fwidth4 * geometry.fheight) LCE_sample.resize(geometry.fwidth4 * geometry.fheight);

        // get data from GA array
        memcpy(LCE_sample.data(), greyArrays[requireProject()->currentSegment()]->bits(), geometry.fwidth4 * geometry.fheight);
        //get the per pixel locks - need to load current masks and locks file first
        LoadMasks(requireProject()->currentFile());
        LoadLocks(requireProject()->currentFile());

        got_LCE_sample = true;
    }

    if (requireProject()->currentMode() == 5 && guiState().active()) //recalc
        gen_locks = DoMaskLocking();

    if (x != guiState().lastMouseX() || y != guiState().lastMouseY()) // an actual move
    {

        guiState().setLastMouseX(x);
        guiState().setLastMouseY(y);

        if (AppMainWindow && AppMainWindow->previewWidget3D->isShowingPositionIndicator())
            AppMainWindow->previewWidget3D->update();

        guiState().setMouseMoved(true);
        if (button > 0)
        {
            Counter2++;    //else ChangeFlag=true;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
        }
    }
    else
    {
        //Not a move - maybe a click though?

        if (button == PressedButton) return; //nothing new

        if (PressedButton == 0 && button != 0)
        {
            MouseUp();    //no button
            return;
        }
        //catch new button presses
        if (PressedButton == 1 && button == 0)
        {
            Counter2 = 0;
            button = 1;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (PressedButton == 2 && button == 0)
        {
            Counter2 = 0;
            button = 2;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (PressedButton == 3 && button == 0)
        {
            Counter2 = 0;
            button = 3;
            dx = guiState().lastMouseX();
            dy = guiState().lastMouseY();

            //mouseDownViewCenter = mainwin->graphicsView->mapFromScene(mainwin->graphicsView->viewport()->rect().center());
            //qDebug() << mouseDownViewCenter << mainwin->graphicsView->viewport()->rect().center();

            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        //catch button swaps
        if (PressedButton == 1  && button == 2)
        {
            MouseUp();
            button = 1;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
        if (PressedButton == 2  && button == 1)
        {
            MouseUp();
            button = 2;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
    }
}

void myscene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
//this gets string of calls if mouse button is held
{
    QPointF position = event->scenePos();
    int x, y;

    x = (int)position.x();
    y = (int)position.y();
    DoMouse(x, y, button); //pass existing button value

    //do info stuff
    if (requireProject()->panelSettings().showInfo)
    {
        ShowInfo(x, y);
    }
}


void myscene::DoAction(int x, int y)
//Brushing action required - work it out, call appropriate brush
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    if (requireProject()->brushSettings().threeD && requireProject()->currentMode() != 2) //curve manipulation not applicable to 3D brush
    {
        CopyingImpl cop;
        cop.Apply3DBrush(button);
        guiState().setRedrawNeeded(true);
        MouseUp();
    }
    //RJG - If middle mouse drag and viewport has scroll bars - scroll view
    else if (button == 3)
    {

        int newX = mainwin->graphicsView->horizontalScrollBar()->value() - (x - dx);
        mainwin->graphicsView->horizontalScrollBar()->setValue(newX);

        int newY =  mainwin->graphicsView->verticalScrollBar()->value() - (y - dy);
        mainwin->graphicsView->verticalScrollBar()->setValue(newY);

        dx = x;
        dy = y;
    }
    else
    {
        //CurrentMode; //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
        switch (requireProject()->currentMode())
        {
        case 0: //brighten
            if (button == 1) Brush.brighten(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), requireProject()->brushSettings().brightenUp);
            else Brush.brighten(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), 0 - requireProject()->brushSettings().brightenDown);
            break;
        case 1: //masks
            if (maskFloodFillStroke)
            {
                if (Counter2 == 0)
                {
                    mainwin->ApplyMaskFloodFill(
                        guiState().lastMouseX(),
                        guiState().lastMouseY(),
                        button == 1 ? requireProject()->selectedMask() : requireProject()->selectedRightMask());
                }
            }
            else if (button == 1)
            {
                Brush.mask(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->selectedMask());
            }
            else
            {
                Brush.mask(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->selectedRightMask());
            }
            break;
        case 2:
            if (button == 1)
            {
                if (CurrentClosestNode == -1) CurrentClosestNode = FindClosestNode((double)x, (double)y);
                if (CurrentClosestNode >= 0) //selected curve must be 0 or more for this
                {
                    if (!automaticCurveDrag
                            && curves[requireProject()->selectedCurve()]
                            ->AutomaticallyInterpolated)
                    {
                        const int storedSlice =
                            requireProject()->currentFile() * slices.zsparsity;
                        Curve *curve = curves[requireProject()->selectedCurve()];
                        if (storedSlice
                                < curve->AutomaticStartSlice
                                || storedSlice
                                > curve->AutomaticEndSlice)
                        {
                            break;
                        }
                        mainwin->MakeUndo(
                            "automatic curve node edit");
                        automaticCurveDrag = true;
                        automaticCurveDragCurve =
                            requireProject()->selectedCurve();
                        automaticCurveDragNode =
                            CurrentClosestNode;
                        automaticCurveDragWholeCurve =
                            requireProject()->editingOptions().curveShapeLocked;
                    }
                    requireProject()->setFileDirty(requireProject()->currentFile(), true);
                    requireProject()->setCurvesDirty(true);
                    requireProject()->setCurvesUndoDirty(true);
                    if (requireProject()->editingOptions().curveShapeLocked)
                    {
                        double offsetx = ((double)x / static_cast<double>(geometry.colMonoScale)) - curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X[CurrentClosestNode];
                        double offsety = ((double)y / static_cast<double>(geometry.colMonoScale)) - curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y[CurrentClosestNode];
                        for (int n = 0; n < curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count; n++)
                        {
                            curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X[n] += offsetx;
                            curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y[n] += offsety;
                        }
                    }
                    else
                    {
                        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X[CurrentClosestNode] = ((double)x / static_cast<double>(geometry.colMonoScale));
                        curves[requireProject()->selectedCurve()]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y[CurrentClosestNode] = ((double)y / static_cast<double>(geometry.colMonoScale));
                    }
                }
            }
            break;
        case 3: //lock
            if (button == 1) Brush.lock(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else Brush.lock(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case 4:
            if (button == 1) Brush.segment(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else Brush.segment(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case 5:
            if (tabwidget->currentIndex() != 3 || requireProject()->generationSettings().rangeSelectedOnly)
                Brush.recalc(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), &LCE_sample, &gen_locks);
            else
                //all segs
                for (int i = 0; i < segmentCount; i++) if (segments[i]->Activated) Brush.recalc(guiState().lastMouseX(), guiState().lastMouseY(), i, &LCE_sample, &gen_locks);
            break;
        }

        guiState().setRedrawNeeded(true);
    }
}


void myscene::mousePressEvent(QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;

    x = (int)position.x();
    y = (int)position.y();

    int but = 0;
    if (event->button() == Qt::LeftButton) but = 1;
    if (event->button() == Qt::RightButton) but = 2;
    if (event->button() == Qt::MiddleButton) but = 3;

    // A stroke starts: the 3D preview's rebuild waits until the release
    if (ProjectPtr project = ProjectManager::current())
    {
        project->setMouseStrokeActive(true);
    }

    maskFloodFillStroke =
        requireProject()->currentMode() == 1
        && (event->modifiers().testFlag(Qt::ControlModifier)
            || mainwin->MaskFloodFillForAllClicks());

    DoMouse(x, y, but);
    return;
}

void myscene::MouseUp()
//Handle mouse release - mainly resetting of dirty array
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &dirtyBuffer = requireProject()->dirtyPixels();
    const ProjectGeometry geometry = requireProject()->geometry();
    int n;
    if (automaticCurveDrag)
    {
        if (!FixAndInterpolateCurveNode(
                    automaticCurveDragCurve,
                    requireProject()->currentFile(),
                    automaticCurveDragNode,
                    automaticCurveDragWholeCurve))
        {
            Message(
                "Automatic curve interpolation failed because "
                "the curve data is inconsistent.");
        }
        mainwin->RefreshCurves();
        ShowImage(mainwin->graphicsView);
    }
    automaticCurveDrag = false;
    automaticCurveDragCurve = -1;
    automaticCurveDragNode = -1;
    automaticCurveDragWholeCurve = false;
    CurrentClosestNode = -1;
    button = 0;
    mouse_down = false;
    requireProject()->setMouseStrokeActive(false);
    got_LCE_sample = false;
    maskFloodFillStroke = false;
    for (n = 0; n < geometry.fwidth * geometry.fheight; n++) dirtyBuffer[n] = 0;
    return;
}

void myscene::mouseReleaseEvent ( QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;
    Q_UNUSED(x);
    Q_UNUSED(y);

    x = (int)position.x();
    y = (int)position.y();
    MouseUp();

}
