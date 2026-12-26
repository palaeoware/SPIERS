/**
 * @file
 * Header: A progress dialog that appears only when GUI-thread work runs long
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

#ifndef SLOWWORKPROGRESS_H
#define SLOWWORKPROGRESS_H

#include <QElapsedTimer>
#include <QPointer>
#include <QString>

class QProgressDialog;

/**
 *
 * Progress for work done on the GUI thread that is usually quick but can be
 * slow, such as Undo of a 3D stroke whose slices must be read from disk.
 * Nothing is shown at first; once the work has run longer than
 * GuiState::slowWorkShowAfterMs() (1 s), the next setProgress() shows a
 * progress dialog with no Cancel or close button (the work cannot stop half
 * way) and a wait cursor, which go when the object is destroyed.
 *
 * While the dialog shows, setProgress() processes events other than user
 * input so it is painted; keys and clicks wait until the work is done. The
 * dialog is not modal on purpose: QProgressDialog::setValue() on a modal
 * dialog processes user input too. Timers still fire: the caller must pause
 * them (GuiState::setTimersPaused()) around the work.
 *
 * One inside another (a 3D stroke's Undo inside a Restore of several steps)
 * shows no dialog of its own: its setProgress() keeps the outer one painted,
 * and shows it if the work has now run long enough.
 *
 **/
class SlowWorkProgress
{
public:
    SlowWorkProgress(const QString &label, int total);
    ~SlowWorkProgress();
    SlowWorkProgress(const SlowWorkProgress &) = delete;
    SlowWorkProgress &operator=(const SlowWorkProgress &) = delete;

    /// @p done of the total are finished; show the dialog if the work has run long enough
    void setProgress(int done);
    /// The dialog is showing
    bool shown() const;

private:
    void showIfSlow();

    SlowWorkProgress *m_outer = nullptr;    /// The outermost progress, if this is inside one
    QElapsedTimer m_timer;                  /// Time since the work started
    QString m_label;                        /// What the work is
    int m_total = 0;                        /// Number of parts of the work
    int m_done = 0;                         /// Parts finished
    QPointer<QProgressDialog> m_dialog;     /// The dialog, once shown
};

#endif // SLOWWORKPROGRESS_H
