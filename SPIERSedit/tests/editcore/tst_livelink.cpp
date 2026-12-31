/**
 * @file
 * Header: Tests of the live link to SPIERSview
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


#include "../SPIERScommon/src/linkchannel.h"
#include "app/globals.h"
#include "app/guistate.h"
#include "editcoretests.h"
#include "gui/dialogs/exportspvdialog.h"
#include "gui/mainwindow/livelink.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/paintbrush.h"
#include "io/exportspv.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "testharness.h"

#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <memory>
#include <utility>

namespace {

/// A slice as SPIERSview holds it: without qCompress()'s length; both empty if it is blank
struct HeldSlice
{
    QByteArray data;
    QByteArray grid;

    bool operator==(const HeldSlice &other) const
    {
        return data == other.data && grid == other.grid;
    }
};

using HeldModel = QList<QList<HeldSlice>>; /// Each object's slices

/// The slices in a file of the current exporter; empty if it is not laid out as expected
HeldModel readSpv(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_4_4);
    in.setByteOrder(QDataStream::LittleEndian);
    double number;
    int version;
    int width;
    int height;
    int depth;
    int count;
    in >> number >> version >> number >> number >> number >> number >> width >> height >> depth >> count;
    in.skipRawData(402 * 5 + depth * 8);
    HeldModel model;
    for (int object = 0; object < count && in.status() == QDataStream::Ok; object++)
    {
        int sliceCount;
        in >> sliceCount;
        if (sliceCount != depth - 2) return {};
        QList<HeldSlice> slices;
        for (int i = 0; i < sliceCount; i++)
        {
            HeldSlice slice;
            int size;
            in >> size;
            if (size >= 0)
            {
                slice.data.resize(size);
                in.readRawData(slice.data.data(), size);
                slice.grid.resize((width / GRID_SCALE + 1) * (height / GRID_SCALE + 1));
                in.readRawData(slice.grid.data(), static_cast<int>(slice.grid.size()));
            }
            slices.append(slice);
        }
        int triangles;
        in >> triangles;
        if (triangles != 0) return {};
        model.append(slices);
    }
    return in.status() == QDataStream::Ok ? model : HeldModel();
}

/// Stands in for SPIERSview: opens the models it is sent and puts changed slices into them
class StandInViewer : public QObject
{
public:
    HeldModel held;
    QList<LinkEntry> entries;
    int loads = 0;
    int looks = 0;
    int sliceMessages = 0;
    int slicesReceived = 0;       /// Of any object
    int mostUnanswered = 0;
    bool isHoldingAnswers = false;
    bool refuses = false;         /// Answers that it could not
    bool wasEnded = false;
    bool lastBroughtForward = false;
    quint32 protocol = LINK_PROTOCOL_VERSION;
    QStringList problems;

    void connectTo(const QString &name)
    {
        QLocalSocket *socket = new QLocalSocket;
        connect(socket, &QLocalSocket::connected, this, [this, socket]
        {
            m_channel = new LinkChannel(socket, this);
            connect(m_channel, &LinkChannel::received, this, [this](LinkMessage kind, const QByteArray &payload) { receive(kind, payload); });
            connect(m_channel, &LinkChannel::closed, this, [this] { wasEnded = true; });
            LinkHello hello;
            hello.protocol = protocol;
            hello.program = QStringLiteral("stand-in");
            m_channel->send(LinkMessage::Hello, hello.toBytes());
        });
        socket->connectToServer(name);
    }

    void leave()
    {
        m_channel->close();
    }

    void answerHeld()
    {
        isHoldingAnswers = false;
        if (m_unanswered > 0) answer();
    }

private:
    LinkChannel *m_channel = nullptr;
    quint32 m_model = 0;
    int m_unanswered = 0;

    void receive(LinkMessage kind, const QByteArray &payload)
    {
        mostUnanswered = qMax(mostUnanswered, ++m_unanswered);
        if (kind == LinkMessage::Load)
        {
            LinkLoad load;
            if (!load.fromBytes(payload)) problems << QStringLiteral("load not understood");
            loads++;
            m_model = load.model;
            entries = load.entries;
            lastBroughtForward = load.bringForward;
            held = readSpv(load.path);
            if (held.isEmpty()) problems << QStringLiteral("no model in ") + load.path;
        }
        else if (kind == LinkMessage::Slices)
        {
            LinkSlices slices;
            if (!slices.fromBytes(payload)) problems << QStringLiteral("slices not understood");
            if (slices.model != m_model) problems << QStringLiteral("slices of another model");
            sliceMessages++;
            for (const LinkSlice &slice : slices.slices)
            {
                slicesReceived++;
                if (slice.object < 0 || slice.object >= held.count() || slice.slice < 1 || slice.slice > held.at(slice.object).count())
                {
                    problems << QStringLiteral("no object %1 slice %2").arg(slice.object).arg(slice.slice);
                    continue;
                }
                held[slice.object][slice.slice - 1] = HeldSlice{slice.data, slice.grid};
            }
        }
        else if (kind == LinkMessage::Looks)
        {
            LinkLooks message;
            if (!message.fromBytes(payload)) problems << QStringLiteral("looks not understood");
            looks++;
            entries = message.entries;
        }
        else problems << QStringLiteral("unexpected message %1").arg(static_cast<int>(kind));
        if (!isHoldingAnswers) answer();
    }

    void answer()
    {
        m_unanswered--;
        LinkDone done;
        done.model = m_model;
        done.isDone = !refuses;
        m_channel->send(LinkMessage::Done, done.toBytes());
    }
};

std::unique_ptr<StandInViewer> s_viewer;
int s_viewersStarted = 0;

LiveLink *link()
{
    return Harness::window()->liveLink();
}

/// Every start of SPIERSview makes a new stand-in, prepared by @p prepare
void useStandIn(const std::function<void(StandInViewer &)> &prepare = nullptr)
{
    link()->startViewer = [prepare](const QString &name)
    {
        s_viewersStarted++;
        s_viewer = std::make_unique<StandInViewer>();
        if (prepare) prepare(*s_viewer);
        s_viewer->connectTo(name);
        return true;
    };
}

void pressF12()
{
    Harness::invokeWindowSlot("on_actionViewInSPIERSview_triggered");
}

/// Long enough for the link to have looked for changes, then until SPIERSview has them all
bool settle()
{
    Harness::processEvents(400);
    return QTest::qWaitFor([] { return link()->isUpToDate(); }, 20000);
}

/// Everything made again from the project as it is now, by the exporter
HeldModel freshExport()
{
    const ProjectPtr project = requireProject();
    const QString path = Harness::projectRoot() + QStringLiteral("/fresh.spv");
    project->resetFilesDirty(); // or it would keep slices from earlier exports
    ExportSPVDialog dialog;
    ExportSPV exporter(dialog);
    if (!exporter.writeTo(*project, path, false)) return {};
    return readSpv(path);
}

/// What differs between SPIERSview's model and a fresh export; empty if nothing
QString differences()
{
    const HeldModel fresh = freshExport();
    const HeldModel &held = s_viewer->held;
    if (fresh.isEmpty()) return QStringLiteral("no fresh export");
    if (fresh.count() != held.count()) return QStringLiteral("%1 objects, not %2").arg(held.count()).arg(fresh.count());
    QStringList lines = s_viewer->problems;
    for (int object = 0; object < fresh.count(); object++)
    {
        for (int slice = 0; slice < fresh.at(object).count(); slice++)
        {
            if (slice >= held.at(object).count() || !(held.at(object).at(slice) == fresh.at(object).at(slice)))
            {
                lines << QStringLiteral("object %1 slice %2").arg(object).arg(slice + 1);
            }
        }
    }
    return lines.join(QStringLiteral("; "));
}

void setDownsampling(int xy, int z, bool mirror)
{
    const ProjectPtr project = requireProject();
    project->updateOutputSettings([=](ProjectOutputSettings &settings)
    {
        settings.xyDownsample = xy;
        settings.zDownsample = z;
        settings.mirroring = mirror;
    });
    project->resetFilesDirty();
}

/// A pair of connected sockets
struct SocketPair
{
    QLocalServer server;
    QLocalSocket *first = new QLocalSocket;
    QLocalSocket *second = nullptr;

    bool open()
    {
        if (!server.listen(QStringLiteral("spiers-test-") + QUuid::createUuid().toString(QUuid::WithoutBraces))) return false;
        first->connectToServer(server.serverName());
        if (!first->waitForConnected(5000)) return false;
        if (!server.hasPendingConnections() && !server.waitForNewConnection(5000)) return false;
        second = server.nextPendingConnection();
        second->setParent(nullptr);
        return true;
    }
};

/// The bytes a channel sends for a message
QByteArray frameOf(LinkMessage kind, const QByteArray &payload)
{
    SocketPair pair;
    if (!pair.open()) return {};
    LinkChannel channel(pair.first);
    channel.send(kind, payload);
    QByteArray bytes;
    const bool isWhole = QTest::qWaitFor([&]
    {
        bytes += pair.second->readAll();
        return bytes.size() >= payload.size() + 12;
    }, 5000);
    delete pair.second;
    return isWhole ? bytes : QByteArray();
}

}

void TestLiveLink::initTestCase()
{
    Harness::window();
}

void TestLiveLink::init()
{
    // The mask and segment of each test are its own
    DatasetSpec spec;
    spec.name = QStringLiteral("livelink_%1").arg(m_projects++);
    spec.slices = 12;
    spec.seed = 77;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    Harness::pressGenerate(0);
    Harness::invokeWindowSlot("on_maskAdd_pressed");
    Harness::fixRandomColours();
    requireProject()->setSelectedMask(1);
    guiState().brush().resize(10, PaintBrush::Shape::Square, 0);
    Harness::gotoSlice(4);
    guiState().brush().mask(40, 40, 1);
    Harness::endStroke();
    Harness::gotoSlice(0);
    s_viewersStarted = 0;
    useStandIn();
    DialogResponder::instance()->reset();
}

void TestLiveLink::cleanup()
{
    link()->end();
    s_viewer.reset();
    const int unguarded = Project::unguardedPixelAccesses();
    Project::resetUnguardedPixelAccesses();
    QCOMPARE(unguarded, 0);
    QVERIFY2(Harness::unexpectedDialogReport().isEmpty(), qPrintable(Harness::unexpectedDialogReport()));
    DialogResponder::instance()->reset();
}

/// After strokes, undo and redo on several slices SPIERSview holds what an export would make, and was sent the changed slices only
void TestLiveLink::editsArrive_data()
{
    QTest::addColumn<int>("xy");
    QTest::addColumn<int>("z");
    QTest::addColumn<bool>("mirror");
    QTest::newRow("full size") << 1 << 1 << false;
    QTest::newRow("downsampled by 2") << 2 << 2 << false;
    QTest::newRow("downsampled by 3 along the stack, mirrored") << 1 << 3 << true;
}

void TestLiveLink::editsArrive()
{
    QFETCH(int, xy);
    QFETCH(int, z);
    QFETCH(bool, mirror);
    setDownsampling(xy, z, mirror);

    pressF12();
    QVERIFY(settle());
    QVERIFY(s_viewer->lastBroughtForward);
    QCOMPARE(differences(), QString());
    QCOMPARE(s_viewer->slicesReceived, 0);

    for (int slice : {0, 5, 11})
    {
        Harness::gotoSlice(slice);
        guiState().brush().mask(60, 30, 1);
        Harness::endStroke();
        QVERIFY(settle()); // before leaving the slice
        QCOMPARE(differences(), QString());
    }
    QCOMPARE(s_viewer->slicesReceived, 3 * static_cast<int>(s_viewer->held.count()));

    guiState().brush().segment(20, 50, 255);
    Harness::endStroke();
    QVERIFY(settle());
    QCOMPARE(differences(), QString());

    const HeldModel painted = s_viewer->held;
    Harness::invokeWindowSlot("undo");
    QVERIFY(settle());
    QCOMPARE(differences(), QString());
    if (xy * z == 1) QVERIFY(s_viewer->held != painted); // downsampled, the patch may have been full already
    Harness::invokeWindowSlot("redo");
    QVERIFY(settle());
    QCOMPARE(differences(), QString());
    QVERIFY(s_viewer->held == painted);

    // Every slice at once
    Harness::selectAllSlices();
    requireProject()->segments()[0]->linPercent[0] = 90;
    Harness::pressGenerate(0);
    QVERIFY(settle());
    QCOMPARE(differences(), QString());
    QCOMPARE(s_viewer->loads, 1);
    QCOMPARE(s_viewer->mostUnanswered, 1);
}

/// While SPIERSview is busy nothing more is sent; then each changed slice comes once, as it is by then
void TestLiveLink::changesCollectWhileTheViewerIsBusy()
{
    pressF12();
    QVERIFY(settle());
    s_viewer->isHoldingAnswers = true;
    for (int round = 0; round < 3; round++)
    {
        for (int slice : {2, 3, 7})
        {
            Harness::gotoSlice(slice);
            guiState().brush().mask(20 + round * 15, 30, 1);
            Harness::endStroke();
            Harness::processEvents(300);
        }
    }
    QCOMPARE(s_viewer->mostUnanswered, 1);
    QCOMPARE(s_viewer->sliceMessages, 1);
    s_viewer->answerHeld();
    QVERIFY(settle());
    QCOMPARE(s_viewer->sliceMessages, 2);
    QCOMPARE(differences(), QString());
    QVERIFY(s_viewer->slicesReceived <= 4 * s_viewer->held.count());
}

/// Names and colours are sent on their own. Switching a segment off is no change to the model.
void TestLiveLink::looksAndActivation()
{
    pressF12();
    QVERIFY(settle());
    const HeldModel before = s_viewer->held;
    const ProjectPtr project = requireProject();
    project->outputObjects()[0]->name = QStringLiteral("Renamed");
    project->outputObjects()[0]->colour[0] = 12;
    QVERIFY(settle());
    QCOMPARE(s_viewer->looks, 1);
    QVERIFY(std::any_of(s_viewer->entries.cbegin(), s_viewer->entries.cend(), [](const LinkEntry &entry) { return entry.name.contains(QStringLiteral("Renamed")) && entry.red == 12; }));

    project->segments()[0]->activated = false;
    Harness::processEvents(1500);
    QVERIFY(settle());
    QCOMPARE(s_viewer->loads, 1);
    QVERIFY(s_viewer->held == before);
    Harness::gotoSlice(6);
    guiState().brush().mask(60, 30, 1);
    Harness::endStroke();
    QVERIFY(settle());
    project->segments()[0]->activated = true;
    QCOMPARE(s_viewer->loads, 1);
    QCOMPARE(differences(), QString());
}

/// A change to what the output is made of exports it again, without saving the project; F12 exports at once
void TestLiveLink::newBuildIsExported()
{
    pressF12();
    QVERIFY(settle());
    Harness::gotoSlice(3);
    const QByteArray saved = [] { QFile file(Harness::settingsFile()); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }();
    setDownsampling(2, 1, false);
    QVERIFY(settle());
    QCOMPARE(s_viewer->loads, 2);
    QVERIFY(!s_viewer->lastBroughtForward);
    QCOMPARE(differences(), QString());
    QFile file(Harness::settingsFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll() == saved);

    guiState().brush().mask(60, 30, 1);
    Harness::endStroke();
    pressF12();
    QVERIFY(settle());
    QCOMPARE(s_viewer->loads, 3);
    QVERIFY(s_viewer->lastBroughtForward);
    QCOMPARE(s_viewersStarted, 1);
    QCOMPARE(differences(), QString());
}

/// Many changed slices go in several messages, one at a time
void TestLiveLink::largeUpdatesAreSentInParts()
{
    pressF12();
    QVERIFY(settle());
    const qsizetype before = std::exchange(link()->messageBytes, 1);
    s_viewer->isHoldingAnswers = true;
    Harness::selectAllSlices();
    requireProject()->segments()[0]->linPercent[0] = 90;
    Harness::pressGenerate(0);
    Harness::processEvents(1500);
    QCOMPARE(s_viewer->sliceMessages, 1);
    s_viewer->answerHeld();
    const bool isSettled = settle();
    link()->messageBytes = before;
    QVERIFY(isSettled);
    QCOMPARE(s_viewer->sliceMessages, 12);
    QCOMPARE(s_viewer->mostUnanswered, 1);
    QCOMPARE(differences(), QString());
}

/// F12 while SPIERSview reads the file waits, as the file would be written under it
void TestLiveLink::exportWaitsForTheFile()
{
    useStandIn([](StandInViewer &viewer) { viewer.isHoldingAnswers = true; });
    pressF12();
    QTRY_COMPARE(s_viewer->loads, 1);
    const QString path = QFileInfo(Harness::settingsFile()).path() + QStringLiteral("/") + requireProject()->settingsFileName() + QStringLiteral("/temp.spv");
    QVERIFY2(QFile::exists(path), qPrintable(path));
    const QDateTime written = QFileInfo(path).lastModified();
    setDownsampling(2, 1, false);
    pressF12();
    Harness::processEvents(1500);
    QCOMPARE(QFileInfo(path).lastModified(), written);
    QCOMPARE(s_viewer->loads, 1);
    s_viewer->answerHeld();
    QVERIFY(settle());
    QCOMPARE(s_viewer->loads, 2);
    QCOMPARE(differences(), QString());
}

void TestLiveLink::linkEnds()
{
    // SPIERSview closes: F12 starts another
    pressF12();
    QVERIFY(settle());
    s_viewer->leave();
    QTRY_VERIFY(!link()->isLinked());
    guiState().brush().mask(60, 30, 1);
    Harness::endStroke();
    Harness::processEvents(400);
    pressF12();
    QVERIFY(settle());
    QCOMPARE(s_viewersStarted, 2);
    QCOMPARE(differences(), QString());

    // It cannot open the model
    s_viewer->refuses = true;
    pressF12();
    QTRY_VERIFY(!link()->isLinked());
    QTRY_VERIFY(s_viewer->wasEnded);

    // Another project is opened
    useStandIn();
    pressF12();
    QVERIFY(settle());
    DatasetSpec spec;
    spec.name = QStringLiteral("livelink_%1").arg(m_projects++);
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
    QVERIFY(!link()->isLinked());
    QTRY_VERIFY(s_viewer->wasEnded);
}

void TestLiveLink::otherVersionIsRefused()
{
    useStandIn([](StandInViewer &viewer) { viewer.protocol = LINK_PROTOCOL_VERSION + 1; });
    pressF12();
    QTRY_VERIFY(s_viewer->wasEnded);
    QVERIFY(!link()->isLinked());
    QCOMPARE(s_viewer->loads, 0);
    QVERIFY(DialogResponder::instance()->messages().join(QLatin1Char(' ')).contains(QStringLiteral("different version")));
    DialogResponder::instance()->reset();

    link()->startViewer = [](const QString &) { return false; };
    pressF12();
    QVERIFY(DialogResponder::instance()->messages().join(QLatin1Char(' ')).contains(QStringLiteral("could not be started")));
    DialogResponder::instance()->reset();
}

/// Messages come out whole however the bytes arrive, and anything else closes the channel
void TestLiveLink::channelKeepsMessagesWhole()
{
    const QByteArray big(3000000, 'x');
    const QByteArray one = frameOf(LinkMessage::Hello, QByteArray("abc"));
    const QByteArray two = frameOf(LinkMessage::Slices, big);
    const QByteArray empty = frameOf(LinkMessage::Done, QByteArray());
    QCOMPARE(one.size(), 15);
    QCOMPARE(two.size(), big.size() + 12);
    QCOMPARE(empty.size(), 12);

    // Byte by byte, then several at once
    {
        SocketPair pair;
        QVERIFY(pair.open());
        LinkChannel channel(pair.first);
        QList<QPair<LinkMessage, QByteArray>> got;
        connect(&channel, &LinkChannel::received, this, [&got](LinkMessage kind, const QByteArray &payload) { got.append(qMakePair(kind, payload)); });
        for (char byte : one)
        {
            pair.second->write(&byte, 1);
            pair.second->flush();
            QTest::qWait(1);
        }
        QTRY_COMPARE(got.count(), 1);
        pair.second->write(empty + two + one);
        QTRY_COMPARE(got.count(), 4);
        QCOMPARE(got.at(0).second, QByteArray("abc"));
        QCOMPARE(got.at(1).first, LinkMessage::Done);
        QVERIFY(got.at(1).second.isEmpty());
        QVERIFY(got.at(2).second == big);
        QCOMPARE(got.at(3).first, LinkMessage::Hello);
        delete pair.second;
    }

    // A wrong mark, a length past the limit, and an end part-way
    QByteArray badMark = one;
    badMark[0] = static_cast<char>(badMark.at(0) ^ 1);
    QByteArray tooLong = one;
    for (int i = 8; i < 12; i++) tooLong[i] = '\x7f';
    for (const QByteArray &bytes : {badMark, tooLong, two.left(1000)})
    {
        SocketPair pair;
        QVERIFY(pair.open());
        LinkChannel channel(pair.first);
        QSignalSpy received(&channel, &LinkChannel::received);
        QSignalSpy closed(&channel, &LinkChannel::closed);
        pair.second->write(bytes);
        pair.second->flush();
        if (bytes.size() == 1000)
        {
            QTest::qWait(50);
            QCOMPARE(closed.count(), 0);
            pair.second->disconnectFromServer();
        }
        QTRY_COMPARE(closed.count(), 1);
        QVERIFY(!channel.isOpen());
        QCOMPARE(received.count(), 0);
        delete pair.second;
    }
}

/// Every message reads back as it was written, and one cut short anywhere is refused
void TestLiveLink::messagesReadBack()
{
    LinkLoad load;
    load.model = 7;
    load.path = QStringLiteral("C:/a folder/temp.spv");
    load.title = QStringLiteral("Tit\u00e9l");
    load.bringForward = true;
    LinkEntry entry;
    entry.id = 3;
    entry.object = -1;
    entry.name = QStringLiteral("Group \u03b1");
    entry.key = 65;
    entry.red = 1;
    entry.green = 2;
    entry.blue = 255;
    load.entries = {entry, entry};
    LinkSlices slices;
    slices.model = 9;
    LinkSlice slice;
    slice.object = 2;
    slice.slice = 5;
    slice.data = QByteArray(500, 'd');
    slice.grid = QByteArray(20, 'g');
    slices.slices = {slice, LinkSlice()};

    LinkLoad loadBack;
    QVERIFY(loadBack.fromBytes(load.toBytes()));
    QCOMPARE(loadBack.path, load.path);
    QCOMPARE(loadBack.title, load.title);
    QCOMPARE(loadBack.entries.count(), 2);
    QCOMPARE(loadBack.entries.at(1).name, entry.name);
    QVERIFY(loadBack.toBytes() == load.toBytes());
    LinkSlices slicesBack;
    QVERIFY(slicesBack.fromBytes(slices.toBytes()));
    QVERIFY(slicesBack.toBytes() == slices.toBytes());

    const QByteArray loadBytes = load.toBytes();
    for (int length = 0; length < loadBytes.size(); length++) QVERIFY2(!LinkLoad().fromBytes(loadBytes.left(length)), qPrintable(QString::number(length)));
    const QByteArray slicesBytes = slices.toBytes();
    for (int length = 0; length < slicesBytes.size(); length++) QVERIFY2(!LinkSlices().fromBytes(slicesBytes.left(length)), qPrintable(QString::number(length)));
}
