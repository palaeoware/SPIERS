/**
 * @file
 * Header: Panel Scroll Area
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

#ifndef PANELSCROLLAREA_H
#define PANELSCROLLAREA_H

#include <QScrollArea>

/**
 *
 * The scroll area that holds a panel's (dock widget's) contents. It scrolls
 * vertically only: its minimum width is what the contents need plus room for
 * the vertical scroll bar, so nothing is cut off and no horizontal scroll bar
 * is needed. The minimum follows the contents when their layout changes (for
 * example another Generate tab is shown).
 *
 **/
class PanelScrollArea : public QScrollArea
{
    Q_OBJECT

public:
    explicit PanelScrollArea(QWidget *parent = nullptr);

    QSize minimumSizeHint() const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // PANELSCROLLAREA_H
