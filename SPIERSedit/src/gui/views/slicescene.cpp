/**
 * @file
 * Source: Slice Scene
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

#include "project/curve.h"
#include "gui/mainwindow/commandstep.h"
#include "project/segment.h"
#include "gui/views/slicescene.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/paintbrush.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "processing/curves.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/mainwindow/info.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "undo/undo.h"

#include <QCheckBox>
#include <QGraphicsView>
#include <QLocale>
#include <QMessageBox>
#include <QPointF>
#include <QPushButton>



SliceScene::SliceScene() : QGraphicsScene()
{
    button = StrokeButton::None;
    mouseDown = false;
    gotLceSample = false;
    mousetimer.start();
    setBackgroundBrush(QColor(35, 35, 35));
    currentClosestNode = -1;
    automaticCurveDrag = false;
    automaticCurveDragCurve = -1;
    automaticCurveDragNode = -1;
    automaticCurveDragWholeCurve = false;
    maskFloodFillStroke = false;
}

void SliceScene::doMouse(int x, int y, StrokeButton pressedButton)
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    QList<QImage *> &greyArrays = project->greyArrays();
    const ProjectGeometry geometry = project->geometry();

    if (pressedButton != StrokeButton::None) mouseDown = true;

    //if I'm in LCE mode and don't have a sample - grab one
    //MIGHT have swapped into this mode mid mouse-action - so not always on mousedown
    if (!gotLceSample && g_mainWindow->generationPanel->method() == GenerationMethod::LCE && project->currentMode() == EditMode::Recalc && mouseDown)
    {
        //ensure correct size
        if (lceSample.size() != geometry.fwidth4 * geometry.fheight) lceSample.resize(geometry.fwidth4 * geometry.fheight);

        // get data from the grey array
        memcpy(lceSample.data(), greyArrays[project->currentSegment()]->bits(), geometry.fwidth4 * geometry.fheight);
        //get the per pixel locks - need to load current masks and locks file first
        loadMasks(*project, project->currentFile());
        loadLocks(*project, project->currentFile());

        gotLceSample = true;
    }

    if (project->currentMode() == EditMode::Recalc && guiState().active()) //recalc
        genLocks = doMaskLocking(*project);

    if (x != guiState().lastMouseX() || y != guiState().lastMouseY()) // an actual move
    {

        guiState().setLastMouseX(x);
        guiState().setLastMouseY(y);

        if (g_mainWindow && g_mainWindow->previewWidget3D->isShowingPositionIndicator())
            g_mainWindow->previewWidget3D->update();

        guiState().setMouseMoved(true);
        if (button != StrokeButton::None)
        {
            m_dragMoves++;
            doAction(guiState().lastMouseX(), guiState().lastMouseY());
        }
    }
    else
    {
        //Not a move - maybe a click though?

        if (button == pressedButton) return; //nothing new

        if (pressedButton == StrokeButton::None && button != StrokeButton::None)
        {
            mouseUp();    //no button
            return;
        }
        //catch new button presses
        if (pressedButton == StrokeButton::Left && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Left;
            doAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (pressedButton == StrokeButton::Right && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Right;
            doAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (pressedButton == StrokeButton::Middle && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Middle;
            m_panLastX = guiState().lastMouseX();
            m_panLastY = guiState().lastMouseY();

            doAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        //catch button swaps
        if (pressedButton == StrokeButton::Left  && button == StrokeButton::Right)
        {
            mouseUp();
            button = StrokeButton::Left;
            doAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
        if (pressedButton == StrokeButton::Right  && button == StrokeButton::Left)
        {
            mouseUp();
            button = StrokeButton::Right;
            doAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
    }
}

void SliceScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
//this gets string of calls if mouse button is held
{
    const ProjectPtr project = requireProject();
    QPointF position = event->scenePos();
    int x, y;

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());
    doMouse(x, y, button); //pass existing button value

    //do info stuff
    if (project->panelSettings().showInfo)
    {
        showInfoAt(x, y);
    }
}


void SliceScene::doAction(int x, int y)
//Brushing action required - work it out, call appropriate brush
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    const ProjectSlices slices = project->slices();
    const ProjectGeometry geometry = project->geometry();
    if (project->brushSettings().threeD && project->currentMode() != EditMode::Curve) //curve manipulation not applicable to 3D brush
    {
        // The drag paints the current slice; the release applies the path to the other slices (MouseUp)
        if (!m_threeDStroke.active())
        {
            //ML recalc only predicts for the current slice, so would write wrong data to other slices
            if (project->currentMode() == EditMode::Recalc && g_mainWindow->generationPanel->method() == GenerationMethod::MachineLearning)
            {
                showMessageBox("The 3D recalc brush is not currently supported for ML generation - use the 2D brush.");
                mouseUp();
                return;
            }
            g_mainWindow->makeUndo(QString()); //edits made before the stroke are their own step
            m_threeDStroke.begin(button);
            guiState().setThreeDStrokeActive(true);
        }
        if (m_threeDStroke.addPoint(x, y)) guiState().setRedrawNeeded(true);
    }
    //RJG - If middle mouse drag and viewport has scroll bars - scroll view
    else if (button == StrokeButton::Middle)
    {

        int newX = g_mainWindow->graphicsView->horizontalScrollBar()->value() - (x - m_panLastX);
        g_mainWindow->graphicsView->horizontalScrollBar()->setValue(newX);

        int newY =  g_mainWindow->graphicsView->verticalScrollBar()->value() - (y - m_panLastY);
        g_mainWindow->graphicsView->verticalScrollBar()->setValue(newY);

        m_panLastX = x;
        m_panLastY = y;
    }
    else
    {
        // Brush mode: 0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
        switch (project->currentMode())
        {
        case EditMode::Brighten:
            if (button == StrokeButton::Left) guiState().brush().brighten(guiState().lastMouseX(), guiState().lastMouseY(), project->currentSegment(), project->brushSettings().brightenUp);
            else guiState().brush().brighten(guiState().lastMouseX(), guiState().lastMouseY(), project->currentSegment(), 0 - project->brushSettings().brightenDown);
            break;
        case EditMode::Mask:
            if (maskFloodFillStroke)
            {
                if (m_dragMoves == 0)
                {
                    g_mainWindow->applyMaskFloodFill(
                        guiState().lastMouseX(),
                        guiState().lastMouseY(),
                        button == StrokeButton::Left ? project->selectedMask() : project->selectedRightMask());
                }
            }
            else if (button == StrokeButton::Left)
            {
                guiState().brush().mask(guiState().lastMouseX(), guiState().lastMouseY(), project->selectedMask());
            }
            else
            {
                guiState().brush().mask(guiState().lastMouseX(), guiState().lastMouseY(), project->selectedRightMask());
            }
            break;
        case EditMode::Curve:
            if (button == StrokeButton::Left)
            {
                if (currentClosestNode == -1) currentClosestNode = findClosestNode(*project, static_cast<double>(x), static_cast<double>(y));
                if (currentClosestNode >= 0) //selected curve must be 0 or more for this
                {
                    if (!automaticCurveDrag
                            && curves[project->selectedCurve()]
                            ->automaticallyInterpolated)
                    {
                        const int storedSlice =
                            project->currentFile() * slices.zsparsity;
                        Curve *curve = curves[project->selectedCurve()];
                        if (storedSlice
                                < curve->automaticStartSlice
                                || storedSlice
                                > curve->automaticEndSlice)
                        {
                            break;
                        }
                        g_mainWindow->makeUndo(); //edits not yet stored are a step of their own: the drag is the next
                        automaticCurveDrag = true;
                        automaticCurveDragCurve =
                            project->selectedCurve();
                        automaticCurveDragNode =
                            currentClosestNode;
                        automaticCurveDragWholeCurve =
                            project->editingOptions().curveShapeLocked;
                    }
                    project->setFileDirty(project->currentFile(), true);
                    project->setCurvesDirty(true);
                    project->setCurvesUndoDirty(true);
                    if (project->editingOptions().curveShapeLocked)
                    {
                        double offsetx = (static_cast<double>(x) / static_cast<double>(geometry.colMonoScale)) - curves[project->selectedCurve()]->splinePoints[project->currentFile() *
                            slices.zsparsity]->x[currentClosestNode];
                        double offsety = (static_cast<double>(y) / static_cast<double>(geometry.colMonoScale)) - curves[project->selectedCurve()]->splinePoints[project->currentFile() *
                            slices.zsparsity]->y[currentClosestNode];
                        for (int n = 0; n < curves[project->selectedCurve()]->splinePoints[project->currentFile() * slices.zsparsity]->count; n++)
                        {
                            curves[project->selectedCurve()]->splinePoints[project->currentFile() * slices.zsparsity]->x[n] += offsetx;
                            curves[project->selectedCurve()]->splinePoints[project->currentFile() * slices.zsparsity]->y[n] += offsety;
                        }
                    }
                    else
                    {
                        curves[project->selectedCurve()]->splinePoints[project->currentFile() * slices.zsparsity]->x[currentClosestNode] = (static_cast<double>(x) / static_cast<double>(geometry.colMonoScale));
                        curves[project->selectedCurve()]->splinePoints[project->currentFile() * slices.zsparsity]->y[currentClosestNode] = (static_cast<double>(y) / static_cast<double>(geometry.colMonoScale));
                    }
                }
            }
            break;
        case EditMode::Lock:
            if (button == StrokeButton::Left) guiState().brush().lock(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else guiState().brush().lock(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case EditMode::Segment:
            if (button == StrokeButton::Left) guiState().brush().segment(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else guiState().brush().segment(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case EditMode::Recalc:
            if (g_mainWindow->generationPanel->method() != GenerationMethod::LCE || project->generationSettings().rangeSelectedOnly)
                guiState().brush().recalc(guiState().lastMouseX(), guiState().lastMouseY(), project->currentSegment(), &lceSample, &genLocks);
            else
                //all segs
                for (int i = 0; i < segmentCount; i++) if (segments[i]->activated) guiState().brush().recalc(guiState().lastMouseX(), guiState().lastMouseY(), i, &lceSample, &genLocks);
            break;
        }

        guiState().setRedrawNeeded(true);
    }
}


void SliceScene::mousePressEvent(QGraphicsSceneMouseEvent *event )
{
    const ProjectPtr project = requireProject();
    QPointF position = event->scenePos();
    int x, y;

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());

    StrokeButton but = StrokeButton::None;
    if (event->button() == Qt::LeftButton) but = StrokeButton::Left;
    if (event->button() == Qt::RightButton) but = StrokeButton::Right;
    if (event->button() == Qt::MiddleButton) but = StrokeButton::Middle;

    // A stroke starts: the 3D preview's rebuild waits until the release
    if (ProjectPtr project = ProjectManager::current())
    {
        project->setMouseStrokeActive(true);
    }

    maskFloodFillStroke =
        project->currentMode() == EditMode::Mask
        && (event->modifiers().testFlag(Qt::ControlModifier)
            || g_mainWindow->maskFloodFillForAllClicks());

    doMouse(x, y, but);
    return;
}

/**
 *
 * Whether to record a 3D stroke for undo. Its records are usually small, but
 * a large brush dragged far on a large dataset can need gigabytes: when the
 * estimate is over GuiState::threeDUndoAskBytes() (1 GB), the user is asked
 * before anything is recorded, unless they ticked "Don't ask again" earlier
 * in the session.
 *
 **/
