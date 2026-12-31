/**
 * @file
 * Header: Slice View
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

#ifndef SLICEVIEW_H
#define SLICEVIEW_H

#include <QGraphicsView>

/**
 * @brief The SliceView class
 */
class SliceView : public QGraphicsView
{
    Q_OBJECT
public:
    explicit SliceView(QObject *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *event);
    bool eventFilter(QObject *obj, QEvent *event);

signals:

public slots:

};

#endif // SLICEVIEW_H
