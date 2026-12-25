/**
 * @file
 * Source: Range Histogram Scene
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

#include "rangehistogramscene.h"
#include "guistate.h"
#include "globals.h"
#include "mainwindow.h"
#include "display.h"
#include "undo.h"

#include <QApplication>
#include <QList>
#include <QPen>
#include <QBrush>



RangeHistogramScene::RangeHistogramScene() : QGraphicsScene()
{
    button = Qt::NoButton;
    setBackgroundBrush(Qt::gray);
    selectedtop = -1;
    selectedbottom = -1;
}

int RangeHistogramScene::closesttop(int x, int *dist)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    int d = 500;
    int c = -1;
    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->Activated)
        {
            if (qAbs(segments[i]->RangeTop - x) < d)
            {
                c = i;
                d =    qAbs(segments[i]->RangeTop - x);
            }
        }
    *dist = d;
    return c;
}

int RangeHistogramScene::closestbase(int x, int *dist)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    int d = 500;
    int c = -1;
    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->Activated)
        {
            if (qAbs(segments[i]->RangeBase - x) < d)
            {
                c = i;
                d =   qAbs(segments[i]->RangeBase - x);
            }
        }
    *dist = d;
    return c;
}


int RangeHistogramScene::LimitTop(int x)
{
    const QList<Segment *> segments = requireProject()->segments();
    //returns x if in limits - is a top
    if (x > 255) x = 255;
    if (x < 0) x = 0;

    //stop it going below it's base
    if (x <= segments[selectedtop]->RangeBase) x = segments[selectedtop]->RangeBase + 1;

    //all else is allowed
    return x;
}

int RangeHistogramScene::LimitBase(int x)
{
    const QList<Segment *> segments = requireProject()->segments();
    //returns x if in limits - is a top
    if (x > 255) x = 255;
    if (x < 0) x = 0;

    //stop it going below it's base
    if (x >= segments[selectedbottom]->RangeTop) x = segments[selectedbottom]->RangeTop - 1;

    //all else is allowed
    return x;
}

void RangeHistogramScene::DoMouse(int x, int y, Qt::MouseButton PressedButton)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    int dist, dist2;
    Q_UNUSED(y);

    if (PressedButton != Qt::NoButton)
    {
        // A drag is one undo step (its moves merge)
        CommandStep undoStep(g_mainWindow, QStringLiteral("Drag segment range"), true);
        //do selection
        int o = requireProject()->currentSegment();
        //can  choose a segment by clicking in it   - may get overridden later
        if (selectedbottom == -1 && selectedtop == -1 && button == Qt::NoButton)
            for (int i = 0; i < segmentCount; i++)
                if (segments[i]->Activated)
                {
                    if (x >= segments[i]->RangeBase && x <= segments[i]->RangeTop)
                        requireProject()->setCurrentSegment(i);
                }

        button = PressedButton;
        if (selectedtop == -1 && selectedbottom == -1) //nothing selected - see if we can pick up
        {
            int i = closesttop(x, &dist);  //find closest top line, and distance to
            if (i != -1 && dist < 10) //pick up top line
            {
                selectedtop = i;
                int j = closestbase(segments[i]->RangeTop, &dist2);
                if (dist2 == 0 && button == Qt::LeftButton) //found a base at same position
                    selectedbottom = j; //only do this for left mouse button
                else  //is base closer?, but not on same - drop top
                {
                    int j = closestbase(x, &dist2);
                    if (dist2 < dist)
                    {
                        selectedbottom = j;
                        selectedtop = -1;
                    }
                }
            }
            else //maybe pick up bottom only
            {
                int j = closestbase(x, &dist);
                if (j != -1 && dist < 10)
                    selectedbottom = j;
            }
        }

        bool flag = false;
        Q_UNUSED(flag);

        //do snapping
        if (button == Qt::LeftButton) //do snapping
        {
            if (selectedtop >= 0 && selectedbottom == -1) //can snap to a baseline
            {
                //find closest base that's not of this segment and is higher
                int min = 1000;
                int t = -1;
                for (int i = 0; i < segmentCount; i++)
                    if (segments[i]->Activated)
                    {
                        if ((segments[i]->RangeBase - x) > 0 && ((segments[i]->RangeBase - x) < min))
                        {
                            t = i;
                            min = segments[i]->RangeBase - x;
                        }
                    }
                //min is now distance up to closest
                if (min < 5 && min > 0 && t != -1) x = segments[t]->RangeBase;
            }

            if (selectedbottom >= 0 && selectedtop == -1) //can snap to a topline
            {
                //find closest base that's not of this segment and is higher
                int min = 1000;
                int t = -1;
                for (int i = 0; i < segmentCount; i++)
                    if (segments[i]->Activated)
                    {
                        if ((x - segments[i]->RangeTop) > 0 && ((x - segments[i]->RangeTop) < min))
                        {
                            min = x - segments[i]->RangeTop;
                            t = i;
                        }
                    }
                //min is now distance up to closest
                if (min < 5 && min > 0 && t != -1) x = segments[t]->RangeTop;
            }
        }

        if (selectedtop >= 0)
        {
            x = LimitTop(x);
            if (selectedbottom >= 0) x = LimitBase(x);
            segments[selectedtop]->RangeTop = x;
            flag = true;
        }
        if (selectedbottom >= 0)
        {
            x = LimitBase(x);
            segments[selectedbottom]->RangeBase = x;
            flag = true;
        }

        //do selection
        if (selectedtop >= 0 && selectedbottom == -1) requireProject()->setCurrentSegment(selectedtop);
        if (selectedbottom >= 0 && selectedtop == -1) requireProject()->setCurrentSegment(selectedbottom);


        if (o != requireProject()->currentSegment()) //changed segment
        {
            g_mainWindow->RefreshOneSegmentItem(segments[requireProject()->currentSegment()]->widgetitem, requireProject()->currentSegment());
            g_mainWindow->RefreshOneSegmentItem(segments[o]->widgetitem, o);
            g_mainWindow->RefreshSegmentsBoxes();
            g_mainWindow->SetUpGenerationToolbox(requireProject()->currentSegment());
            ShowImage(g_mainWindow->graphicsView);
        }


        const int questionsShown = guiState().largeUndoQuestionsShown();
        Refresh();
        if (g_mainWindow->GenerateAuto->checkState()) g_mainWindow->GenButton();
        // A question box (large undo) took the mouse: if the button was let go meanwhile, the release never came here
        if (guiState().largeUndoQuestionsShown() != questionsShown && QApplication::mouseButtons() == Qt::NoButton) MouseUp();
    }
}

void RangeHistogramScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
//this gets string of calls if mouse button is held
{
    QPointF position = event->scenePos();
    int x, y;

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());
    DoMouse(x, y, button); //pass existing button value
}


void RangeHistogramScene::mousePressEvent(QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());

    // Only the left and right buttons act
    Qt::MouseButton but = Qt::NoButton;
    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) but = event->button();

    DoMouse(x, y, but);
    return;
}

void RangeHistogramScene::MouseUp()
//Handle mouse release - release any grabs
{
    selectedtop = -1;
    selectedbottom = -1;
    button = Qt::NoButton;
}

void RangeHistogramScene::mouseReleaseEvent ( QGraphicsSceneMouseEvent *event )
{
    QPointF position = event->scenePos();
    int x, y;
    Q_UNUSED(x);
    Q_UNUSED(y);

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());
    MouseUp();

}

void RangeHistogramScene::Refresh()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //does refresh of the scene
    if (!guiState().active()) return;
    QPen mypen(Qt::SolidLine);
    mypen.setCosmetic(true);

    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->Activated)
        {
            //draw it
            segments[i]->rectitem->setRect(segments[i]->RangeBase, 32, segments[i]->RangeTop - segments[i]->RangeBase, 192);
            mypen.setColor(QColor(255 - segments[i]->Colour[0], 255, 0));
            segments[i]->rectitem->setPen(QPen(Qt::NoPen));
            if (i == requireProject()->currentSegment())
            {
                segments[i]->rectitem->setBrush(QBrush(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2], 170)));
                segments[i]->rectitem->setZValue(2);
                segments[i]->rectitem->setPen(mypen);
            }
            else
                segments[i]->rectitem->setBrush(QBrush(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2], 70)));
            segments[i]->rectitem->setZValue(1);
            segments[i]->rectitem->setVisible(true);
            /*
                    segments[i]->textitem->setPlainText(segments[i]->Name.left(15));
                    segments[i]->textitem->setFont(QFont("Arial",12));
                    segments[i]->textitem->setDefaultTextColor(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));
                    segments[i]->textitem->setPos(segments[i]->RangeBase,20);
                    segments[i]->textitem->setTextWidth(segments[i]->RangeTop-segments[i]->RangeBase);
                    segments[i]->textitem->setZValue(1);
                    segments[i]->textitem->setVisible(true);
            */
        }
        else segments[i]->rectitem->setVisible(false);

    if (requireProject()->currentSegment() >= 0)
    {
        g_mainWindow->SpinBoxRangeBase->setValue(segments[requireProject()->currentSegment()]->RangeBase);
        g_mainWindow->SpinBoxRangeTop->setValue(segments[requireProject()->currentSegment()]->RangeTop);
        g_mainWindow->SpinBoxRangeTop->setVisible(true);
        g_mainWindow->SpinBoxRangeBase->setVisible(true);
    }
    else
    {
        g_mainWindow->SpinBoxRangeTop->setVisible(false);
        g_mainWindow->SpinBoxRangeBase->setVisible(false);
    }
}
