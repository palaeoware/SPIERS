/**
 * @file
 * Header: Undo history panel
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

#ifndef UNDOHISTORYPANEL_H
#define UNDOHISTORYPANEL_H

#include <QDateTime>
#include <QList>
#include <QSharedPointer>
#include <QString>
#include <QTimer>
#include <QWidget>

class MainWindow;
class Project;
class ProjectUndoHistory;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QProgressBar;
class QPushButton;
class UndoEvent;

/**
 *
 * The Undo History panel: the steps of the open project's undo history,
 * oldest at the top, then the steps that can be redone (greyed). Each row
 * is one press of Undo or Redo (a slice change and the step it starts share
 * a row, as Undo and Redo treat them). Restoring an undo row undoes it and
 * every later change; restoring a redo row redoes every change up to and
 * including it. Below the list: the number of steps, the memory they use
 * against the undo memory limit, and Clear History.
 *
 * The panel keeps no undo steps alive: it rebuilds its rows from the
 * project's history whenever ProjectUndoHistory::revision() changes, and a
 * row names its step only by address, looked up again when restored.
 *
 **/
class UndoHistoryPanel : public QWidget
{
    Q_OBJECT

public:
    /// One row of the panel
    struct Row
    {
        enum class Kind
        {
            Start,  /// The oldest state kept: cannot be undone
            Undo,   /// A change that can be undone
            Redo    /// A change that can be redone
        };
        Kind kind = Kind::Start;
        QString label;                  /// What the change was
        int slice = -1;                 /// The slice it was made on (0-based)
        QDateTime created;              /// When the step was made
        qint64 bytes = 0;               /// Memory the row's steps use
        const UndoEvent *target = nullptr; /// The step that is current once the row is restored (null for Start)
        bool current = false;           /// The row of the current state
    };

    explicit UndoHistoryPanel(MainWindow *mainWindow, QWidget *parent = nullptr);

    /// The rows for @p history, in the order shown (oldest first, then the redo steps)
    static QList<Row> rows(const ProjectUndoHistory &history);

    /// Rebuilds the list and the summary now (otherwise done when the history changes)
    void refresh();

    /// Restores row @p index of the list (what the Restore button does for the selected row)
    bool restoreRow(int index);

    QListWidget *list() const;          /// For the tests
    QPushButton *restoreButton() const; /// For the tests
    QPushButton *clearButton() const;   /// For the tests
    QString summaryText() const;        /// The step counts and memory lines, for the tests

protected:
    void changeEvent(QEvent *event) override;

private slots:
    void refreshIfChanged();
    void restoreSelected();
    void clearHistory();
    void showContextMenu(const QPoint &position);
    void updateRestoreButton();

private:
    void rebuild();

    MainWindow *m_mainWindow;           /// Does the undoing and redoing
    QListWidget *m_list;                /// One item per row
    QLabel *m_stepsLabel;               /// Number of undo and redo steps
    QLabel *m_memoryLabel;              /// Memory used, the limit and what remains
    QProgressBar *m_memoryBar;          /// Memory used against the limit
    QPushButton *m_restoreButton;       /// Restores the selected row
    QPushButton *m_clearButton;         /// Clear History
    QTimer m_refreshTimer;              /// Checks for changes to the history while the panel is shown
    QList<Row> m_rows;                  /// The rows shown, in list order
    QWeakPointer<Project> m_shownProject; /// The project the rows were built from (weak: a new project can reuse its address)
    quint64 m_shownRevision = 0;        /// Its history's revision then
    qint64 m_shownLimit = -1;           /// The undo memory limit then
};

#endif // UNDOHISTORYPANEL_H
