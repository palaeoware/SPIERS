/**
 * @file
 * Header: Keeps a SPIERSview window up to date with the open project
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

#ifndef LIVELINK_H
#define LIVELINK_H

#include "../SPIERScommon/src/linkmessages.h"
#include "io/outputmodel.h"

#include <QElapsedTimer>
#include <QLocalServer>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QThread>
#include <QTimer>

#include <functional>
#include <memory>

class LinkChannel;
class MainWindow;

/**
 *
 * SPIERSedit's end of the live link ("View in SPIERSview", F12): starts
 * SPIERSview, sends it the output objects as an SPV file, and then each slice
 * as it changes, until either program closes or another project is opened.
 *
 * A timer looks for changes while no stroke or other work is going on. A
 * change of what the output is made of (objects, settings, slices) exports
 * the whole again; anything else sends slices. Those are read here and worked
 * out by a thread that only ever sees copies. One message is sent at a time:
 * while SPIERSview is busy with it, further changes collect, each slice once.
 *
 **/
class LiveLink : public QObject
{
    Q_OBJECT

public:
    explicit LiveLink(MainWindow *window);
    ~LiveLink() override;

    bool isLinked() const;
    /// Exports the project and shows it in the linked SPIERSview, starting one if there is none
    void view();
    /// Ends the link, if there is one; SPIERSview keeps what it shows
    void end();
    /// Whether SPIERSview has everything up to now (tests)
    bool isUpToDate() const;
    /// Starts SPIERSview with the link's name; false if it cannot. Tests put their own in its place.
    std::function<bool(const QString &linkName)> startViewer;
    /// Slices are sent in messages of about this size at most; tests lower it
    qsizetype messageBytes = 64 * 1024 * 1024;

protected:
    /// Notes when the user last did something
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    MainWindow *m_window;
    QTimer m_timer;
    std::unique_ptr<QLocalServer> m_server; /// Waits for SPIERSview to connect
    QElapsedTimer m_sinceStart;    /// Since SPIERSview was started
    LinkChannel *m_channel = nullptr;
    bool m_isGreeted = false;      /// SPIERSview has said hello
    bool m_isBusy = false;         /// Exporting or reading: a dialog may process events
    bool m_isAnswerAwaited = false;
    bool m_isLoadSent = false;     /// The message awaited is a whole model (SPIERSview is reading the file)

    quint32 m_modelNumber = 0;
    OutputModel m_model;           /// What the last export was made of
    QString m_file;                /// That export
    bool m_isLoadWaiting = false;  /// It has not been sent yet
    bool m_bringForward = false;   /// The user asked for it
    bool m_areLooksWaiting = false;
    OutputModel m_newBuild;        /// A different build, not exported yet
    QElapsedTimer m_sinceNewBuild; /// Since it last changed
    bool m_isNewBuildDeclined = false; /// The user stopped its export
    QElapsedTimer m_sinceInput;    /// Since the mouse or keyboard was last used
    bool m_isExportWanted = false; /// F12 while SPIERSview was reading the file

    QSet<int> m_toCompose;         /// Output slices changed and not worked out again
    int m_composing = -1;          /// The one the thread is at, or -1
    QMap<int, QList<ComposedSlice>> m_ready; /// Worked out and not sent: each object's, by output slice
    QThread m_thread;
    QObject *m_worker;             /// Lives on that thread

    void look();
    bool isEditorBusy() const;
    bool exportModel(bool isAsked);
    void composeNext(Project &project);
    void composed(quint32 modelNumber, int slice, const QList<ComposedSlice> &slices);
    void sendNext();
    void send(LinkMessage kind, const QByteArray &payload);
    void connected();
    void received(LinkMessage kind, const QByteArray &payload);
    void forgetChanges();
    QList<LinkEntry> entries() const;
};

#endif // LIVELINK_H
