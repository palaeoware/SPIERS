/**
 * @file
 * Header: The Output panel's Objects tab: the list of output objects and its buttons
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

#ifndef OUTPUTOBJECTSPANEL_H
#define OUTPUTOBJECTSPANEL_H

#include "ui_outputobjectspanel.h"

#include <QHash>
#include <QList>
#include <QWidget>

class MainWindow;
class QTreeWidgetItem;

/**
 *
 * The Objects tab of the Output panel: the tree of the open project's output
 * objects and groups with their colours, keys, resample, show and merge
 * marks, the settings for new objects (resample, key, curves) and the New,
 * Group, Delete, Up and Down buttons. It keeps each object's row (by
 * OutputObject::id); refresh() rebuilds the rows from the project. It also
 * holds "Move item to group" while it waits for a group to be picked
 * (beginRegroupMode(), endRegroupMode()). The output menu commands and the
 * Settings tab are MainWindow's.
 *
 **/
class OutputObjectsPanel : public QWidget, public Ui::OutputObjectsPanel
{
    Q_OBJECT

public:
    explicit OutputObjectsPanel(QWidget *parent = nullptr);

    /// The main window, for undo steps and the other panels; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// Rebuilds every row from the project's output objects, in list order and groups, keeping the selection
    void refresh();
    /// Redraws the row of output object @p index (its index in the project's output objects)
    void refreshObject(int index);
    /// Sets the column widths a newly opened project starts with
    void applyColumnWidths();
    /// Forgets every row's object: called when a fresh project replaces the open one
    void forgetRows();

    /// The row of output object @p index, or nullptr before the rows are built
    QTreeWidgetItem *item(int index) const;

    /// Starts waiting for a group to move the objects marked TempSelected to
    void beginRegroupMode();
    /// Stops waiting for a group to be picked (Undo, Redo, another project)
    void endRegroupMode();

public slots:
    void on_OutputObjectNew_clicked();
    void on_OutputObjectGroup_clicked();
    void on_OutputObjectDelete_clicked();

private slots:
    void on_OutputObjectUp_clicked();
    void on_OutputObjectDown_clicked();
    void on_OutputObjectsTreeWidget_itemPressed(QTreeWidgetItem *item, int column);
    void on_OutputObjectsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void on_OutputObjectsTreeWidget_expanded(QModelIndex index);
    void on_OutputObjectsTreeWidget_itemSelectionChanged();

private:
    /// Draws @p item as the row of output object @p index
    void refreshItem(QTreeWidgetItem *item, int index);
    /// Adds the rows of the children of @p parent (-1: the top level), keeping @p selflags
    void drawChildren(QList<bool> selflags, int parent);
    /// Underlines the selected rows below @p par
    void underlineChildren(QTreeWidgetItem *par);
    /// True if output object @p index, or a group it is in, is merged
    bool isMerged(int index);

    MainWindow *m_window = nullptr;            /// The main window (not owned)
    QHash<int, QTreeWidgetItem *> m_items;     /// Each output object's row, by OutputObject::id; rebuilt by refresh()
    bool m_regroupMode = false;                /// Move to Group is waiting for a group to be selected
};

#endif // OUTPUTOBJECTSPANEL_H
