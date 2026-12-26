/**
 * @file
 * Header: The Curves panel: the list of curves and its buttons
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

#ifndef CURVESPANEL_H
#define CURVESPANEL_H

#include "ui_curvespanel.h"

#include <QHash>
#include <QList>
#include <QWidget>

class Curve;
class MainWindow;
class QTreeWidgetItem;

/**
 *
 * The Curves panel (the contents of the Curves dock): the list of the open
 * project's curves with their colours, shape (open, closed, filled), linked
 * segment, first and last slice and automatic interpolation mark, and the New,
 * Delete, Up and Down buttons. It keeps each curve's row (by Curve::Id);
 * refresh() rebuilds the rows from the project. The curve commands in the
 * menus are MainWindow's; they use item(), itemFor(), selectedCurves() and
 * the list itself.
 *
 **/
class CurvesPanel : public QWidget, public Ui::CurvesPanel
{
    Q_OBJECT

public:
    explicit CurvesPanel(QWidget *parent = nullptr);

    /// The main window, for undo steps and the other panels; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// Rebuilds every row from the project's curves, in list order, keeping the selection
    void refresh();
    /// Redraws the row of curve @p index (its index in the project's curves)
    void refreshCurve(int index);
    /// Sets the column widths a newly opened project starts with
    void applyColumnWidths();
    /// Forgets every row's curve: called when a fresh project replaces the open one, as its curves start with no row
    /// (they reuse the old Ids), so refresh() keeps no selection from the old project
    void forgetRows();

    /// The row of curve @p index, or nullptr before the rows are built
    QTreeWidgetItem *item(int index) const;
    /// The row of @p curve, or nullptr if it has none
    QTreeWidgetItem *itemFor(const Curve *curve) const;
    /// The indexes of the selected curves, lowest first
    QList<int> selectedCurves() const;

public slots:
    void on_Curve_Add_pressed();
    void on_CurveDelete_pressed();

private slots:
    void on_CurveMoveUp_pressed();
    void on_CurveMoveDown_pressed();
    void on_CurvesTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void on_CurvesTreeWidget_itemPressed(QTreeWidgetItem *item, int column);
    void on_CurvesTreeWidget_itemSelectionChanged();

private:
    /// Draws @p item as the row of curve @p index
    void refreshItem(QTreeWidgetItem *item, int index);

    MainWindow *m_window = nullptr;            /// The main window (not owned)
    QHash<int, QTreeWidgetItem *> m_items;     /// Each curve's row, by Curve::Id; rebuilt by refresh()
};

#endif // CURVESPANEL_H
