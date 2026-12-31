/**
 * @file
 * Source: Panel Scroll Area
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

#include "gui/panels/panelscrollarea.h"

#include <QEvent>
#include <QScrollBar>

PanelScrollArea::PanelScrollArea(QWidget *parent)
    : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

/**
 *
 * As wide as the contents need (their own minimum width, or what their
 * layout asks for if that is more) plus the vertical scroll bar, which is
 * always allowed for so the contents are not cut off when it appears.
 *
 **/
QSize PanelScrollArea::minimumSizeHint() const
{
    const QSize base = QScrollArea::minimumSizeHint();
    const QWidget *contents = widget();
    if (!contents)
    {
        return base;
    }
    const int contentsWidth = qMax(contents->minimumWidth(), contents->minimumSizeHint().width());
    return QSize(contentsWidth + verticalScrollBar()->sizeHint().width() + 2 * frameWidth(), base.height());
}

/**
 *
 * QScrollArea watches its contents already; a layout change in them may
 * change the width they need, so the panel is asked to lay out again.
 *
 **/
bool PanelScrollArea::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == widget() && event->type() == QEvent::LayoutRequest)
    {
        updateGeometry();
    }
    return QScrollArea::eventFilter(watched, event);
}
