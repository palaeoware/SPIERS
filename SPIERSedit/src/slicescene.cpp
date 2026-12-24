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

#include "slicescene.h"
#include "guistate.h"
#include "globals.h"
#include "mainwindow.h"
#include "paintbrush.h"
#include "display.h"
#include "curves.h"
#include "progressdialog.h"
#include "info.h"
#include "fileio.h"

#include <QCheckBox>
#include <QGraphicsView>
#include <QLocale>
#include <QMessageBox>
#include <QPointF>
#include <QPushButton>



SliceScene::SliceScene() : QGraphicsScene()
{
    button = StrokeButton::None;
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

void SliceScene::DoMouse(int x, int y, StrokeButton PressedButton)
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const ProjectGeometry geometry = requireProject()->geometry();

    if (PressedButton != StrokeButton::None) mouse_down = true;

    //if I'm in LCE mode and don't have a sample - grab one
    //MIGHT have swapped into this mode mid mouse-action - so not always on mousedown
    if (!got_LCE_sample && g_mainWindow->tabWidget->currentIndex() == 3 && requireProject()->currentMode() == EditMode::Recalc && mouse_down)
    {
        //ensure correct size
        if (LCE_sample.size() != geometry.fwidth4 * geometry.fheight) LCE_sample.resize(geometry.fwidth4 * geometry.fheight);

        // get data from the grey array
        memcpy(LCE_sample.data(), greyArrays[requireProject()->currentSegment()]->bits(), geometry.fwidth4 * geometry.fheight);
        //get the per pixel locks - need to load current masks and locks file first
        LoadMasks(requireProject()->currentFile());
        LoadLocks(requireProject()->currentFile());

        got_LCE_sample = true;
    }

    if (requireProject()->currentMode() == EditMode::Recalc && guiState().active()) //recalc
        gen_locks = DoMaskLocking();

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
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
        }
    }
    else
    {
        //Not a move - maybe a click though?

        if (button == PressedButton) return; //nothing new

        if (PressedButton == StrokeButton::None && button != StrokeButton::None)
        {
            MouseUp();    //no button
            return;
        }
        //catch new button presses
        if (PressedButton == StrokeButton::Left && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Left;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (PressedButton == StrokeButton::Right && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Right;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        if (PressedButton == StrokeButton::Middle && button == StrokeButton::None)
        {
            m_dragMoves = 0;
            button = StrokeButton::Middle;
            m_panLastX = guiState().lastMouseX();
            m_panLastY = guiState().lastMouseY();

            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }

        //catch button swaps
        if (PressedButton == StrokeButton::Left  && button == StrokeButton::Right)
        {
            MouseUp();
            button = StrokeButton::Left;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
        if (PressedButton == StrokeButton::Right  && button == StrokeButton::Left)
        {
            MouseUp();
            button = StrokeButton::Right;
            DoAction(guiState().lastMouseX(), guiState().lastMouseY());
            return;
        }
    }
}

void SliceScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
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


void SliceScene::DoAction(int x, int y)
//Brushing action required - work it out, call appropriate brush
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    if (requireProject()->brushSettings().threeD && requireProject()->currentMode() != EditMode::Curve) //curve manipulation not applicable to 3D brush
    {
        // The drag paints the current slice; the release applies the path to the other slices (MouseUp)
        if (!m_threeDStroke.active())
        {
            //ML recalc only predicts for the current slice, so would write wrong data to other slices
            if (requireProject()->currentMode() == EditMode::Recalc && g_mainWindow->tabWidget->currentIndex() == 1)
            {
                Message("The 3D recalc brush is not currently supported for ML generation - use the 2D brush.");
                MouseUp();
                return;
            }
            g_mainWindow->MakeUndo(QString()); //edits made before the stroke are their own step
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
        switch (requireProject()->currentMode())
        {
        case EditMode::Brighten:
            if (button == StrokeButton::Left) guiState().brush().brighten(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), requireProject()->brushSettings().brightenUp);
            else guiState().brush().brighten(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), 0 - requireProject()->brushSettings().brightenDown);
            break;
        case EditMode::Mask:
            if (maskFloodFillStroke)
            {
                if (m_dragMoves == 0)
                {
                    g_mainWindow->ApplyMaskFloodFill(
                        guiState().lastMouseX(),
                        guiState().lastMouseY(),
                        button == StrokeButton::Left ? requireProject()->selectedMask() : requireProject()->selectedRightMask());
                }
            }
            else if (button == StrokeButton::Left)
            {
                guiState().brush().mask(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->selectedMask());
            }
            else
            {
                guiState().brush().mask(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->selectedRightMask());
            }
            break;
        case EditMode::Curve:
            if (button == StrokeButton::Left)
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
                        g_mainWindow->MakeUndo(); //edits not yet stored are a step of their own: the drag is the next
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
        case EditMode::Lock:
            if (button == StrokeButton::Left) guiState().brush().lock(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else guiState().brush().lock(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case EditMode::Segment:
            if (button == StrokeButton::Left) guiState().brush().segment(guiState().lastMouseX(), guiState().lastMouseY(), 255);
            else guiState().brush().segment(guiState().lastMouseX(), guiState().lastMouseY(),  0);
            break;
        case EditMode::Recalc:
            if (g_mainWindow->tabWidget->currentIndex() != 3 || requireProject()->generationSettings().rangeSelectedOnly)
                guiState().brush().recalc(guiState().lastMouseX(), guiState().lastMouseY(), requireProject()->currentSegment(), &LCE_sample, &gen_locks);
            else
                //all segs
                for (int i = 0; i < segmentCount; i++) if (segments[i]->Activated) guiState().brush().recalc(guiState().lastMouseX(), guiState().lastMouseY(), i, &LCE_sample, &gen_locks);
            break;
        }

        guiState().setRedrawNeeded(true);
    }
}


void SliceScene::mousePressEvent(QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;

    x = (int)position.x();
    y = (int)position.y();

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
        requireProject()->currentMode() == EditMode::Mask
        && (event->modifiers().testFlag(Qt::ControlModifier)
            || g_mainWindow->MaskFloodFillForAllClicks());

    DoMouse(x, y, but);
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
    const qint64 estimate = ThreeDStroke::estimateUndoBytes(path);
    if (estimate <= guiState().threeDUndoAskBytes()) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Keep) return true;
    if (guiState().threeDUndoChoice() == GuiState::ThreeDUndoChoice::Discard) return false;

    QMessageBox box(QMessageBox::Question, QStringLiteral("3D Brush Undo"),
                    QStringLiteral("Making this 3D stroke undoable may need up to %1 of memory (it reaches %2 other slices).\n\n"
                                   "Keep undo: the stroke can be undone. Older undo steps are dropped while the undo memory limit is exceeded.\n\n"
                                   "No undo: nothing is stored. The stroke cannot be undone, Escape stops it without removing what is done, "
                                   "and the undo history is cleared.")
                    .arg(QLocale().formattedDataSize(estimate)).arg(ThreeDStroke::otherSlicesReached()),
                    QMessageBox::NoButton, g_mainWindow);
    QPushButton *keepButton = box.addButton(QStringLiteral("Keep undo"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("No undo"), QMessageBox::RejectRole);
    box.setDefaultButton(keepButton);
    box.setEscapeButton(keepButton); //Escape or closing the box must not throw the undo history away
    box.setCheckBox(new QCheckBox(QStringLiteral("Don't ask again this session")));
    box.exec();
    const bool keep = box.clickedButton() == keepButton;
    if (box.checkBox()->isChecked())
    {
        guiState().setThreeDUndoChoice(keep ? GuiState::ThreeDUndoChoice::Keep : GuiState::ThreeDUndoChoice::Discard);
    }
    return keep;
}

void SliceScene::finishThreeDStroke()
{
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
        applied = dialog.Apply3DStroke(path, strokeButton, &currentSliceBefore, &otherSlices, keepUndo);
    }
    if (!keepUndo)
    {
        g_mainWindow->ClearUndoHistory(); //nothing recorded: undoing past the stroke would restore only this slice
    }
    else if (applied)
    {
        g_mainWindow->MakeThreeDStrokeUndo(otherSlices); //the whole stroke is one undo step
    }
    else
    {
        // Cancelled: the slices are as they were, so there is nothing new to store
        requireProject()->setMasksUndoDirty(false);
        requireProject()->setLocksUndoDirty(false);
        for (Segment *segment : requireProject()->segments()) segment->UndoDirty = false;
    }
    guiState().setThreeDStrokeActive(false);
    guiState().setRedrawNeeded(true);
}

void SliceScene::MouseUp()
//Handle mouse release - mainly resetting of dirty array
{
    PixelBuffersLocker pixelsLocker;
    finishThreeDStroke();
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
        g_mainWindow->RefreshCurves();
        ShowImage(g_mainWindow->graphicsView);
    }
    automaticCurveDrag = false;
    automaticCurveDragCurve = -1;
    automaticCurveDragNode = -1;
    automaticCurveDragWholeCurve = false;
    CurrentClosestNode = -1;
    button = StrokeButton::None;
    mouse_down = false;
    requireProject()->setMouseStrokeActive(false);
    got_LCE_sample = false;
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

    x = (int)position.x();
    y = (int)position.y();
    MouseUp();

}
