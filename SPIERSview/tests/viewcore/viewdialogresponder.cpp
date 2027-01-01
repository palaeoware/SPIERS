/**
 * @file
 * Source: Answers SPIERSview's dialogs while a test drives it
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

#include "viewdialogresponder.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColorDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>

namespace {

/// How a message box is logged: its title and text, with line ends shown
QString messageText(const QMessageBox *messageBox)
{
    QString text = messageBox->windowTitle() + QStringLiteral(": ") + messageBox->text();
    text.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return text;
}

}

ViewDialogResponder *ViewDialogResponder::instance()
{
    static ViewDialogResponder *responder = new ViewDialogResponder(qApp);
    return responder;
}

ViewDialogResponder::ViewDialogResponder(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(10);
    connect(&m_timer, &QTimer::timeout, this, &ViewDialogResponder::poll);
    m_timer.start();
}

void ViewDialogResponder::pushHandler(const Handler &handler)
{
    m_handlers.append(handler);
}

void ViewDialogResponder::answerNextFileDialog(const QString &path)
{
    pushHandler([path](QWidget *widget) -> bool
    {
        QFileDialog *fileDialog = qobject_cast<QFileDialog *>(widget);
        if (fileDialog == nullptr)
        {
            return false;
        }
        fileDialog->selectFile(path);
        static_cast<QDialog *>(fileDialog)->accept(); // QFileDialog::accept() is protected; the virtual call still runs it
        return true;
    });
}

void ViewDialogResponder::answerNextIntegerDialog(int value)
{
    pushHandler([value](QWidget *widget) -> bool
    {
        QInputDialog *inputDialog = qobject_cast<QInputDialog *>(widget);
        if (inputDialog == nullptr)
        {
            return false;
        }
        inputDialog->setIntValue(value);
        inputDialog->accept();
        return true;
    });
}

void ViewDialogResponder::answerNextTextDialog(const QString &text)
{
    pushHandler([text](QWidget *widget) -> bool
    {
        QInputDialog *inputDialog = qobject_cast<QInputDialog *>(widget);
        if (inputDialog == nullptr)
        {
            return false;
        }
        inputDialog->setTextValue(text);
        inputDialog->accept();
        return true;
    });
}

void ViewDialogResponder::answerNextColourDialog(const QColor &colour)
{
    pushHandler([colour](QWidget *widget) -> bool
    {
        QColorDialog *colourDialog = qobject_cast<QColorDialog *>(widget);
        if (colourDialog == nullptr)
        {
            return false;
        }
        colourDialog->setCurrentColor(colour);
        colourDialog->accept();
        return true;
    });
}

void ViewDialogResponder::answerNextMessageBox(int standardButton)
{
    pushHandler([this, standardButton](QWidget *widget) -> bool
    {
        QMessageBox *messageBox = qobject_cast<QMessageBox *>(widget);
        if (messageBox == nullptr)
        {
            return false;
        }
        QAbstractButton *button = messageBox->button(static_cast<QMessageBox::StandardButton>(standardButton));
        if (button == nullptr)
        {
            return false;
        }
        m_messages.append(messageText(messageBox));
        button->click();
        return true;
    });
}

void ViewDialogResponder::answerNextMessageBoxButton(const QString &text)
{
    pushHandler([this, text](QWidget *widget) -> bool
    {
        QMessageBox *messageBox = qobject_cast<QMessageBox *>(widget);
        if (messageBox == nullptr)
        {
            return false;
        }
        const QList<QAbstractButton *> buttons = messageBox->buttons();
        for (QAbstractButton *button : buttons)
        {
            if (button->text() == text)
            {
                m_messages.append(messageText(messageBox));
                button->click();
                return true;
            }
        }
        return false;
    });
}

QStringList ViewDialogResponder::messages() const
{
    return m_messages;
}

QStringList ViewDialogResponder::unexpectedDialogs() const
{
    return m_unexpected;
}

int ViewDialogResponder::pendingHandlers() const
{
    return static_cast<int>(m_handlers.count());
}

void ViewDialogResponder::poll()
{
    QWidget *modal = QApplication::activeModalWidget();
    if (modal == nullptr || modal == m_lastHandled.data() || !modal->isVisible())
    {
        return;
    }

    // Closing a progress window would cancel the work under test
    if (modal->inherits("QProgressDialog"))
    {
        return;
    }

    if (!m_handlers.isEmpty() && m_handlers.first()(modal))
    {
        m_handlers.removeFirst();
        m_lastHandled = modal;
        return;
    }

    QMessageBox *messageBox = qobject_cast<QMessageBox *>(modal);
    if (messageBox != nullptr)
    {
        m_messages.append(messageText(messageBox));
        QAbstractButton *button = messageBox->defaultButton();
        if (button == nullptr)
        {
            button = messageBox->button(QMessageBox::Ok);
        }
        if (button == nullptr)
        {
            button = messageBox->button(QMessageBox::Yes);
        }
        m_lastHandled = modal;
        if (button != nullptr)
        {
            button->click();
        }
        else
        {
            messageBox->accept();
        }
        return;
    }

    m_unexpected.append(QString::fromLatin1(modal->metaObject()->className()) + QStringLiteral(": ") + modal->windowTitle());
    m_lastHandled = modal;
    QDialog *dialog = qobject_cast<QDialog *>(modal);
    if (dialog != nullptr)
    {
        dialog->reject();
    }
    else
    {
        modal->close();
    }
}
