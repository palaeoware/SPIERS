/**
 * @file
 * Source: Export SPIERSview dialog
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

#include "gui/dialogs/exportspvdialog.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QFileDialog>
#include <QShortcut>

ExportSPVDialog::ExportSPVDialog(QWidget *parent)
    : QDialog(parent)
{
    setupUi(this);
    QShortcut *escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escapeShortcut, &QShortcut::activated, this, &ExportSPVDialog::escape);
}

void ExportSPVDialog::closeEvent(QCloseEvent *event)
{
    // The close button stops the export; the dialog stays until it has stopped
    if (m_working)
    {
        m_escapePressed = true;
        event->ignore();
    }
    else
    {
        event->accept();
    }
}

void ExportSPVDialog::escape()
{
    m_escapePressed = true;
}

QString ExportSPVDialog::askOutputFile()
{
    return QFileDialog::getSaveFileName(nullptr, "SPIERSview File Name", "", "SPIERSview files (*.spv)");
}

void ExportSPVDialog::fixTextWidth(int pixels)
{
    label->setFixedWidth(pixels);
}

void ExportSPVDialog::begin(const QString &title)
{
    show();
    setWindowTitle(title);
    m_working = true;
    m_escapePressed = false;
}

void ExportSPVDialog::setMaximum(int maximum)
{
    progressBar->setMaximum(maximum);
}

void ExportSPVDialog::setValue(int value)
{
    progressBar->setValue(value);
}

void ExportSPVDialog::setText(const QString &text)
{
    label->setText(text);
}

bool ExportSPVDialog::stopRequested()
{
    QCoreApplication::processEvents();
    return m_escapePressed;
}

bool ExportSPVDialog::stopped() const
{
    return m_escapePressed;
}

void ExportSPVDialog::end()
{
    m_working = false;
    close();
}
