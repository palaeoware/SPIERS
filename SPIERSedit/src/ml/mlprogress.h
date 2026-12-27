/**
 * @file
 * Header: MLProgress, how machine-learning work reports its progress and asks whether to stop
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

#ifndef MLPROGRESS_H
#define MLPROGRESS_H

#include <QString>

/**
 *
 * What shows machine-learning progress to the user (the GUI's
 * MLUpdateBlockingDialog): told when work starts and ends, given its texts,
 * and asked whether the user wants it stopped.
 *
 **/
class MLProgressListener
{
public:
    virtual ~MLProgressListener() = default;

    /// Work starts: show @p highLevelText and @p detailText under @p windowTitle
    virtual void show(const QString &highLevelText, const QString &detailText, const QString &windowTitle) = 0;
    /// The stage of the work
    virtual void setHighLevelText(const QString &text) = 0;
    /// The step within the stage
    virtual void setDetailText(const QString &text) = 0;
    /// Work has ended
    virtual void hide() = 0;
    /// True once the user has asked for the work to stop
    virtual bool isCancelled() const = 0;
};

/**
 *
 * How machine-learning work (ml/) reports its progress, without knowing who
 * shows it: each call is passed to the listener the main window sets at
 * start (setListener()). With no listener the calls do nothing and
 * isCancelled() is false. GUI thread only, as the dialog is.
 *
 **/
class MLProgress
{
public:
    /// Sets who shows the progress (nullptr: nobody); not owned
    static void setListener(MLProgressListener *listener);

    /// Work starts: shows @p highLevelText and @p detailText under @p windowTitle
    static void show(const QString &highLevelText, const QString &detailText = QString(), const QString &windowTitle = QStringLiteral("Working"));
    /// The stage of the work
    static void setHighLevelText(const QString &text);
    /// The step within the stage
    static void setDetailText(const QString &text);
    /// Work has ended
    static void hide();
    /// True once the user has asked for the work to stop (false with no listener)
    static bool isCancelled();

private:
    static MLProgressListener *s_listener;  /// Shows the progress; set by the main window
};

#endif // MLPROGRESS_H
