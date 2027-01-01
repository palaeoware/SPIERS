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

#include "linkchannel.h"

#include <QLocalSocket>
#include <QPointer>
#include <QtEndian>

namespace {

constexpr quint32 MESSAGE_MARK = 0x4B4C5053; /// "SPLK"
constexpr int HEADER_BYTES = 12;

}

LinkChannel::LinkChannel(QLocalSocket *socket, QObject *parent)
    : QObject(parent), m_socket(socket)
{
    m_socket->setParent(this);
    connect(m_socket, &QLocalSocket::readyRead, this, &LinkChannel::readAvailable);
    connect(m_socket, &QLocalSocket::disconnected, this, &LinkChannel::end);
    // What came before this object was made has had its signals already
    QMetaObject::invokeMethod(this, [this]
    {
        readAvailable();
        if (m_socket->state() == QLocalSocket::UnconnectedState) end();
    }, Qt::QueuedConnection);
}

LinkChannel::~LinkChannel()
{
    m_isOpen = false;
    m_socket->disconnect(this);
}

bool LinkChannel::isOpen() const
{
    return m_isOpen;
}

bool LinkChannel::send(LinkMessage kind, const QByteArray &payload)
{
    if (!m_isOpen || payload.size() > static_cast<qsizetype>(MAX_MESSAGE_BYTES)) return false;
    uchar header[HEADER_BYTES];
    qToLittleEndian<quint32>(MESSAGE_MARK, header);
    qToLittleEndian<quint32>(static_cast<quint32>(kind), header + 4);
    qToLittleEndian<quint32>(static_cast<quint32>(payload.size()), header + 8);
    m_socket->write(reinterpret_cast<const char *>(header), HEADER_BYTES);
    m_socket->write(payload);
    return m_isOpen; // a write can find the connection gone
}

void LinkChannel::close()
{
    if (!m_isOpen) return;
    m_isOpen = false;
    m_socket->flush();
    m_socket->disconnectFromServer();
}

void LinkChannel::readAvailable()
{
    m_buffer += m_socket->readAll();
    if (m_isTakingApart) return; // the call below on the stack goes on with it
    m_isTakingApart = true;
    const QPointer<LinkChannel> alive(this);
    while (m_isOpen && m_buffer.size() >= HEADER_BYTES)
    {
        const uchar *header = reinterpret_cast<const uchar *>(m_buffer.constData());
        const quint32 length = qFromLittleEndian<quint32>(header + 8);
        if (qFromLittleEndian<quint32>(header) != MESSAGE_MARK || length > MAX_MESSAGE_BYTES)
        {
            end();
            return;
        }
        const LinkMessage kind = static_cast<LinkMessage>(qFromLittleEndian<quint32>(header + 4));
        const qsizetype whole = HEADER_BYTES + static_cast<qsizetype>(length);
        if (m_buffer.size() < whole)
        {
            m_buffer.reserve(whole);
            break;
        }
        const QByteArray payload = m_buffer.mid(HEADER_BYTES, length);
        m_buffer.remove(0, whole);
        emit received(kind, payload);
        if (!alive) return; // the receiver deleted this
    }
    m_isTakingApart = false;
}

void LinkChannel::end()
{
    if (!m_isOpen) return;
    // Whole messages that came just before the other end closed still count
    if (m_socket->state() == QLocalSocket::UnconnectedState && m_socket->bytesAvailable() > 0 && !m_isTakingApart)
    {
        const QPointer<LinkChannel> alive(this);
        readAvailable();
        if (!alive || !m_isOpen) return;
    }
    m_isOpen = false;
    m_buffer.clear();
    m_socket->abort();
    emit closed();
}
