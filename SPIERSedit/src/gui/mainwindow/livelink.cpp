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

#include "gui/mainwindow/livelink.h"
#include "../SPIERScommon/src/linkchannel.h"
#include "app/globals.h"
#include "app/guistate.h"
#include "gui/dialogs/exportspvdialog.h"
#include "gui/mainwindow/mainwindow.h"
#include "io/exportspv.h"
#include "io/slices/greyfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "project/projectmanager.h"

#include <QApplication>
#include <QEvent>
#include <QFileInfo>
#include <QLocalSocket>
#include <QProcess>
#include <QScopeGuard>
#include <QStatusBar>
#include <QUuid>
#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <numeric>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

constexpr int LOOK_EVERY_MS = 150;       /// How often changes are looked for
constexpr int BUILD_SETTLES_AFTER_MS = 1000; /// A changed build is exported once it has stayed the same this long
constexpr int MOST_SLICES_READY = 64;    /// Output slices worked out ahead while SPIERSview is busy
constexpr int READS_AFTER_MS = 300;      /// Slices other than the one shown are read once the user has paused this long
constexpr int START_ALLOWED_MS = 30000;  /// F12 again within this waits for the SPIERSview being started

bool startSpiersView(const QString &linkName)
{
#ifdef Q_OS_WIN
    const QString program = qApp->applicationDirPath() + QStringLiteral("/SPIERSview64.exe");
#else
    QString program = qApp->applicationFilePath();
    program.replace(QStringLiteral("/SPIERSedit"), QStringLiteral("/SPIERSview"));
#endif
    return QProcess::startDetached(program, {QStringLiteral("--link"), linkName}, qApp->applicationDirPath());
}

}

LiveLink::LiveLink(MainWindow *window)
    : QObject(window), startViewer(startSpiersView), m_window(window), m_worker(new QObject)
{
    m_timer.setInterval(LOOK_EVERY_MS);
    connect(&m_timer, &QTimer::timeout, this, &LiveLink::look);
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start(QThread::LowPriority);
}

LiveLink::~LiveLink()
{
    end();
    m_thread.quit();
    m_thread.wait();
}

bool LiveLink::isLinked() const
{
    return m_channel != nullptr && m_isGreeted;
}

bool LiveLink::isUpToDate() const
{
    return isLinked() && !m_isAnswerAwaited && !m_isLoadWaiting && !m_areLooksWaiting && !m_isExportWanted && m_toCompose.isEmpty() && m_composing < 0 && m_ready.isEmpty()
           && !m_sinceNewBuild.isValid();
}

void LiveLink::view()
{
    if (m_isBusy) return;
    if (m_isAnswerAwaited && m_isLoadSent)
    {
        m_isExportWanted = true; // SPIERSview is reading the file: not to be written now
        return;
    }
    if (!exportModel(true)) return;

    if (m_channel)
    {
        sendNext();
        return;
    }
    if (m_server && m_sinceStart.isValid() && m_sinceStart.elapsed() < START_ALLOWED_MS) return; // on its way

    m_server = std::make_unique<QLocalServer>();
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server.get(), &QLocalServer::newConnection, this, &LiveLink::connected);
    const QString name = QStringLiteral("spiers-") + QUuid::createUuid().toString(QUuid::Id128).left(20); // a Mac allows short names only
    m_sinceStart.start();
    if (!m_server->listen(name) || !startViewer(name))
    {
        m_server.reset();
        showMessageBox(QStringLiteral("SPIERSview could not be started. It should be in the same folder as SPIERSedit."));
        return;
    }
    m_window->statusBar()->showMessage(tr("Starting SPIERSview..."), 10000);
}

void LiveLink::connected()
{
    QLocalSocket *socket = m_server->nextPendingConnection();
    if (!socket) return;
    socket->setParent(nullptr); // the server goes, the connection stays
    m_server->disconnect(this);
    m_server.release()->deleteLater(); // one SPIERSview only; this was called by it
    m_isGreeted = false;
    m_isAnswerAwaited = false;
    m_channel = new LinkChannel(socket, this);
    connect(m_channel, &LinkChannel::received, this, &LiveLink::received);
    connect(m_channel, &LinkChannel::closed, this, [this]
    {
        end();
        m_window->statusBar()->showMessage(tr("SPIERSview is no longer linked"), 10000);
    });
}

