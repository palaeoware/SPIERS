/**
 * @file
 * Source: More Dialog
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

#include "gui/dialogs/moredialog.h"
#include "app/appsettings.h"
#include "app/globals.h"

MoreDialog::MoreDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);

    connect(buttonBox, &QDialogButtonBox::accepted, this, &MoreDialog::OK_Click);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &MoreDialog::Cancel_Click);

    //now set up the list
    const QList<RecentFiles> recentFiles = appSettings().recentFiles();
    for (const RecentFiles &rf : recentFiles)
        listWidget->addItem(rf.File);
}

void MoreDialog::OK_Click()
{
    QListWidgetItem *retitem;
    retitem = listWidget->currentItem();
    fname = retitem->text();
    Cancelled = false;
    close();
}


void MoreDialog::Cancel_Click()
{
    Cancelled = true;
    close();
}

