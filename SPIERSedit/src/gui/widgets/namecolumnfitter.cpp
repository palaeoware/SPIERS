/**
 * @file
 * Source: Name Column Fitter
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

#include "gui/widgets/namecolumnfitter.h"

#include <QAbstractItemModel>
#include <QEvent>
#include <QHeaderView>
#include <QTreeView>

NameColumnFitter *NameColumnFitter::install(QTreeView *tree, int column)
{
    return new NameColumnFitter(tree, column);
}

NameColumnFitter::NameColumnFitter(QTreeView *tree, int column)
    : QObject(tree),
      m_tree(tree),
      m_column(column)
{
    QHeaderView *header = m_tree->header();
    header->setStretchLastSection(false);
    m_tree->viewport()->installEventFilter(this); // its width is the room for the columns
    connect(header, &QHeaderView::sectionResized, this, &NameColumnFitter::refit);
    QAbstractItemModel *model = m_tree->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &NameColumnFitter::refit);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &NameColumnFitter::refit);
    connect(model, &QAbstractItemModel::modelReset, this, &NameColumnFitter::refit);
    connect(model, &QAbstractItemModel::layoutChanged, this, &NameColumnFitter::refit);
    connect(model, &QAbstractItemModel::dataChanged, this, &NameColumnFitter::refit);
    refit();
}

void NameColumnFitter::refit()
{
    // The tree's model is deleted with its other children after the tree's own destructors have run, and
    // signals its reset then: the tree is no longer a QTreeView (qobject_cast fails), so leave it alone
    if (m_fitting || !qobject_cast<QTreeView *>(parent()))
    {
        return;
    }
    QHeaderView *header = m_tree->header();
    int others = 0;
    for (int i = 0; i < header->count(); i++)
    {
        if (i != m_column && !header->isSectionHidden(i))
        {
            others += header->sectionSize(i);
        }
    }
    // sizeHintForColumn() is protected in QTreeView, public in QAbstractItemView
    const int names = qMax(static_cast<QAbstractItemView *>(m_tree)->sizeHintForColumn(m_column), header->sectionSizeHint(m_column));
    const int width = qMax(names, m_tree->viewport()->width() - others);
    if (header->sectionSize(m_column) != width)
    {
        m_fitting = true;
        header->resizeSection(m_column, width);
        m_fitting = false;
    }
}

bool NameColumnFitter::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_tree->viewport() && event->type() == QEvent::Resize)
    {
        refit();
    }
    return QObject::eventFilter(watched, event);
}
