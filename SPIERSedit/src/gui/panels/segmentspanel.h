/**
 * @file
 * Header: The Segments panel: the list of segments and its buttons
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

#ifndef SEGMENTSPANEL_H
#define SEGMENTSPANEL_H

#include "ui_segmentspanel.h"

#include <QHash>
#include <QList>
#include <QWidget>

class MainWindow;
class QTreeWidgetItem;

/**
 *
 * The Segments panel (the contents of the Segments dock): the list of the open
 * project's segments with their left and right brush marks, colours,
 * activation and lock icons, and the New, Delete, Up and Down buttons. It keeps
 * each segment's row (by Segment::Id); refresh() rebuilds the rows from the
 * project. The commands that act on selected segments from the menus are
 * MainWindow's; they use selectedSegments() and refreshSegment().
 *
 **/
class SegmentsPanel : public QWidget, public Ui::SegmentsPanel
{
    Q_OBJECT

public:
    explicit SegmentsPanel(QWidget *parent = nullptr);

    /// The main window, for undo steps and the other panels; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// Rebuilds every row from the project's segments, in list order, keeping the selection
    void refresh();
    /// Redraws the row of segment @p index (its index in the project's segments)
    void refreshSegment(int index);
    /// Sets the column widths a newly opened project starts with
    void applyColumnWidths();
    /// Forgets every row's segment: called when a fresh project replaces the open one, as its segments start with no row
    /// (they reuse the old Ids), so refresh() keeps no selection from the old project
    void forgetRows();

    /// The row of segment @p index, or nullptr before the rows are built
    QTreeWidgetItem *item(int index) const;
    /// The indexes of the selected segments, lowest first
    QList<int> selectedSegments() const;

public slots:
    void on_SegmentAdd_pressed();
    void on_SegmentDelete_pressed();

private slots:
    void on_SegmentMoveUp_pressed();
    void on_SegmentMoveDown_pressed();
    void on_SegmentsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void on_SegmentsTreeWidget_itemPressed(QTreeWidgetItem *item, int column);
    void on_SegmentsTreeWidget_itemSelectionChanged();

private:
    /// Draws @p item as the row of segment @p index
    void refreshItem(QTreeWidgetItem *item, int index);

    MainWindow *m_window = nullptr;            /// The main window (not owned)
    QHash<int, QTreeWidgetItem *> m_items;     /// Each segment's row, by Segment::Id; rebuilt by refresh()
};

#endif // SEGMENTSPANEL_H
