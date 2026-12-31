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
#include "app/logging.h"

#include <QCoreApplication>
#include <QThread>
#include <QtDebug>

static std::function<void(const QString &)> s_programErrorHandler;                  /// See setProgramErrorHandler()
static std::function<WriteFailureChoice(const QString &, bool)> s_writeFailureHandler; /// See setWriteFailureHandler()
static std::function<ReadFailureChoice(const QString &)> s_readFailureHandler;         /// See setReadFailureHandler()
static std::function<void(const QString &)> s_cacheFailureHandler;                    /// See setCacheFailureHandler()
static int s_cacheBatchDepth = 0;                                                      /// Open CacheFailureBatch objects (GUI thread)
static QStringList s_cacheBatchFailures;                                               /// Failures collected by the open batches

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
    qCCritical(lcApp).noquote() << "Program error:" << message;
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
    qCWarning(lcApp).noquote() << message;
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
    qCWarning(lcApp).noquote() << message;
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

QString cacheFailureSummary(const QStringList &failures)
{
    const int shown = 5; /// Files named in the warning
    QString text = failures.size() == 1
                   ? QStringLiteral("A machine-learning cache file could not be used. It was removed, and its feature is computed again when needed.")
                   : QStringLiteral("%1 machine-learning cache files could not be used. They were removed, and their features are computed again "
                                    "when needed.").arg(failures.size());
    text += QStringLiteral(" If this keeps happening, check the disk has space and the files are not read-only.\n");
    for (int i = 0; i < failures.size() && i < shown; i++)
    {
        text += QStringLiteral("\n") + failures.at(i);
    }
    if (failures.size() > shown)
    {
        text += QStringLiteral("\n... and %1 more.").arg(failures.size() - shown);
    }
    return text;
}

void reportCacheFailure(const QString &path, const QString &problem)
{
    const QString failure = QStringLiteral("%1: %2").arg(path, problem);
    qCWarning(lcApp).noquote() << "Machine-learning cache file not used:" << failure;
    if (!onGuiThread())
    {
        return;
    }
    if (s_cacheBatchDepth > 0)
    {
        s_cacheBatchFailures << failure;
    }
    else if (s_cacheFailureHandler)
    {
        s_cacheFailureHandler(cacheFailureSummary({failure}));
    }
}

CacheFailureBatch::CacheFailureBatch()
    : m_counted(onGuiThread())
{
    if (m_counted)
    {
        s_cacheBatchDepth++;
    }
}

CacheFailureBatch::~CacheFailureBatch()
{
    if (!m_counted)
    {
        return;
    }
    s_cacheBatchDepth--;
    if (s_cacheBatchDepth == 0 && !s_cacheBatchFailures.isEmpty())
    {
        const QStringList failures = s_cacheBatchFailures;
        s_cacheBatchFailures.clear();
        if (s_cacheFailureHandler)
        {
            s_cacheFailureHandler(cacheFailureSummary(failures));
        }
    }
}
