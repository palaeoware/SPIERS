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
#include <QStringList>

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

/**
 *
 * What to do about a file that could not be written. The values are only
 * used while the program runs.
 *
 **/
enum class WriteFailureChoice
{
    RetryNow,   /// Try the write again at once
    RetryLater, /// Keep the data and try again later (when the project is next saved)
    StopTrying  /// Give the write up: the data that was to be written is lost
};

/**
 *
 * Reports that a file could not be written and asks what to do. With
 * @p canRetryLater false the choice is only RetryNow or StopTrying. With
 * no handler, or off the GUI thread, it is logged and the answer is
 * RetryLater (or StopTrying when that is not possible).
 *
 **/
WriteFailureChoice reportWriteFailure(const QString &message, bool canRetryLater);

/// Sets the handler reportWriteFailure() calls on the GUI thread
void setWriteFailureHandler(const std::function<WriteFailureChoice(const QString &message, bool canRetryLater)> &handler);

/**
 *
 * What to do about a file that could not be read. Only used while the
 * program runs.
 *
 **/
enum class ReadFailureChoice
{
    RetryNow,        /// Try to read it again at once
    ContinueWithout, /// Go on without it: what it holds shows blank, and it is not written until it reads again
    NotAsked         /// Nobody was asked (no handler, another thread, or a box already open): blank this time only
};

/**
 *
 * Reports that a file could not be read and asks what to do. With no
 * handler, or off the GUI thread, it is logged and the answer is
 * NotAsked.
 *
 **/
ReadFailureChoice reportReadFailure(const QString &message);

/// Sets the handler reportReadFailure() calls on the GUI thread
void setReadFailureHandler(const std::function<ReadFailureChoice(const QString &message)> &handler);

/**
 *
 * Reports that the cache file (machine learning) @p path could not be used:
 * @p problem says why. The caller has removed it and carries on as if it
 * were missing: what it held is computed again. Inside a CacheFailureBatch
 * the reports are collected and the user warned once when the batch ends;
 * otherwise at once. Off the GUI thread it is only logged.
 *
 **/
void reportCacheFailure(const QString &path, const QString &problem);

/**
 *
 * The warning for the cache files @p failures ("path: problem", in the
 * order found), as the handler shows it: how many, the first few, and
 * that their features are computed again.
 *
 **/
QString cacheFailureSummary(const QStringList &failures);

/// Sets the handler that warns the user (cacheFailureSummary()'s text), on the GUI thread
void setCacheFailureHandler(const std::function<void(const QString &message)> &handler);

/**
 *
 * While one is alive (on the GUI thread), cache failures are collected; the
 * outermost one warns once for all of them when it ends. Machine-learning
 * runs (train, generate, ...) open one, so a run warns at most once.
 *
 **/
class CacheFailureBatch
{
public:
    CacheFailureBatch();
    ~CacheFailureBatch();
    CacheFailureBatch(const CacheFailureBatch &) = delete;
    CacheFailureBatch &operator=(const CacheFailureBatch &) = delete;

private:
    bool m_counted; /// Opened on the GUI thread (others are not counted)
};

/// Whether this is the GUI thread (the application's), where handlers may show dialogs
bool onGuiThread();

#endif // FAILUREREPORT_H
