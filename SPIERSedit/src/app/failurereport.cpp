/**
 * @file
 * Source: Reporting failures without quitting: the GUI shows them, other threads log them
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

#include "app/failurereport.h"

#include <QCoreApplication>
#include <QThread>
#include <QtDebug>

static std::function<void(const QString &)> s_programErrorHandler;                  /// See setProgramErrorHandler()
static std::function<WriteFailureChoice(const QString &, bool)> s_writeFailureHandler; /// See setWriteFailureHandler()
static std::function<ReadFailureChoice(const QString &)> s_readFailureHandler;         /// See setReadFailureHandler()
static std::function<void(const QString &)> s_cacheFailureHandler;                    /// See setCacheFailureHandler()

bool onGuiThread()
{
    return QCoreApplication::instance() != nullptr && QThread::currentThread() == QCoreApplication::instance()->thread();
}

void setProgramErrorHandler(const std::function<void(const QString &message)> &handler)
{
    s_programErrorHandler = handler;
}

void reportProgramError(const QString &message)
{
    qCritical().noquote() << "Program error:" << message;
    if (s_programErrorHandler && onGuiThread())
    {
        s_programErrorHandler(message);
    }
}

void setWriteFailureHandler(const std::function<WriteFailureChoice(const QString &message, bool canRetryLater)> &handler)
{
    s_writeFailureHandler = handler;
}

WriteFailureChoice reportWriteFailure(const QString &message, bool canRetryLater)
{
    qWarning().noquote() << message;
    if (s_writeFailureHandler && onGuiThread())
    {
        const WriteFailureChoice choice = s_writeFailureHandler(message, canRetryLater);
        if (choice != WriteFailureChoice::RetryLater || canRetryLater)
        {
            return choice;
        }
    }
    return canRetryLater ? WriteFailureChoice::RetryLater : WriteFailureChoice::StopTrying;
}

void setReadFailureHandler(const std::function<ReadFailureChoice(const QString &message)> &handler)
{
    s_readFailureHandler = handler;
}

ReadFailureChoice reportReadFailure(const QString &message)
{
    qWarning().noquote() << message;
    if (s_readFailureHandler && onGuiThread())
    {
        return s_readFailureHandler(message);
    }
    return ReadFailureChoice::NotAsked;
}

void setCacheFailureHandler(const std::function<void(const QString &message)> &handler)
{
    s_cacheFailureHandler = handler;
}

void reportCacheFailure(const QString &message)
{
    qWarning().noquote() << message;
    if (s_cacheFailureHandler && onGuiThread())
    {
        s_cacheFailureHandler(message);
    }
}
