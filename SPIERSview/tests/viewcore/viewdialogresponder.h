/**
 * @file
 * Header: Answers SPIERSview's dialogs while a test drives it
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

#ifndef VIEWDIALOGRESPONDER_H
#define VIEWDIALOGRESPONDER_H

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

class QWidget;

/**
 *
 * Answers modal dialogs while a test drives the real application code.
 *
 * SPIERSview opens message boxes, file dialogs and input dialogs from deep
 * inside the code under test. A timer polls QApplication::activeModalWidget()
 * (it also fires inside the nested event loop of exec()) and either passes the
 * dialog to the next queued one-shot handler or applies the default: message
 * boxes are logged and their default button pressed, and any other modal
 * dialog is logged as unexpected and rejected, so a test can never hang.
 * Native dialogs cannot be answered: the program sets Qt::AA_DontUseNativeDialogs.
 *
 **/
class ViewDialogResponder : public QObject
{
    Q_OBJECT

public:
    using Handler = std::function<bool(QWidget *)>;

    static ViewDialogResponder *instance();

    /// Queue a one-shot handler; it returns true once it has dealt with the dialog
    void pushHandler(const Handler &handler);
    /// Queue an answer for the next QFileDialog: select @p path and accept
    void answerNextFileDialog(const QString &path);
    /// Queue an answer for the next QInputDialog asking for a number: @p value, accepted
    void answerNextIntegerDialog(int value);
    /// Queue an answer for the next QInputDialog asking for text: @p text, accepted
    void answerNextTextDialog(const QString &text);
    /// Queue an answer for the next QColorDialog: @p colour, accepted
    void answerNextColourDialog(const QColor &colour);
    /// Queue an answer for the next message box: its standard button @p standardButton (a QMessageBox::StandardButton);
    /// the box is logged in messages() as the default answer logs it
    void answerNextMessageBox(int standardButton);
    /// Queue an answer for the next message box: its button labelled @p text; logged as answerNextMessageBox() logs it
    void answerNextMessageBoxButton(const QString &text);

    /// Every message box seen, as "title: text"
    QStringList messages() const;
    /// Modal dialogs no handler expected, as "class: title"
    QStringList unexpectedDialogs() const;
    /// Number of queued handlers that have not run yet
    int pendingHandlers() const;

private slots:
    void poll();

private:
    explicit ViewDialogResponder(QObject *parent = nullptr);

    QTimer m_timer;                  /// Polls for modal dialogs
    QList<Handler> m_handlers;       /// One-shot handlers, first in first out
    QStringList m_messages;          /// Message box log
    QStringList m_unexpected;        /// Unexpected dialog log
    QPointer<QWidget> m_lastHandled; /// Dialog already dealt with (avoids double handling)
};

#endif // VIEWDIALOGRESPONDER_H