bool SliceScene::keepThreeDStrokeUndo(const QList<QPoint> &path)
{
    const qint64 estimate = ThreeDStrokePainter::estimateUndoBytes(path);
    if (estimate <= guiState().threeDUndoAskBytes()) return true; //before otherSlicesReached(), which resizes the brush
    return keepLargeUndo(estimate, QStringLiteral("3D Brush Undo"),
                         QStringLiteral("Making this 3D stroke undoable may need up to %1 of memory (it reaches %2 other slices).\n\n"
                                        "Keep undo: the stroke can be undone. Older undo steps are dropped while the undo memory limit is exceeded.\n\n"
                                        "No undo: nothing is stored. The stroke cannot be undone, Escape stops it without removing what is done, "
                                        "and the undo history is cleared.")
                         .arg(QLocale().formattedDataSize(estimate)).arg(ThreeDStrokePainter::otherSlicesReached()));
}

void SliceScene::finishThreeDStroke()
{
    const ProjectPtr project = requireProject();
    if (!m_threeDStroke.active()) return;
    // Ended first: the work below processes events, and a nested release must not run it again
    const QList<QPoint> path = m_threeDStroke.path();
    const StrokeButton strokeButton = m_threeDStroke.button();
    const ThreeDStrokeSlice currentSliceBefore = m_threeDStroke.currentSliceBefore();
    m_threeDStroke.end();
    const bool keepUndo = keepThreeDStrokeUndo(path);
    QList<ThreeDStrokeSlice> otherSlices;
    bool applied = false;
    {
        ProgressDialog dialog;
        applied = ThreeDStrokePainter::replay(dialog, path, strokeButton, &currentSliceBefore, &otherSlices, keepUndo);
    }
    if (!keepUndo)
    {
        g_mainWindow->clearUndoHistory(); //nothing recorded: undoing past the stroke would restore only this slice
    }
    else if (applied)
    {
        g_mainWindow->makeThreeDStrokeUndo(otherSlices); //the whole stroke is one undo step
    }
    else
    {
        // Cancelled: the slices are as they were, so there is nothing new to store
        project->setMasksUndoDirty(false);
        project->setLocksUndoDirty(false);
        for (Segment *segment : project->segments()) segment->undoDirty = false;
    }
    guiState().setThreeDStrokeActive(false);
    guiState().setRedrawNeeded(true);
}

