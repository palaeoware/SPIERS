/**
 * @file
 * Header: Reporting failures without quitting: the GUI shows them, other threads log them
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

#ifndef FAILUREREPORT_H
#define FAILUREREPORT_H

#include <QString>

#include <functional>

/**
 *
 * Code anywhere (io/, processing/, ml/) reports a failure through these
 * functions; MainWindow sets the handlers that show them and ask the user.
 * On another thread, or with no handler set, a failure is only logged: no
 * dialog is ever shown off the GUI thread.
 *
 **/

/**
 *
 * Reports a program bug: a check that should never fail did. The caller
 * then carries on with a safe default (usually leaving its command undone).
 * The handler tells the user and lets them carry on, save, or quit.
 *
 **/
void reportProgramError(const QString &message);

/// Sets the handler reportProgramError() calls on the GUI thread
void setProgramErrorHandler(const std::function<void(const QString &message)> &handler);

/// Whether this is the GUI thread (the application's), where handlers may show dialogs
bool onGuiThread();

#endif // FAILUREREPORT_H
