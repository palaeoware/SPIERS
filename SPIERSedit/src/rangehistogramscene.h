/**
 * @file
 * Header: Range Histogram Scene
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

#ifndef RANGEHISTOGRAMSCENE_H
#define RANGEHISTOGRAMSCENE_H

#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QList>
#include <QString>
#include <QTime>

/**
 * @brief The RangeHistogramScene class
 */
class RangeHistogramScene : public QGraphicsScene
{
public:
    RangeHistogramScene();
    void Refresh();
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event);
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event);
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event);
private:
    Qt::MouseButton button; /// The button down now (Qt::NoButton, Qt::LeftButton or Qt::RightButton)
    int selectedtop;
    int selectedbottom;
    void MouseUp();
    void DoMouse(int x, int y, Qt::MouseButton PressedButton);
    int closestbase(int x, int *dist);
    int closesttop(int x, int *dist);
    int LimitTop(int x);
    int LimitBase(int x);
    QList<QGraphicsRectItem *> m_segmentBars; /// One bar per segment (by index; hidden if not activated), owned by the scene
};


#endif // RANGEHISTOGRAMSCENE_H
