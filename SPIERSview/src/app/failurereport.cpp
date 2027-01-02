/**
 * @file
 * Source: Failure Report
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

#include "app/failurereport.h"

#include <QCoreApplication>
#include <QDebug>
#include <QThread>

namespace {

/// The handler MainWindow sets; only used on the GUI thread
std::function<void(FailureSeverity, const QString &, const QString &, bool)> &failureHandler()
{
    static std::function<void(FailureSeverity, const QString &, const QString &, bool)> handler;
    return handler;
}

}

/**
 *
 * Reports a failure: shown by the handler on the GUI thread, else only logged.
 *
 **/
void reportFailure(FailureSeverity severity, const QString &title, const QString &message, bool isOverWindow)
{
    const bool isGuiThread = QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
    if (isGuiThread && failureHandler())
    {
        failureHandler()(severity, title, message, isOverWindow);
        return;
    }
    qWarning().noquote() << title + QStringLiteral(": ") + message;
}

void setFailureHandler(const std::function<void(FailureSeverity severity, const QString &title, const QString &message, bool isOverWindow)> &handler)
{
    failureHandler() = handler;
}
