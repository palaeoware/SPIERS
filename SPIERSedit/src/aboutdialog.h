/**
 * @file
 * Header: About Dialog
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

#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

#include <QDialog>
#include "../ui/ui_about.h"

/**
 * @brief The AboutDialog class
 */
class AboutDialog : public QDialog, public Ui::About
{
    Q_OBJECT

public:
    AboutDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );

private:
    QString returnLicense();
};

#endif // ABOUTDIALOG_H
