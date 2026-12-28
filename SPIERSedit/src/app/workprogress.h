/**
 * @file
 * Header: How long work shows its progress, and how it is stopped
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

#include <QScopeGuard>
#include <QString>

#include <functional>

/**
 *
 * The buttons of a question asked during work (WorkProgress::ask()).
 *
 **/
enum class WorkQuestion
{
    YesNo,   /// Yes and No; Yes is the answer that goes on
    OkCancel /// OK and Cancel; OK is the answer that goes on
};

/**
 *
 * How long work on the GUI thread (copying, generating, recompressing, the
 * 3D brush) shows its progress, asks its questions and learns that the user
 * wants it to stop, without knowing the window that shows it. The GUI's is
 * ProgressDialog. Work that can stop part-way passes cancellable to begin()
 * and calls stopRequested() once a slice or file is done, stopping only
 * where the project is whole.
 *
 **/
class WorkProgress
{
public:
    virtual ~WorkProgress() = default;

    /// Starts work titled @p title; @p cancellable: the user may ask it to stop; @p visible: show the progress
    virtual void begin(const QString &title, bool cancellable, bool visible = true) = 0;
    /// The number of steps the work has
    virtual void setSteps(int steps) = 0;
    /// The step the work has reached
    virtual void setStep(int step) = 0;
    /// Keeps the progress shown up to date; user input waits until the work is done
    virtual void keepPainted() = 0;
    /// Lets every event through (the user's stop request among them) and says whether the user asked to stop
    virtual bool stopRequested() = 0;
    /// Whether the user asked to stop, as last seen by stopRequested()
    virtual bool stopWasRequested() const = 0;
    /// The work is done: the progress goes
    virtual void end() = 0;
    /// Asks the user @p text, titled @p title; true for the answer that goes on (Yes, OK)
    virtual bool ask(const QString &title, const QString &text, WorkQuestion buttons) = 0;
};

/**
 *
 * Pauses the undo, autosave and screen update timers until the returned guard
 * goes: work that lets every event through (WorkProgress::stopRequested())
 * must not have them save or redraw half-done state.
 *
 **/
[[nodiscard]] QScopeGuard<std::function<void()>> pauseTimersForWork();

#endif // WORKPROGRESS_H
