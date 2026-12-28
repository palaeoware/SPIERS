/**
 * @file
 * Header: Shared harness for the SPIERSedit characterisation tests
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

#ifndef TESTHARNESS_H
#define TESTHARNESS_H

#include "syntheticdataset.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <functional>

/// Slice cache compression level for the run (SPIERS_CACHE_COMPRESSION, default 0)
int cacheCompressionLevel();
/// Slice cache limit in Mb for the run (SPIERS_TEST_CACHE_MB, default 512; 0 keeps one slice, so reads go to disk)
int cacheMemoryMB();

class MainWindow;
class QWidget;

/**
 *
 * Answers modal dialogs while a test drives the real application code.
 *
 * SPIERSedit opens message boxes, file dialogs and its own dialogs from deep
 * inside the code under test. A timer polls QApplication::activeModalWidget()
 * (it also fires inside the nested event loop of exec()) and either passes the
 * dialog to the next queued one-shot handler or applies the default: message
 * boxes are logged and accepted, and any other modal dialog is logged as
 * unexpected and rejected so a test can never hang.
 *
 **/
class DialogResponder : public QObject
{
    Q_OBJECT

public:
    using Handler = std::function<bool(QWidget *)>;

    static DialogResponder *instance();

    /// Queue a one-shot handler; it returns true once it has dealt with the dialog
    void pushHandler(const Handler &handler);
    /// Queue an answer for the next QFileDialog: select @p path and accept
    void answerNextFileDialog(const QString &path);
    /// Drop queued handlers and clear the logs
    void reset();

    /// Every message box seen since the last reset, as "title: text"
    QStringList messages() const;
    /// Modal dialogs no handler expected, as "class: title"
    QStringList unexpectedDialogs() const;
    /// Number of queued handlers that have not run yet
    int pendingHandlers() const;

private slots:
    void poll();

private:
    explicit DialogResponder(QObject *parent = nullptr);

    QTimer m_timer;                         /// Polls for modal dialogs
    QList<Handler> m_handlers;              /// One-shot handlers, first in first out
    QStringList m_messages;                 /// Message box log
    QStringList m_unexpected;               /// Unexpected dialog log
    QPointer<QWidget> m_lastHandled;        /// Dialog already dealt with (avoids double handling)
};

/**
 *
 * Protects the developer's own SPIERSedit preferences.
 *
 * SPIERSedit stores preferences and the recent file list in
 * QSettings("Palaeoware", "SPIERSedit") (the registry on Windows), and several
 * code paths write it. The guard saves the current values to a backup file,
 * writes fixed test values, and restores the originals when the run ends. If an
 * earlier run crashed before restoring, its backup is restored first.
 *
 **/
class SettingsGuard
{
public:
    SettingsGuard();
    ~SettingsGuard();

    /// Put the developer's original preferences back (idempotent; also used by the exit guard)
    static void restoreOriginal();

private:
    static QString backupPath();
    static void restoreFrom(const QString &path);
};

/**
 *
 * Interrupts the next progress dialog that is shown, the way a user does:
 * once it is visible, an Escape key press or a close request (the title bar's
 * close button) is queued through the window system, so it arrives only if
 * the dialog's loop lets user input through.
 *
 **/
class ProgressInterrupter : public QObject
{
public:
    explicit ProgressInterrupter(bool closeButton = false);

    /// Whether the key press or close request has been sent
    bool sent() const;

private:
    QTimer m_timer;
    bool m_closeButton;
    bool m_sent = false;
};

/**
 *
 * Holds a file open so that nothing else can open it, until released or
 * destroyed (Windows only: elsewhere held() is false).
 *
 **/
class ExclusiveHold
{
public:
    explicit ExclusiveHold(const QString &path);
    ~ExclusiveHold();
    ExclusiveHold(const ExclusiveHold &) = delete;
    ExclusiveHold &operator=(const ExclusiveHold &) = delete;
    /// Whether the file is held
    bool held() const;
    /// Lets the file go
    void release();

private:
    void *m_handle = nullptr; /// The open file (a Windows HANDLE), or nullptr
};

/**
 *
 * Creates and drives one real, hidden-as-possible SPIERSedit MainWindow.
 *
 * All operations go through the same code the user interface runs (menu
 * slots, dialogs answered by DialogResponder, the slice spin box), so the
 * tests describe the behaviour of the application as it stands.
 *
 **/
class Harness
{
public:
    /// Build the MainWindow once per process; safe to call repeatedly
    static MainWindow *window();

    /// The menus and docks that were enabled when the window was built, before any project was open (object names)
    static QStringList enabledBeforeAnyProject();

    /// Root folder for this run's datasets (deleted at the end of the run)
    static QString workRoot();

    /// Fixed values for preferences that change on-disk or in-memory results
    static void applyDeterministicPreferences();

    /// Write the dataset into a fresh folder and create a project from it through File > New
    static bool createProject(const DatasetSpec &spec, int colMonoScale, QString *errorMessage);

    /// Open an existing .spe file through File > Open
    static bool openProject(const QString &speFile, QString *errorMessage);

    /// Save the open project through File > Save
    static void saveProject();

    /// Answer File > Import's two dialogs: the slice files @p files, then the new dataset's name @p name
    static void answerImportDialogs(const QStringList &files, const QString &name);

    /// Move to @p slice (0-based) through the slice position spin box
    static void gotoSlice(int slice);

    /// Full path of the open project's .spe file
    static QString settingsFile();

    /// Folder holding the open project's source images
    static QString projectRoot();

    /// Stop the undo and autosave timers, which would otherwise add undo steps at random moments
    static void stopBackgroundTimers();

    /// Let pending events and deferred deletes run
    static void processEvents(int milliseconds = 0);

    /// End a brush stroke the way the editor does: a mouse release on the slice scene, which zeroes the stroke buffer
    static void endStroke();

    /// Give every mask and segment after the first a fixed colour (new ones get colours from an unseedable generator)
    static void fixRandomColours();

    /// Select every slice in the slice selector (generation acts on the selection)
    static void selectAllSlices();

    /// Pick generation tab @p tab (0 linear, 2 range, 3 local contrast) and press Generate
    static void pressGenerate(int tab);

    /**
     *
     * Calls the main window's slot @p slot (no arguments), or the slot of
     * that name on one of its panels (a child whose class name ends in
     * "Panel"), directly. A slot found nowhere, or on more than one panel,
     * fails the test: a slot that moved is never skipped silently.
     *
     **/
    static bool invokeWindowSlot(const char *slot);

    /// Hash of the in-memory buffers of the current slice: every grey array image, the masks and the locks
    static QString currentSliceFingerprint();

    /// Wait until the 3D preview has no build thread running; false on timeout
    static bool waitForPreviewIdle(int timeoutMilliseconds);

    /// Fail-message text listing dialogs nobody expected (empty when there were none)
    static QString unexpectedDialogReport();

    /// Remove the run's working folder
    static void cleanup();

    /// True once tests have finished normally (checked by the exit guard in main)
    static bool &finishedNormally();
};

#endif // TESTHARNESS_H
