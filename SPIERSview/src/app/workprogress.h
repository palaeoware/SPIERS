/**
 * @file
 * Header: Work Progress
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

#ifndef WORKPROGRESS_H
#define WORKPROGRESS_H

#include <QString>

/**
 *
 * How long work (reading and writing files, surfacing, filtering, exporting)
 * shows its progress and keeps the window responsive, without knowing the
 * window that shows it: the two bars and labels at the foot of SPIERSview's
 * window (MainWindow's). Passed in as a WorkProgress & to whatever reports
 * progress, as SPIERSedit's WorkProgress is; its name there too.
 *
 * ask() puts a question to the user, as SPIERSedit's does.
 *
 * keepResponsive() lets every event through, user input included: a command
 * or a live link message can run inside it. GUI thread only.
 *
 **/
class WorkProgress
{
public:
    virtual ~WorkProgress() = default;

    /// The label of the whole task (the upper bar)
    virtual void setOverallLabel(const QString &label) = 0;
    /// How far the whole task is, 0 to 100
    virtual void setOverallPercent(int percent) = 0;
    /// The label of the current step (the lower bar)
    virtual void setStepLabel(const QString &label) = 0;
    /// How far the current step is, 0 to 100
    virtual void setStepPercent(int percent) = 0;
    /// Lets every waiting event through, user input included
    virtual void keepResponsive() = 0;
    /// Asks the user @p text, titled @p title, with a warning icon: @p goOnButton or Cancel (the default); true for @p goOnButton
    virtual bool ask(const QString &title, const QString &text, const QString &goOnButton) = 0;
};

#endif // WORKPROGRESS_H
