/**
 * @file
 * Header: The Masks panel: the list of masks and its buttons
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

#ifndef MASKSPANEL_H
#define MASKSPANEL_H

#include "ui_maskspanel.h"

#include <QHash>
#include <QList>
#include <QWidget>

class MainWindow;
class QTreeWidgetItem;

/**
 *
 * The Masks panel (the contents of the Masks dock): the list of the open
 * project's masks with their left and right brush marks, colours, show and
 * lock icons, and the New, Delete, Up and Down buttons. It keeps each mask's
 * row (by Mask::Id); refresh() rebuilds the rows from the project. The
 * commands that act on selected masks from the menus are MainWindow's; they
 * use selectedMasks() and refreshMask().
 *
 **/
class MasksPanel : public QWidget, public Ui::MasksPanel
{
    Q_OBJECT

public:
    explicit MasksPanel(QWidget *parent = nullptr);

    /// The main window, for undo steps and the other panels; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// Rebuilds every row from the project's masks, in list order, keeping the selection
    void refresh();
    /// Redraws the row of mask @p index (its index in the project's masks)
    void refreshMask(int index);
    /// Sets the column widths a newly opened project starts with
    void applyColumnWidths();
    /// Forgets every row's mask: called when a fresh project replaces the open one, as its masks start with no row
    /// (they reuse the old Ids), so refresh() keeps no selection from the old project
    void forgetRows();

    /// The row of mask @p index, or nullptr before the rows are built
    QTreeWidgetItem *item(int index) const;
    /// The indexes of the selected masks, lowest first
    QList<int> selectedMasks() const;

public slots:
    void on_MaskAdd_pressed();
    void on_MaskDelete_pressed();

private slots:
    void on_MaskMoveUp_pressed();
    void on_MaskMoveDown_pressed();
    void on_MasksTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void on_MasksTreeWidget_itemPressed(QTreeWidgetItem *item, int column);
    void on_MasksTreeWidget_itemSelectionChanged();

private:
    /// Draws @p item as the row of mask @p index
    void refreshItem(QTreeWidgetItem *item, int index);

    MainWindow *m_window = nullptr;            /// The main window (not owned)
    QHash<int, QTreeWidgetItem *> m_items;     /// Each mask's row, by Mask::Id; rebuilt by refresh()
};

#endif // MASKSPANEL_H
