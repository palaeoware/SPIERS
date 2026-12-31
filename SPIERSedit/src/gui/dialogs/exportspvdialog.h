/**
 * @file
 * Header: Export SPIERSview dialog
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

#ifndef EXPORTSPVDIALOG_H
#define EXPORTSPVDIALOG_H

#include "io/exportprogress.h"
#include "ui_copying.h"

#include <QDialog>

/**
 *
 * The window the SPIERSview export and Measure volumes show their progress
 * in (ExportProgress). Escape or the close button asks the work to stop; the
 * window stays until it has stopped.
 *
 **/
class ExportSPVDialog : public QDialog, public Ui::Copying, public ExportProgress
{
    Q_OBJECT
public:
    explicit ExportSPVDialog(QWidget *parent = nullptr);

    QString askOutputFile() override;
    void fixTextWidth(int pixels) override;
    void begin(const QString &title) override;
    void setMaximum(int maximum) override;
    void setValue(int value) override;
    void setText(const QString &text) override;
    bool stopRequested() override;
    bool stopped() const override;
    void end() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void escape();

private:
    bool m_working = false;       /// Between begin() and end(): the close button asks to stop instead of closing
    bool m_escapePressed = false; /// Escape pressed or the window closed during the work
};

#endif // EXPORTSPVDIALOG_H
