/**
 * @file
 * Source: Progress Dialog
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

#include "gui/dialogs/progressdialog.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEventLoop>
#include <QMessageBox>
#include <QShortcut>

/**
 * @brief ProgressDialog::ProgressDialog
 * @param parent
 * @param f
 */
ProgressDialog::ProgressDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);
    copying = false;

    new QShortcut(QKeySequence(Qt::Key_Escape), this, SLOT(escape()));

}

/**
 * @brief ProgressDialog::closeEvent
 * @param event
 */
void ProgressDialog::closeEvent(QCloseEvent *event)
{
    // The close button stops cancellable work; the dialog stays until the work has stopped
    if (copying)
    {
        escape();
        event->ignore();
    }
    else
    {
        event->accept();
    }
}

/**
 *
 * Escape (the shortcut, or QDialog's own Escape handling) asks cancellable
 * work to stop; other work cannot be stopped part-way and carries on.
 * Cancellable work stops where the project stays whole: between slices or
 * files, undoing what a half-done operation started where it must.
 *
 **/
void ProgressDialog::escape()
{
    if (m_cancellable)
    {
        m_escapePressed = true;
    }
}

void ProgressDialog::reject()
{
    if (copying)
    {
        escape();
        return;
    }
    QDialog::reject();
}

/**
 *
 * Keeps the dialog painted and lets the user's Escape or close button reach
 * it, and says whether they asked to stop. Only the dialog takes input: it
 * is application modal (copying.ui), so the main window cannot be used
 * while the work runs.
 *
 **/
bool ProgressDialog::stopRequested()
{
    qApp->processEvents();
    return m_escapePressed;
}

void ProgressDialog::begin(const QString &title, bool cancellable, bool visible)
{
    copying = true; // the close button and Escape cannot close the dialog while work runs
    m_cancellable = cancellable;
    m_escapePressed = false;
    setWindowTitle(title);
    if (visible)
    {
        show();
    }
}

void ProgressDialog::setSteps(int steps)
{
    progressBar->setMaximum(steps);
}

void ProgressDialog::setStep(int step)
{
    progressBar->setValue(step);
}

void ProgressDialog::keepPainted()
{
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
}

bool ProgressDialog::stopWasRequested() const
{
    return m_escapePressed;
}

void ProgressDialog::end()
{
    copying = false;
    hide();
}

/**
 *
 * Asks with this dialog as the parent, so the question stays above it while
 * it is shown (it is application modal).
 *
 **/
bool ProgressDialog::ask(const QString &title, const QString &text, WorkQuestion buttons)
{
    switch (buttons)
    {
        case WorkQuestion::YesNo:
            return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
        case WorkQuestion::OkCancel:
            return QMessageBox::question(this, title, text, QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok;
    }
    return false;
}

/**
 * @brief ProgressDialog::GenerateLinear
 * @param SliceSelectorList
 */

//New generate for local contrast enhancement
//Base is copy of generateLinear
