/**
 * @file
 * Header: Failure Report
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

#ifndef FAILUREREPORT_H
#define FAILUREREPORT_H

#include <QString>

#include <functional>

/**
 *
 * How bad a failure reported with reportFailure() is: the icon of the box that
 * shows it.
 *
 **/
enum class FailureSeverity
{
    Warning,    /// Something could not be done; the program carries on
    Critical,   /// As Warning, shown as an error
    Information /// As Warning, shown as information
};

/**
 *
 * Code outside gui/ (io/, project/, surfacing/) reports a failure, such as a file that cannot be
 * opened, through reportFailure(); MainWindow sets the handler that shows it, as SPIERSedit's failure
 * reports are shown. With no handler set (the unit tests), or off the GUI thread, it is only logged.
 * @p isOverWindow false shows it with no parent window (the VAXML code's boxes always have).
 *
 **/
void reportFailure(FailureSeverity severity, const QString &title, const QString &message, bool isOverWindow = true);

/// Sets the handler reportFailure() calls on the GUI thread; an empty one removes it
void setFailureHandler(const std::function<void(FailureSeverity severity, const QString &title, const QString &message, bool isOverWindow)> &handler);

#endif // FAILUREREPORT_H
