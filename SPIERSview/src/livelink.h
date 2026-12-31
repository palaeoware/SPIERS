/**
 * @file
 * Header: Shows the model SPIERSedit is working on, as it changes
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

#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>

class LinkChannel;
class MainWindow;
class SPV;
class SVObject;

/**
 *
 * SPIERSview's end of the live link: SPIERSedit starts this program with the
 * link's name ("--link NAME"), sends the whole model as an SPV file, and then
 * the slices that change. Each message waits until the program is idle, and is
 * answered when it has been dealt with; SPIERSedit sends no more until then.
 *
 * When the link ends the model stays, as an ordinary one.
 *
 **/
class LiveLink : public QObject
{
    Q_OBJECT

public:
    explicit LiveLink(MainWindow *window);

    /// Connects to SPIERSedit; false if it is not there
    bool open(const QString &linkName);
    bool isLinked() const;

private:
    MainWindow *m_window;
    LinkChannel *m_channel = nullptr;
    QList<QPair<LinkMessage, QByteArray>> m_waiting; /// Messages not yet dealt with
    QTimer m_timer;         /// Tries again while the program is busy
    bool m_isWorking = false;
    quint32 m_model = 0;    /// The model shown, or 0
    SPV *m_piece = nullptr; /// Its piece: only compared with those in SPVs, as the user may have deleted it

    void work();
    bool isIdle() const;
    void ended();
    bool load(const LinkLoad &message);
    bool applySlices(const LinkSlices &message);
    void applyLooks(const LinkLooks &message);
    SVObject *linkedObject(int entry) const;
};

#endif // LIVELINK_H
