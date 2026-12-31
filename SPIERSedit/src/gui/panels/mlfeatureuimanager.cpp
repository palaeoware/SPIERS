/**
 * @file
 * Source: Mlfeatureuimanager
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
#include "gui/panels/mlfeatureuimanager.h"
#include "ml/mlcachedaccess.h"

#include <QHeaderView>
#include <QObject>
#include "app/globals.h"

MLFeatureUIManager::MLFeatureUIManager(MLCachedAccess *data, QTableWidget *tableWidget)
{

    m_data = data;
    m_tableWidget = tableWidget;

    connect(m_tableWidget,
            &QTableWidget::itemChanged,
            this,
            &MLFeatureUIManager::onTableItemChanged);

    setUpTableWidget();

}

MLFeatureUIManager::~MLFeatureUIManager()
{
    m_tableWidget->clear();
    m_tableWidget->setRowCount(0);
    m_tableWidget->setColumnCount(0);
}

void MLFeatureUIManager::onTableItemChanged(QTableWidgetItem *item)
{
    if (item->column() != 0)   // only react to checkbox column
        return;

    bool checked = (item->checkState() == Qt::Checked);
    int featureID = item->data(Qt::UserRole).toInt();
    m_data->setFeatureInUse(featureID, checked);
}

void MLFeatureUIManager::rebuild()
{
    m_tableWidget->blockSignals(true);
    m_tableWidget->setUpdatesEnabled(false);
    m_tableWidget->setSortingEnabled(false);
    m_tableWidget->setRowCount(m_data->getFeatureCount());

    for (int i = 0; i < m_data->getFeatureCount(); i++)
    {
        MLFeature *feature = m_data->getFeature(i);

        m_tableWidget->setItem(i, 1, new QTableWidgetItem(feature->getPrettyName()));
        m_tableWidget->setItem(i, 2, new QTableWidgetItem(feature->getPrettyChannel()));
        m_tableWidget->setItem(i, 3, new QTableWidgetItem(feature->getPretty3D()));
        m_tableWidget->setItem(i, 4, new QTableWidgetItem(feature->getPrettyArgs()));

        auto newItem = new QTableWidgetItem;
        if (feature->getImportance() < 0)
            newItem->setText("-");
        else
            newItem->setData(Qt::DisplayRole, feature->getImportance());

        m_tableWidget->setItem(i, 5, newItem);

        QTableWidgetItem *item = new QTableWidgetItem;
        item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        if (feature->isSelected())
            item->setCheckState(Qt::Checked);
        else
            item->setCheckState(Qt::Unchecked);

        item->setData(Qt::UserRole, i);
        m_tableWidget->setItem(i, 0, item);


    }

    auto *header = m_tableWidget->horizontalHeader();
    header->setMinimumSectionSize(1);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);          // this column expands
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_tableWidget->setUpdatesEnabled(true);
    m_tableWidget->setSortingEnabled(true);
    m_tableWidget->blockSignals(false);
    m_tableWidget->clearSelection();
    m_tableWidget->setCurrentItem(nullptr);
}

void MLFeatureUIManager::refreshImportance()
{
    for (int i = 0; i < m_data->getFeatureCount(); i++)
    {
        auto item = m_tableWidget->item(i, 0);
        int featureID = item->data(Qt::UserRole).toInt();
        auto feature = m_data->getFeature(featureID);

        auto newItem = new QTableWidgetItem;
        if (feature->getImportance() < 0)
            newItem->setText("-");
        else
            newItem->setData(Qt::DisplayRole, feature->getImportance());

        m_tableWidget->setItem(i, 5, newItem);

    }
}

int MLFeatureUIManager::deleteSelectedFeatures()
{
    int maxDependencyDepth = -1;
    QList<MLFeature *> toDelete;
    for (int i = 0; i < m_tableWidget->rowCount(); i++)
    {
        if (m_tableWidget->selectionModel()->isRowSelected(i, QModelIndex()))
        {
            MLFeature *feature = m_data->getFeature(m_tableWidget->item(i, 0)->data(Qt::UserRole).toInt());

            toDelete.append(feature);
            int depDepth = feature->getDependencyDepth();
            if (depDepth > maxDependencyDepth)
                maxDependencyDepth = depDepth;
        }
    }

    //now make lists in dependency depth order. We have to delete highs first
    QList<QList<MLFeature *>> deleteByDepth;
    for (int i = 0; i <= maxDependencyDepth; i++)
        deleteByDepth.append(QList<MLFeature * >());

    for (int i = 0; i < toDelete.count(); i++)
    {
        MLFeature *feature = toDelete[i];
        deleteByDepth[feature->getDependencyDepth()].append(feature);
    }

    int deleteSelCount = 0;
    QList<MLFeature *> failedList;
    for (int j = maxDependencyDepth; j >= 0; j--)
    {
        for (int i = 0; i < deleteByDepth[j].count(); i++)
        {
            MLFeature *feature = deleteByDepth[j][i];
            bool sel = false;
            if (feature->isSelected())
                sel = true;
            if (!m_data->removeFeature(m_data->getIndexForFeature(feature)))
                failedList.append(feature);
            else if (sel)
                deleteSelCount++;

        }
    }

    rebuild();
    if (failedList.count() == 1)
    {
        showMessageBox(QString("Could not remove feature %1 as another feature depends on it").arg(failedList[0]->getPrettyFullName()));
    }
    if (failedList.count() > 1)
    {
        showMessageBox(QString("Could not remove %1 features as other features depend on them").arg(failedList.count()));
    }

    return deleteSelCount;
}

void MLFeatureUIManager::activateSelectedFeatures(bool activate)
{
    m_tableWidget->setUpdatesEnabled(false);
    for (int i = 0; i < m_tableWidget->rowCount(); i++)
    {
        if (m_tableWidget->selectionModel()->isRowSelected(i, QModelIndex()))
        {
            if (activate)
                m_tableWidget->item(i, 0)->setCheckState(Qt::Checked);
            else
                m_tableWidget->item(i, 0)->setCheckState(Qt::Unchecked);

            int featureID = m_tableWidget->item(i, 0)->data(Qt::UserRole).toInt();
            m_data->setFeatureInUse(featureID, activate);
        }

    }
    m_tableWidget->setUpdatesEnabled(true);
}

void MLFeatureUIManager::setUpTableWidget()
{
    m_tableWidget->clear();
    m_tableWidget->setRowCount(0);
    m_tableWidget->setColumnCount(0);

    m_tableWidget->horizontalHeader()->setStyleSheet("QHeaderView::section { padding-left: 2px; padding-right: 2px; }");
    m_tableWidget->setColumnCount(6);
    m_tableWidget->setHorizontalHeaderLabels(
    {
        " ",
        "Feature",
        "Col",
        "Dim",
        "Arg",
        "Imp"
    });

    //left align them all
    for (int i = 0; i < m_tableWidget->columnCount(); ++i)
    {
        QTableWidgetItem *item = m_tableWidget->horizontalHeaderItem(i);
        if (item)
            item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }

    m_tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tableWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tableWidget->verticalHeader()->setVisible(false);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(
        QHeaderView::Stretch);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(
        QHeaderView::ResizeToContents);

    m_tableWidget->setSortingEnabled(true);
    m_tableWidget->horizontalHeader()->setSortIndicatorShown(true);

    auto *vh = m_tableWidget->verticalHeader();
    vh->setSectionResizeMode(QHeaderView::Fixed);
    vh->setDefaultSectionSize(18);

}
