/**
 * @file
 * Header: What SPIERSedit and SPIERSview say to each other over a live link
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

#ifndef LINKMESSAGES_H
#define LINKMESSAGES_H

#include <QByteArray>
#include <QList>
#include <QString>

/// Changes whenever a message changes: both programs must have the same
constexpr quint32 LINK_PROTOCOL_VERSION = 1;

/// The kinds of message. The values are sent: do not change or reorder them.
enum class LinkMessage : quint32
{
    Hello = 1,  /// SPIERSview, once connected: LinkHello
    Load = 2,   /// SPIERSedit: open a whole new model: LinkLoad
    Slices = 3, /// SPIERSedit: slices of the model that changed: LinkSlices
    Looks = 4,  /// SPIERSedit: new names, keys and colours: LinkLooks
    Done = 5    /// SPIERSview: the last message has been dealt with: LinkDone
};

struct LinkHello
{
    quint32 protocol = LINK_PROTOCOL_VERSION;
    QString program; /// Name and version

    QByteArray toBytes() const;
    bool fromBytes(const QByteArray &bytes);
};

/// An object or group of the model, in the order of the list at the end of its SPV file
struct LinkEntry
{
    qint32 id = 0;       /// SPIERSedit's number for it: the same from one model to the next
    qint32 object = -1;  /// Its number among the objects with voxels, or -1 for a group
    QString name;
    quint8 key = 0;      /// 0: none
    quint8 red = 0;
    quint8 green = 0;
    quint8 blue = 0;
};

struct LinkLoad
{
    quint32 model = 0;      /// Counts up; slices are for one model only
    QString path;           /// Its SPV file
    QString title;          /// What to call it
    bool bringForward = false; /// Bring the window to the front
    QList<LinkEntry> entries;

    QByteArray toBytes() const;
    bool fromBytes(const QByteArray &bytes);
};

struct LinkSlice
{
    qint32 object = 0;  /// The object's number in the file
    qint32 slice = 0;   /// 1 for the first slice of the file
    QByteArray data;    /// The voxels as in the file (zlib, without a length in front); empty if there are none
    QByteArray grid;    /// The squares that hold voxels, as in the file; empty with the data
};

struct LinkSlices
{
    quint32 model = 0;
    QList<LinkSlice> slices;

    QByteArray toBytes() const;
    bool fromBytes(const QByteArray &bytes);
};

struct LinkLooks
{
    quint32 model = 0;
    QList<LinkEntry> entries;

    QByteArray toBytes() const;
    bool fromBytes(const QByteArray &bytes);
};

struct LinkDone
{
    quint32 model = 0;
    bool isDone = false; /// False: it could not be done
    QString problem;     /// Why not

    QByteArray toBytes() const;
    bool fromBytes(const QByteArray &bytes);
};

#endif // LINKMESSAGES_H
