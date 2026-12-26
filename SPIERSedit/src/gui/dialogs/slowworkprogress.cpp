/**
 * @file
 * Header: A progress dialog that appears only when GUI-thread work runs long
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

#include "gui/dialogs/slowworkprogress.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"

#include <QApplication>
#include <QProgressDialog>

SlowWorkProgress::SlowWorkProgress(const QString &label, int total)
    : m_label(label), m_total(total)
{
    m_timer.start();
    m_outer = guiState().slowWorkProgress();
    if (!m_outer) guiState().setSlowWorkProgress(this);
}

SlowWorkProgress::~SlowWorkProgress()
{
    if (m_outer) return;
    guiState().setSlowWorkProgress(nullptr);
    if (m_dialog)
    {
        QApplication::restoreOverrideCursor();
        delete m_dialog;
    }
}

void SlowWorkProgress::setProgress(int done)
{
    if (m_outer)
    {
        m_outer->showIfSlow(); //keep the outer dialog painted (its own count moves between steps)
        return;
    }
    m_done = done;
    showIfSlow();
}

bool SlowWorkProgress::shown() const
{
    return m_dialog;
}

void SlowWorkProgress::showIfSlow()
{
    if (!m_dialog)
    {
        if (m_timer.elapsed() < guiState().slowWorkShowAfterMs()) return;
        m_dialog = new QProgressDialog(m_label, QString(), 0, m_total, g_mainWindow);
        m_dialog->setObjectName(QStringLiteral("slowWorkProgress"));
        m_dialog->setWindowTitle(QStringLiteral("Please wait"));
        // Not modal: QProgressDialog::setValue() on a modal dialog processes every event, user input
        // included, so Escape would close it and clicks reach the window mid-work. No close button either.
        m_dialog->setWindowModality(Qt::NonModal);
        m_dialog->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
        m_dialog->setMinimumDuration(0);
        m_dialog->setAutoClose(false);
        m_dialog->setAutoReset(false);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        m_dialog->show();
    }
    m_dialog->setValue(qBound(0, m_done, m_total));
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}