void LiveLink::end()
{
    m_timer.stop();
    qApp->removeEventFilter(this);
    m_server.reset();
    if (m_channel)
    {
        m_channel->disconnect(this);
        m_channel->close();
        m_channel->deleteLater();
        m_channel = nullptr;
    }
    m_isGreeted = false;
    m_isAnswerAwaited = false;
    m_isLoadWaiting = false;
    m_isExportWanted = false;
    m_modelNumber++; // what the thread is still at is for no one
    forgetChanges();
}

/// Everything changed so far is in the model just exported, or no longer matters
void LiveLink::forgetChanges()
{
    m_toCompose.clear();
    m_composing = -1;
    m_ready.clear();
    m_areLooksWaiting = false;
    m_sinceNewBuild.invalidate();
    m_isNewBuildDeclined = false;
}

void LiveLink::received(LinkMessage kind, const QByteArray &payload)
{
    if (kind == LinkMessage::Hello)
    {
        LinkHello hello;
        if (!hello.fromBytes(payload) || hello.protocol != LINK_PROTOCOL_VERSION)
        {
            end();
            showMessageBox(QStringLiteral("SPIERSview is of a different version, so it cannot be linked."));
            return;
        }
        m_isGreeted = true;
        m_timer.start();
        qApp->installEventFilter(this);
    }
    else if (kind == LinkMessage::Done)
    {
        LinkDone done;
        const bool isUnderstood = done.fromBytes(payload);
        const bool wasLoad = m_isLoadSent;
        m_isAnswerAwaited = false;
        m_isLoadSent = false;
        if (!isUnderstood || (!done.isDone && wasLoad))
        {
            end();
            m_window->statusBar()->showMessage(tr("SPIERSview could not open the model, and is no longer linked"), 10000);
            return;
        }
        if (!done.isDone && done.model == m_modelNumber) m_isExportWanted = true; // out of step: start again from the whole
    }
    if (m_isGreeted) sendNext();
}

QList<LinkEntry> LiveLink::entries() const
{
    QList<LinkEntry> entries;
    for (const OutputModelEntry &modelEntry : m_model.entries())
    {
        LinkEntry entry;
        entry.id = modelEntry.id;
        entry.object = modelEntry.object;
        entry.name = modelEntry.name;
        entry.key = modelEntry.key;
        entry.red = static_cast<quint8>(modelEntry.colour[0]);
        entry.green = static_cast<quint8>(modelEntry.colour[1]);
        entry.blue = static_cast<quint8>(modelEntry.colour[2]);
        entries.append(entry);
    }
    return entries;
}

/// Sends the next message if SPIERSview has answered the last: a new model before anything else
void LiveLink::sendNext()
{
    if (!isLinked() || m_isAnswerAwaited || m_isBusy) return;
    if (m_isLoadWaiting)
    {
        LinkLoad load;
        load.model = m_modelNumber;
        load.path = m_file;
        load.title = QFileInfo(m_file).dir().dirName();
        load.bringForward = m_bringForward;
        load.entries = entries();
#ifdef Q_OS_WIN
        if (m_bringForward) AllowSetForegroundWindow(ASFW_ANY); // or Windows would only flash its button
#endif
        m_isLoadWaiting = false;
        m_areLooksWaiting = false; // the names, keys and colours are in it
        m_bringForward = false;
        m_isAnswerAwaited = true;
        m_isLoadSent = true;
        send(LinkMessage::Load, load.toBytes());
    }
    else if (m_areLooksWaiting)
    {
        LinkLooks looks;
        looks.model = m_modelNumber;
        looks.entries = entries();
        m_areLooksWaiting = false;
        m_isAnswerAwaited = true;
        send(LinkMessage::Looks, looks.toBytes());
    }
    else if (!m_ready.isEmpty())
    {
        LinkSlices message;
        message.model = m_modelNumber;
        qsizetype bytes = 0;
        for (auto ready = m_ready.begin(); ready != m_ready.end() && bytes < messageBytes; ready = m_ready.erase(ready))
        {
            for (int object = 0; object < ready.value().count(); object++)
            {
                const ComposedSlice &made = ready.value().at(object);
                LinkSlice slice;
                slice.object = object;
                slice.slice = ready.key() + 1; // the first of a file is blank
                slice.data = made.data.mid(4); // without qCompress()'s length, as in the file
                slice.grid = made.grid;
                message.slices.append(slice);
                bytes += slice.data.size() + slice.grid.size();
            }
        }
        m_isAnswerAwaited = true;
        send(LinkMessage::Slices, message.toBytes());
    }
}

