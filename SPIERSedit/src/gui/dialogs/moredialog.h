/**
 * @file
 * Header: More Dialog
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

#ifndef MOREDIALOG_H
#define MOREDIALOG_H

#include "ui_more.h"

/**
 * @brief The MoreDialog class
 */
class MoreDialog : public QDialog, public Ui::Dialog
{
    Q_OBJECT
public:
    MoreDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    QString fname;
    bool Cancelled;
private slots:
    void OK_Click();
    void Cancel_Click();
};
#endif // MOREDIALOG_H
