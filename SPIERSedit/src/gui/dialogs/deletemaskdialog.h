/**
 * @file
 * Header: Delete Mask Dialog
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

#ifndef DELETEMASKDIALOG_H
#define DELETEMASKDIALOG_H

#include <QDialog>
#include <QTimer>

#include "ui_deletemask.h"

/**
 * @brief The DeleteMaskDialog class
 */
class DeleteMaskDialog : public QDialog, public Ui::DeleteMaskDialog
{
    Q_OBJECT
public:
    DeleteMaskDialog(QList <int> MasksToDelete, QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    bool cancelled;
    QTimer *timer;

private slots:
    void on_listTargetMasks_itemSelectionChanged();
    void on_buttonBox_accepted();
    void on_buttonBox_rejected();
    void closeIfNothingToDelete();

private:
    int maskToDeleteIndex;
    QList <int> masksToDeleteList;
    bool tflag;
};
#endif // DELETEMASKDIALOG_H