/// Sends a message, or ends the link if it cannot be sent: no answer would ever come
void LiveLink::send(LinkMessage kind, const QByteArray &payload)
{
    if (m_channel->send(kind, payload)) return;
    end();
    m_window->statusBar()->showMessage(tr("SPIERSview is no longer linked"), 10000);
}

bool LiveLink::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type())
    {
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
    case QEvent::Wheel:
    case QEvent::KeyPress:
        m_sinceInput.start();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

/// Whether the project is being worked on, so that its slices may be half changed or other slices be in its buffers
bool LiveLink::isEditorBusy() const
{
    const ProjectPtr project = requireProject();
    return m_isBusy || project->editorBusy() || guiState().timersPaused() || !guiState().active() || guiState().openCommandSteps() > 0
           || QApplication::activeModalWidget() || QApplication::activePopupWidget();
}

/**
 *
 * Exports the project to the file SPIERSview opens. @p isAsked: by the user,
 * who then finds it at the front; the project is saved too, as by every export.
 *
 **/
bool LiveLink::exportModel(bool isAsked)
{
    const ProjectPtr project = requireProject();
    const QString file = QFileInfo(project->slices().files.at(0)).path() + QStringLiteral("/") + project->settingsFileName() + QStringLiteral("/temp.spv");
    bool isWritten = false;
    {
        m_isBusy = true;
        const auto finished = qScopeGuard([this] { m_isBusy = false; });
        ExportSPVDialog dialog;
        ExportSPV exporter(dialog);
        isWritten = exporter.writeTo(*project, file, isAsked);
    }
    if (!isWritten) return false;

    // User input waited while it was written, so the project is still as exported
    project->takeChangedSlices();
    forgetChanges();
    m_model = OutputModel::fromProject(*project);
    m_modelNumber++;
    m_file = file;
    m_isLoadWaiting = true;
    m_bringForward = m_bringForward || isAsked;
    m_isExportWanted = false;
    return true;
}

/// Looks for changes and deals with them, a step at a time
void LiveLink::look()
{
    if (!isLinked() || isEditorBusy()) return;
    const ProjectPtr project = requireProject();

    // The strokes on the slice shown go to the cache and the background writer now, not when it is left
    saveChangedSliceData(*project, project->currentFile());

    OutputModel now = OutputModel::fromProject(*project);
    const bool isSameBuild = now.isSameBuildAs(m_model);
    if (!isSameBuild && !m_isExportWanted)
    {
        if (now.isEmpty()) return; // nothing to show: SPIERSview keeps what it has
        if (!m_sinceNewBuild.isValid() || !now.isSameBuildAs(m_newBuild) || !m_newBuild.isSameBuildAs(now))
        {
            m_newBuild = now;
            m_sinceNewBuild.start();
            m_isNewBuildDeclined = false;
            return;
        }
        if (m_isNewBuildDeclined || m_sinceNewBuild.elapsed() < BUILD_SETTLES_AFTER_MS) return;
    }
    if (!isSameBuild || m_isExportWanted)
    {
        if (m_isAnswerAwaited && m_isLoadSent) return; // SPIERSview is reading the file
        m_isExportWanted = false;
        if (exportModel(false))
        {
            sendNext();
            return;
        }
        m_isNewBuildDeclined = true;
        m_window->statusBar()->showMessage(tr("SPIERSview does not show the latest output. View in SPIERSview (F12) updates it."), 10000);
        return;
    }
    m_sinceNewBuild.invalidate(); // a different build may have been changed back

    // The segments that were on when the model was exported count, so that new slices fit the others
    now.keepActivationOf(m_model);
    if (!now.looksTheSame(m_model)) m_areLooksWaiting = true;
    m_model = now;

    const QSet<int> changed = project->takeChangedSlices();
    for (int workingSlice : changed)
    {
        const QList<int> slices = m_model.outputSlicesUsing(workingSlice);
        for (int slice : slices) m_toCompose.insert(slice);
    }
    composeNext(*project);
    sendNext();
}

/**
 *
 * Reads what one changed output slice is made from and gives it to the
 * thread: copies only, so nothing done to the project later can harm it.
 *
 **/
void LiveLink::composeNext(Project &project)
{
    if (m_toCompose.isEmpty() || m_composing >= 0 || m_ready.count() >= MOST_SLICES_READY) return;

    // The slice being worked on first
    int slice = -1;
    const QList<int> shown = m_model.outputSlicesUsing(project.currentFile());
    for (int candidate : shown) if (m_toCompose.contains(candidate)) slice = candidate;
    if (slice < 0)
    {
        // The others may have to come from the disk, and there may be thousands: not while the user is at work
        if (m_sinceInput.isValid() && m_sinceInput.elapsed() < READS_AFTER_MS) return;
        slice = *std::min_element(m_toCompose.cbegin(), m_toCompose.cend());
    }

    struct WorkingSlice
    {
        QList<QImage> images;
        QByteArray masks;
        QList<ComposerCurve> curves;
    };
    QList<WorkingSlice> workingSlices;
    {
        m_isBusy = true; // a file that cannot be read asks the user
        const auto finished = qScopeGuard([this] { m_isBusy = false; });
        const QString folder = project.settingsFileName();
        const quint32 modelNumber = m_modelNumber;
        for (int workingSlice : m_model.workingSlicesOf(slice))
        {
            WorkingSlice read;
            for (int segment = 0; segment < project.segmentCount(); segment++) read.images.append(readSegmentImage(project, folder, workingSlice, segment, true));
            read.masks = readMasks(project, folder, workingSlice, true);
            read.curves = segmentCurvesOnSlice(project, workingSlice);
            workingSlices.append(read);
        }
        if (modelNumber != m_modelNumber) return; // the link ended meanwhile
    }

    m_toCompose.remove(slice);
    m_composing = slice;
    const quint32 modelNumber = m_modelNumber;
    const OutputModel model = m_model;
    QMetaObject::invokeMethod(m_worker, [this, slice, modelNumber, model, workingSlices]
    {
        SliceComposer composer = model.composer();
        for (int place = 0; place < workingSlices.count(); place++)
        {
            composer.setWorkingSlice(place, workingSlices.at(place).images, workingSlices.at(place).masks, workingSlices.at(place).curves);
        }
        QList<ComposedSlice> made(model.objectCount());
        ComposedSlice *results = made.data();
        QList<int> objects(model.objectCount());
        std::iota(objects.begin(), objects.end(), 0);
        QtConcurrent::blockingMap(objects, [&](int object)
        {
            results[object] = composer.compose(model.object(object).parts, COMPOSED_SLICE_COMPRESSION);
        });
        // This object waits for the thread before it goes
        QMetaObject::invokeMethod(this, [this, modelNumber, slice, made] { composed(modelNumber, slice, made); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void LiveLink::composed(quint32 modelNumber, int slice, const QList<ComposedSlice> &slices)
{
    if (modelNumber != m_modelNumber) return; // of an earlier model
    m_composing = -1;
    m_ready.insert(slice, slices);
    sendNext();
    if (!m_toCompose.isEmpty()) QTimer::singleShot(0, this, &LiveLink::look); // no waiting for the timer with more to do
}
