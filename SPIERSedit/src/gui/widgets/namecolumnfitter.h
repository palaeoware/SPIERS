/**
 * @file
 * Header: Name Column Fitter
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef NAMECOLUMNFITTER_H
#define NAMECOLUMNFITTER_H

#include <QObject>

class QTreeView;

/**
 *
 * Makes one column of a tree (its names) take the tree's spare width, so the
 * columns fill the tree however wide its panel is. The column is never
 * narrower than its names and its header: a long name widens it past the
 * tree, which then scrolls sideways. The other columns keep the widths their
 * panel gives them, and the last column no longer stretches.
 *
 * It refits when the tree is resized, when its rows change and when other
 * code resizes a column (resizeColumnToContents() included). It belongs to
 * the tree: install() once, after the tree's columns are set up.
 *
 **/
class NameColumnFitter : public QObject
{
    Q_OBJECT

public:
    /// Makes column of tree fill the spare width, from now on
    static NameColumnFitter *install(QTreeView *tree, int column);


protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    NameColumnFitter(QTreeView *tree, int column);

    QTreeView *m_tree; /// The tree whose column fills it (the fitter's parent)
    int m_column;      /// The column that takes the spare width
    bool m_fitting = false; /// True while refit() resizes the column, so its own resize does not refit again

private:
    /// Sets the column's width: the spare width of the tree, or what its names need if more
    void refit();
};

#endif // NAMECOLUMNFITTER_H
