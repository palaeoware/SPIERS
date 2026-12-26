/**
 * @file
 * Source: Slice View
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

#include "gui/views/sliceview.h"
#include "gui/mainwindow/mainwindow.h"
#include <QDebug>
#include <QEvent>
#include <QWheelEvent>

/**
 * @brief SliceView::SliceView
 * @param parent
 */
SliceView::SliceView(QObject *parent) : QGraphicsView()
{
    Q_UNUSED(parent);
    return;
}

/**
 * @brief SliceView::wheelEvent
 * @param event
 */
void SliceView::wheelEvent(QWheelEvent *event)
{
    //event->ignore();
    g_mainWindow->MouseZoom(event->angleDelta().y());

}

/**
 * @brief SliceView::eventFilter
 * @param obj
 * @param event
 * @return
 */
bool SliceView::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::Wheel && underMouse())
    {
        g_mainWindow->MouseZoom((static_cast<QWheelEvent *>(event))->angleDelta().y());
        return true; //stop further wheel processing
    }
    // standard event processing
    return QObject::eventFilter(obj, event);
}
