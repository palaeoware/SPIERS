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

#include "linkmessages.h"

#include <QDataStream>
#include <QIODevice>

namespace {

QDataStream &operator<<(QDataStream &out, const LinkEntry &entry)
{
    return out << entry.id << entry.object << entry.name << entry.key << entry.red << entry.green << entry.blue;
}

QDataStream &operator>>(QDataStream &in, LinkEntry &entry)
{
    return in >> entry.id >> entry.object >> entry.name >> entry.key >> entry.red >> entry.green >> entry.blue;
}

QDataStream &operator<<(QDataStream &out, const LinkSlice &slice)
{
    return out << slice.object << slice.slice << slice.data << slice.grid;
}

QDataStream &operator>>(QDataStream &in, LinkSlice &slice)
{
    return in >> slice.object >> slice.slice >> slice.data >> slice.grid;
}

template <typename Item> void writeList(QDataStream &out, const QList<Item> &items)
{
    out << static_cast<quint32>(items.count());
    for (const Item &item : items) out << item;
}

/// Stops at the end of the data whatever count it claims, so a bad count cannot fill the memory
template <typename Item> void readList(QDataStream &in, QList<Item> *items)
{
    quint32 count = 0;
    in >> count;
    items->clear();
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; i++)
    {
        Item item;
        in >> item;
        items->append(item);
    }
}

template <typename Writer> QByteArray written(const Writer &write)
{
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out.setByteOrder(QDataStream::LittleEndian);
    write(out);
    return bytes;
}

/// False if there is too little data, or some is left over
template <typename Reader> bool isRead(const QByteArray &bytes, const Reader &read)
{
    QDataStream in(bytes);
    in.setVersion(QDataStream::Qt_6_0);
    in.setByteOrder(QDataStream::LittleEndian);
    read(in);
    return in.status() == QDataStream::Ok && in.atEnd();
}

}

QByteArray LinkHello::toBytes() const
{
    return written([this](QDataStream &out) { out << protocol << program; });
}

bool LinkHello::fromBytes(const QByteArray &bytes)
{
    return isRead(bytes, [this](QDataStream &in) { in >> protocol >> program; });
}

QByteArray LinkLoad::toBytes() const
{
    return written([this](QDataStream &out)
    {
        out << model << path << title << bringForward;
        writeList(out, entries);
    });
}

bool LinkLoad::fromBytes(const QByteArray &bytes)
{
    return isRead(bytes, [this](QDataStream &in)
    {
        in >> model >> path >> title >> bringForward;
        readList(in, &entries);
    });
}

QByteArray LinkSlices::toBytes() const
{
    return written([this](QDataStream &out)
    {
        out << model;
        writeList(out, slices);
    });
}

bool LinkSlices::fromBytes(const QByteArray &bytes)
{
    return isRead(bytes, [this](QDataStream &in)
    {
        in >> model;
        readList(in, &slices);
    });
}

QByteArray LinkLooks::toBytes() const
{
    return written([this](QDataStream &out)
    {
        out << model;
        writeList(out, entries);
    });
}

bool LinkLooks::fromBytes(const QByteArray &bytes)
{
    return isRead(bytes, [this](QDataStream &in)
    {
        in >> model;
        readList(in, &entries);
    });
}

QByteArray LinkDone::toBytes() const
{
    return written([this](QDataStream &out) { out << model << isDone << problem; });
}

bool LinkDone::fromBytes(const QByteArray &bytes)
{
    return isRead(bytes, [this](QDataStream &in) { in >> model >> isDone >> problem; });
}
