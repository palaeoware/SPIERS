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

#include "gui/views/rangehistogramscene.h"
#include "gui/mainwindow/commandstep.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "project/segment.h"
#include "undo/undo.h"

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
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    int d = 500;
    int c = -1;
    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->activated)
        {
            if (qAbs(segments[i]->rangeTop - x) < d)
            {
                c = i;
                d =    qAbs(segments[i]->rangeTop - x);
            }
        }
    *dist = d;
    return c;
}

int RangeHistogramScene::closestbase(int x, int *dist)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    int d = 500;
    int c = -1;
    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->activated)
        {
            if (qAbs(segments[i]->rangeBase - x) < d)
            {
                c = i;
                d =   qAbs(segments[i]->rangeBase - x);
            }
        }
    *dist = d;
    return c;
}


int RangeHistogramScene::limitTop(int x)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    //returns x if in limits - is a top
    if (x > 255) x = 255;
    if (x < 0) x = 0;

    //stop it going below it's base
    if (x <= segments[selectedtop]->rangeBase) x = segments[selectedtop]->rangeBase + 1;

    //all else is allowed
    return x;
}

int RangeHistogramScene::limitBase(int x)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    //returns x if in limits - is a top
    if (x > 255) x = 255;
    if (x < 0) x = 0;

    //stop it going below it's base
    if (x >= segments[selectedbottom]->rangeTop) x = segments[selectedbottom]->rangeTop - 1;

    //all else is allowed
    return x;
}

void RangeHistogramScene::doMouse(int x, int y, Qt::MouseButton PressedButton)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    int dist, dist2;
    Q_UNUSED(y);

    if (PressedButton != Qt::NoButton)
    {
        // A drag is one undo step (its moves merge)
        CommandStep undoStep(g_mainWindow, QStringLiteral("Drag segment range"), true);
        //do selection
        int o = project->currentSegment();
        //can  choose a segment by clicking in it   - may get overridden later
        if (selectedbottom == -1 && selectedtop == -1 && button == Qt::NoButton)
            for (int i = 0; i < segmentCount; i++)
                if (segments[i]->activated)
                {
                    if (x >= segments[i]->rangeBase && x <= segments[i]->rangeTop)
                        project->setCurrentSegment(i);
                }

        button = PressedButton;
        if (selectedtop == -1 && selectedbottom == -1) //nothing selected - see if we can pick up
        {
            int i = closesttop(x, &dist);  //find closest top line, and distance to
            if (i != -1 && dist < 10) //pick up top line
            {
                selectedtop = i;
                int j = closestbase(segments[i]->rangeTop, &dist2);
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
                    if (segments[i]->activated)
                    {
                        if ((segments[i]->rangeBase - x) > 0 && ((segments[i]->rangeBase - x) < min))
                        {
                            t = i;
                            min = segments[i]->rangeBase - x;
                        }
                    }
                //min is now distance up to closest
                if (min < 5 && min > 0 && t != -1) x = segments[t]->rangeBase;
            }

            if (selectedbottom >= 0 && selectedtop == -1) //can snap to a topline
            {
                //find closest base that's not of this segment and is higher
                int min = 1000;
                int t = -1;
                for (int i = 0; i < segmentCount; i++)
                    if (segments[i]->activated)
                    {
                        if ((x - segments[i]->rangeTop) > 0 && ((x - segments[i]->rangeTop) < min))
                        {
                            min = x - segments[i]->rangeTop;
                            t = i;
                        }
                    }
                //min is now distance up to closest
                if (min < 5 && min > 0 && t != -1) x = segments[t]->rangeTop;
            }
        }

        if (selectedtop >= 0)
        {
            x = limitTop(x);
            if (selectedbottom >= 0) x = limitBase(x);
            segments[selectedtop]->rangeTop = x;
            flag = true;
        }
        if (selectedbottom >= 0)
        {
            x = limitBase(x);
            segments[selectedbottom]->rangeBase = x;
            flag = true;
        }

        //do selection
        if (selectedtop >= 0 && selectedbottom == -1) project->setCurrentSegment(selectedtop);
        if (selectedbottom >= 0 && selectedtop == -1) project->setCurrentSegment(selectedbottom);


        if (o != project->currentSegment()) //changed segment
        {
            g_mainWindow->segmentsPanel->refreshSegment(project->currentSegment());
            g_mainWindow->segmentsPanel->refreshSegment(o);
            g_mainWindow->mainToolboxPanel->refreshSegmentBoxes();
            g_mainWindow->setUpGenerationToolbox(project->currentSegment());
            showImage(g_mainWindow->graphicsView);
        }


        const int questionsShown = guiState().largeUndoQuestionsShown();
        refresh();
        if (g_mainWindow->generationPanel->GenerateAuto->checkState()) g_mainWindow->genButton();
        // A question box (large undo) took the mouse: if the button was let go meanwhile, the release never came here
        if (guiState().largeUndoQuestionsShown() != questionsShown && QApplication::mouseButtons() == Qt::NoButton) mouseUp();
    }
}

void RangeHistogramScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
//this gets string of calls if mouse button is held
{
    QPointF position = event->scenePos();
    int x, y;

    x = static_cast<int>(position.x());
    y = static_cast<int>(position.y());
    doMouse(x, y, button); //pass existing button value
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

    doMouse(x, y, but);
    return;
}

void RangeHistogramScene::mouseUp()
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
    mouseUp();

}

void RangeHistogramScene::refresh()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    //does refresh of the scene
    // One bar per segment: made or dropped here, so the list follows the segments (added, deleted, another project)
    while (m_segmentBars.count() > segmentCount) delete m_segmentBars.takeLast(); //deleting an item removes it from the scene
    while (m_segmentBars.count() < segmentCount)
    {
        QGraphicsRectItem *bar = new QGraphicsRectItem;
        bar->setVisible(false);
        addItem(bar);
        m_segmentBars.append(bar);
    }
    if (!guiState().active()) return;
    QPen mypen(Qt::SolidLine);
    mypen.setCosmetic(true);

    for (int i = 0; i < segmentCount; i++)
        if (segments[i]->activated)
        {
            //draw it
            m_segmentBars[i]->setRect(segments[i]->rangeBase, 32, segments[i]->rangeTop - segments[i]->rangeBase, 192);
            mypen.setColor(QColor(255 - segments[i]->colour[0], 255, 0));
            m_segmentBars[i]->setPen(QPen(Qt::NoPen));
            if (i == project->currentSegment())
            {
                m_segmentBars[i]->setBrush(QBrush(QColor(segments[i]->colour[0], segments[i]->colour[1], segments[i]->colour[2], 170)));
                m_segmentBars[i]->setZValue(2);
                m_segmentBars[i]->setPen(mypen);
            }
            else
                m_segmentBars[i]->setBrush(QBrush(QColor(segments[i]->colour[0], segments[i]->colour[1], segments[i]->colour[2], 70)));
            m_segmentBars[i]->setZValue(1);
            m_segmentBars[i]->setVisible(true);
        }
        else m_segmentBars[i]->setVisible(false);

    if (project->currentSegment() >= 0)
    {
        g_mainWindow->generationPanel->SpinBoxRangeBase->setValue(segments[project->currentSegment()]->rangeBase);
        g_mainWindow->generationPanel->SpinBoxRangeTop->setValue(segments[project->currentSegment()]->rangeTop);
        g_mainWindow->generationPanel->SpinBoxRangeTop->setVisible(true);
        g_mainWindow->generationPanel->SpinBoxRangeBase->setVisible(true);
    }
    else
    {
        g_mainWindow->generationPanel->SpinBoxRangeTop->setVisible(false);
        g_mainWindow->generationPanel->SpinBoxRangeBase->setVisible(false);
    }
}
