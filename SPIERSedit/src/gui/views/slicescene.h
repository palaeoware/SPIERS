/**
 * @file
 * Header: Slice Scene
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

#ifndef SLICESCENE_H
#define SLICESCENE_H

#include "qelapsedtimer.h"
#include "gui/views/threedstrokepainter.h"

#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QString>
#include <QTime>

/**
 * @brief The SliceScene class
 */
class SliceScene : public QGraphicsScene
{
public:
    SliceScene();

    /**
     *
     * Applies a 3D brush stroke in progress to the other slices and ends it,
     * as releasing the button does (the slice is about to change).
     *
     **/
    void finishThreeDStroke();
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event);
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event);
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event);
private:
    StrokeButton button; /// The button down now
    void DoAction(int x, int y);
    void MouseUp();
    bool keepThreeDStrokeUndo(const QList<QPoint> &path);
    void DoMouse(int x, int y, StrokeButton PressedButton);
    QElapsedTimer mousetimer;
    int CurrentClosestNode;
    bool automaticCurveDrag;
    int automaticCurveDragCurve;
    int automaticCurveDragNode;
    bool automaticCurveDragWholeCurve;
    bool maskFloodFillStroke;
    bool mouse_down;
    bool got_LCE_sample;
    QVector<uchar> LCE_sample;
    QByteArray gen_locks;
    int m_dragMoves = 0;   /// Moves with a button held since the last press: a mask flood fill runs only at the press (0)
    int m_panLastX = 0;    /// Cursor position of the last middle-button pan step, x
    int m_panLastY = 0;    /// Cursor position of the last middle-button pan step, y
    ThreeDStrokePainter m_threeDStroke; /// The 3D brush stroke being drawn
private slots:
    void ScreenUpdate();
};


#endif // SLICESCENE_H
