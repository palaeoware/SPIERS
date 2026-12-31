/**
 * @file
 * Header: Import Dialog Impl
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

#ifndef NEWPROJECTDIALOG_H
#define NEWPROJECTDIALOG_H

#include "ui_newprojectdialog.h"

/**
 * @brief The NewProjectDialog class
 */
class NewProjectDialog : public QDialog, public Ui::NewProjectDialog
{
    Q_OBJECT
public:
    NewProjectDialog(QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    ~NewProjectDialog() override;
    QString fname;
    QString notes;
    bool cancelled;
    void hideCopy();
    QStringList getFiles() const;
    double pixPerMM() const;
    double slicePerMM() const;

private:
    bool isNewProject;
    static double unitToMM(int unitIndex);

private slots:
    void okClick();
    void cancelClick();
    void on_buttonAddFiles_clicked();
    void on_buttonAddDir_clicked();
    void on_buttonRemove_clicked();
    void on_buttonClear_clicked();
    void on_radioIsotropic_toggled(bool checked);
    void updateOkButton();
};

#endif
