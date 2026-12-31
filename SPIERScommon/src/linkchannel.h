/**
 * @file
 * Header: Whole messages over a local connection between two programs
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

#ifndef LINKCHANNEL_H
#define LINKCHANNEL_H

#include "linkmessages.h"

#include <QByteArray>
#include <QObject>

class QLocalSocket;

/**
 *
 * One end of the live link between SPIERSedit and SPIERSview: sends and
 * receives whole messages over a local socket. Each goes as a mark, its kind
 * and its length (four bytes each, little endian), then its bytes. Anything
 * else closes the connection.
 *
 **/
class LinkChannel : public QObject
{
    Q_OBJECT

public:
    /// Longest message taken (1 GB)
    static constexpr quint32 MAX_MESSAGE_BYTES = 1u << 30;

    /// Takes over @p socket, which is connected
    explicit LinkChannel(QLocalSocket *socket, QObject *parent = nullptr);
    ~LinkChannel() override;

    bool isOpen() const;
    /// Sends a message; it leaves in the background. False if the link is closed or the message too long.
    bool send(LinkMessage kind, const QByteArray &payload);
    /// Closes the connection once what was sent has gone; closed() does not follow
    void close();

signals:
    void received(LinkMessage kind, const QByteArray &payload);
    /// The other end has gone, or sent something that is not a message. Comes once.
    void closed();

private:
    QLocalSocket *m_socket;
    QByteArray m_buffer;        /// Received, but not yet a whole message
    bool m_isOpen = true;
    bool m_isTakingApart = false; /// readAvailable() is at work (a receiver may process events)

    void readAvailable();
    void end();
};

#endif // LINKCHANNEL_H