void SliceScene::mouseUp()
//Handle mouse release - mainly resetting of dirty array
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    finishThreeDStroke();
    QByteArray &dirtyBuffer = project->dirtyPixels();
    const ProjectGeometry geometry = project->geometry();
    int n;
    if (automaticCurveDrag)
    {
        if (!fixAndInterpolateCurveNode(*project,
                                        automaticCurveDragCurve,
                                        project->currentFile(),
                                        automaticCurveDragNode,
                                        automaticCurveDragWholeCurve))
        {
            showMessageBox(
                "Automatic curve interpolation failed because "
                "the curve data is inconsistent.");
        }
        g_mainWindow->curvesPanel->refresh();
        showImage(g_mainWindow->graphicsView);
    }
    automaticCurveDrag = false;
    automaticCurveDragCurve = -1;
    automaticCurveDragNode = -1;
    automaticCurveDragWholeCurve = false;
    currentClosestNode = -1;
    button = StrokeButton::None;
    mouseDown = false;
    project->setMouseStrokeActive(false);
    gotLceSample = false;
    maskFloodFillStroke = false;
    for (n = 0; n < geometry.fwidth * geometry.fheight; n++) dirtyBuffer[n] = 0;
    return;
}

void SliceScene::mouseReleaseEvent ( QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;
    Q_UNUSED(x);
    Q_UNUSED(y);

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());
    mouseUp();

}
