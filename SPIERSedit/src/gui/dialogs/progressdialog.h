/**
 * @file
 * Header: Progress Dialog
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

#ifndef PROGRESSDIALOG_H
#define PROGRESSDIALOG_H

#include "app/workprogress.h"
#include "ui_copying.h"

#include <QDialog>

/**
 *
 * The GUI's WorkProgress: an application modal dialog with a progress bar.
 * While work runs, Escape and the close button ask cancellable work to stop
 * and never close the dialog.
 *
 **/
class ProgressDialog : public QDialog, public Ui::Copying, public WorkProgress
{
    Q_OBJECT
public:
    ProgressDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    bool copying; /// Work is running: the dialog cannot be closed

    void begin(const QString &title, bool cancellable, bool visible = true) override;
    void setSteps(int steps) override;
    void setStep(int step) override;
    void keepPainted() override;
    bool stopRequested() override;
    bool stopWasRequested() const override;
    void end() override;
    bool ask(const QString &title, const QString &text, WorkQuestion buttons) override;
protected:
    void closeEvent(QCloseEvent *event) override;

public slots:
    void reject() override;

private:
    bool m_cancellable = false;   /// The work in hand can stop part-way (the 3D brush, generation, copying, new segment files, recompression)
    bool m_escapePressed = false; /// Escape pressed or the dialog closed while cancellable work runs
private slots:
    void escape();

};

#endif // PROGRESSDIALOG_H
