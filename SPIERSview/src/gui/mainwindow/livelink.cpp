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

#include "gui/mainwindow/livelink.h"
#include "../SPIERScommon/src/linkchannel.h"
#include "project/compressedslice.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/spv.h"
#include "io/spvreader.h"
#include "project/svobject.h"
#include "ui_mainwindow.h"
#include "project/projectmanager.h"

#include <QApplication>
#include <QLocalSocket>
#include <QScopeGuard>

#include <algorithm>

LiveLink::LiveLink(MainWindow *window)
    : QObject(window), m_window(window)
{
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &LiveLink::work);
}

bool LiveLink::open(const QString &linkName)
{
    QLocalSocket *socket = new QLocalSocket;
    socket->connectToServer(linkName);
    if (!socket->waitForConnected(5000))
    {
        delete socket;
        return false;
    }
    m_channel = new LinkChannel(socket, this);
    connect(m_channel, &LinkChannel::received, this, [this](LinkMessage kind, const QByteArray &payload)
    {
        m_waiting.append(qMakePair(kind, payload));
        m_timer.start();
    });
    connect(m_channel, &LinkChannel::closed, this, &LiveLink::ended);

    // It would throw away what an update needs, so that each would surface the whole object again
    m_window->ui->actionSave_Memory->setChecked(false);
    m_window->ui->actionSave_Memory->setEnabled(false);

    LinkHello hello;
    hello.program = QStringLiteral("SPIERSview ") + QStringLiteral(SOFTWARE_VERSION);
    return m_channel->send(LinkMessage::Hello, hello.toBytes());
}

bool LiveLink::isLinked() const
{
    return m_channel && m_channel->isOpen();
}

/**
 *
 * The connection has gone. Messages not yet dealt with are dropped with it:
 * SPIERSedit has closed, or has moved on to another project.
 *
 **/
void LiveLink::ended()
{
    m_waiting.clear();
    m_timer.stop();
    m_window->ui->actionSave_Memory->setEnabled(true);
    m_window->ui->OutputLabelOverall->setText(tr("SPIERSedit has closed the link"));
    m_window->setWindowTitle(m_window->windowTitle().remove(tr(" (linked to SPIERSedit)")));
    if (m_channel) m_channel->deleteLater();
    m_channel = nullptr;
}

/// Whether nothing else is at work on the objects. Many commands process events part-way through.
bool LiveLink::isIdle() const
{
    const ProjectPtr project = requireProject();
    if (m_isWorking || m_window->isEnablingRenderCommands() || !m_window->ui->actionSave_As->isEnabled()) return false;
    if (QApplication::activeModalWidget() || QApplication::activePopupWidget()) return false;
    return std::none_of(project->objects().cbegin(), project->objects().cend(), [](const SVObject *object) { return object->isSurfacing || object->isApplyingSlices; });
}

void LiveLink::work()
{
    const ProjectPtr project = requireProject();
    if (m_waiting.isEmpty())
    {
        m_timer.stop();
        return;
    }
    // Nothing is open before the first model, and its commands are off
    const bool isFirst = project->objects().isEmpty() && m_waiting.first().first == LinkMessage::Load && !m_isWorking && !QApplication::activeModalWidget();
    if (!isFirst && !isIdle()) return;

    m_isWorking = true;
    const auto finished = qScopeGuard([this] { m_isWorking = false; });
    const QPair<LinkMessage, QByteArray> message = m_waiting.takeFirst();

    // The model is SPIERSedit's: its changes are not ones to ask about saving
    const bool wasFileDirty = project->fileState().isFileDirty;
    LinkDone answer;
    bool isUnderstood = false;
    if (message.first == LinkMessage::Load)
    {
        LinkLoad load;
        isUnderstood = load.fromBytes(message.second);
        answer.model = load.model;
        if (isUnderstood) answer.isDone = this->load(load);
        if (!answer.isDone) answer.problem = tr("SPIERSview could not open the model.");
    }
    else if (message.first == LinkMessage::Slices)
    {
        LinkSlices slices;
        isUnderstood = slices.fromBytes(message.second);
        answer.model = slices.model;
        if (isUnderstood) answer.isDone = applySlices(slices);
        if (!answer.isDone) answer.problem = tr("Some slices did not fit the model.");
    }
    else if (message.first == LinkMessage::Looks)
    {
        LinkLooks looks;
        isUnderstood = looks.fromBytes(message.second);
        answer.model = looks.model;
        if (isUnderstood) applyLooks(looks);
        answer.isDone = isUnderstood;
    }
    project->fileState().isFileDirty = wasFileDirty;

    // The link may have ended meanwhile
    if (!m_channel) return;
    if (isUnderstood) m_channel->send(LinkMessage::Done, answer.toBytes());
    else
    {
        m_channel->close();
        ended();
    }
}

/// The object of entry number @p entry of the model shown, or nullptr if the user has deleted its piece
SVObject *LiveLink::linkedObject(int entry) const
{
    const ProjectPtr project = requireProject();
    if (!project->spvs().contains(m_piece)) return nullptr;
    for (SVObject *object : m_piece->ComponentObjects) if (object->linkEntry == entry) return object;
    return nullptr;
}

/**
 *
 * Opens a new model beside the one shown, gives its objects the places and
 * settings the user gave the old ones, and removes the old. Groups are those
 * of SPIERSedit.
 *
 **/
bool LiveLink::load(const LinkLoad &message)
{
    const ProjectPtr project = requireProject();
    SPV *old = project->spvs().contains(m_piece) ? m_piece : nullptr;
    const bool isFirst = project->objects().isEmpty();

    const auto oldObject = [old](int id) -> SVObject *
    {
        if (old) for (SVObject *object : old->ComponentObjects) if (object->linkEntry >= 0 && object->linkId == id) return object;
        return nullptr;
    };
    const auto setUp = [&](SVObject *object, int entry)
    {
        object->linkEntry = entry;
        object->linkId = message.entries.at(entry).id;
        object->linkResample = object->Resample;
        const SVObject *before = oldObject(object->linkId);
        if (before)
        {
            object->Visible = before->Visible;
            object->Expanded = before->Expanded;
            object->Transparency = before->Transparency;
            object->Shininess = before->Shininess;
            object->Smoothing = before->Smoothing;
            object->IslandRemoval = before->IslandRemoval;
            if (before->Resample != before->linkResample) object->Resample = before->Resample; // the user chose it here
        }
        else if (old && !old->ComponentObjects.isEmpty())
        {
            before = old->ComponentObjects.first(); // new: beside the others
        }
        if (before) std::copy(before->matrix, before->matrix + 16, object->matrix);
    };

    SPV *piece = nullptr;
    SPVReader reader(*project, *m_window);
    reader.objectsMade = [&](SPV *made)
    {
        // Before they are surfaced, so that filters are in at once
        piece = made;
        for (int entry = 0; entry < message.entries.count(); entry++)
        {
            const int object = message.entries.at(entry).object;
            if (object >= 0 && object < made->ComponentObjects.count()) setUp(made->ComponentObjects.at(object), entry);
        }
    };
    const bool isRead = reader.processFile(message.path);
    m_window->showProjectSwitchesInMenus();
    if (!isRead || !project->spvs().contains(piece))
    {
        if (project->objects().isEmpty()) m_window->DisableRenderCommands(); // still nothing open
        return false;
    }

    // The groups follow the objects, in the order of the list
    int next = 0;
    while (next < piece->ComponentObjects.count() && !piece->ComponentObjects.at(next)->IsGroup) next++;
    for (int entry = 0; entry < message.entries.count(); entry++)
    {
        if (message.entries.at(entry).object < 0 && next < piece->ComponentObjects.count()) setUp(piece->ComponentObjects.at(next++), entry);
    }

    m_piece = piece;
    m_model = message.model;
    if (old && project->spvs().contains(old)) m_window->KillSPV(static_cast<int>(project->spvs().indexOf(old)));
    else m_window->RefreshObjects();
    if (isFirst)
    {
        project->fileState().fileName = message.path;
        m_window->RefreshUIFromData(); // names the window after the file, always temp.spv
        m_window->setWindowTitle(message.title + QStringLiteral(" - ") + QStringLiteral(PRODUCTNAME) + tr(" (linked to SPIERSedit)"));
    }
    if (message.bringForward)
    {
        if (m_window->isMinimized()) m_window->showNormal();
        m_window->raise();
        m_window->activateWindow();
    }
    m_window->UpdateGL();
    return true;
}

bool LiveLink::applySlices(const LinkSlices &message)
{
    const ProjectPtr project = requireProject();
    if (message.model != m_model) return false;
    if (!project->spvs().contains(m_piece)) return true; // the user deleted it: nothing to update
    bool isAllUsed = true;
    QList<SVObject *> changed;
    for (const LinkSlice &slice : message.slices)
    {
        SVObject *object = slice.object >= 0 && slice.object < m_piece->ComponentObjects.count() ? m_piece->ComponentObjects.at(slice.object) : nullptr;
        if (!object || object->IsGroup || object->linkEntry < 0 || (!slice.data.isEmpty() && slice.grid.size() != m_piece->GridSize))
        {
            isAllUsed = false;
            continue;
        }
        CompressedSlice *compressed = new CompressedSlice(object, slice.data.isEmpty());
        if (!slice.data.isEmpty())
        {
            compressed->data = static_cast<unsigned char *>(malloc(static_cast<size_t>(slice.data.size())));
            memcpy(compressed->data, slice.data.constData(), static_cast<size_t>(slice.data.size()));
            compressed->datasize = static_cast<int>(slice.data.size());
            memcpy(compressed->grid, slice.grid.constData(), static_cast<size_t>(slice.grid.size()));
        }
        if (!object->queueSlice(slice.slice, compressed)) isAllUsed = false;
        else if (!changed.contains(object)) changed.append(object);
    }
    // An object with filters is surfaced whole, which processes events: nothing may be deleted or opened meanwhile
    const bool isSlow = std::any_of(changed.cbegin(), changed.cend(), [](const SVObject *object) { return !object->isDrawnFromSlabs(); });
    if (isSlow) m_window->DisableRenderCommands();
    for (SVObject *object : changed) if (project->objects().contains(object)) object->applyQueuedSlices(*m_window);
    if (isSlow) m_window->EnableRenderCommands();
    m_window->UpdateGL();
    return isAllUsed;
}

void LiveLink::applyLooks(const LinkLooks &message)
{
    if (message.model != m_model) return;
    for (int entry = 0; entry < message.entries.count(); entry++)
    {
        SVObject *object = linkedObject(entry);
        const LinkEntry &looks = message.entries.at(entry);
        if (!object || object->linkId != looks.id) continue;
        object->Name = looks.name;
        object->Key = QChar(looks.key);
        object->Colour[0] = looks.red;
        object->Colour[1] = looks.green;
        object->Colour[2] = looks.blue;
    }
    m_window->RefreshObjects();
    m_window->UpdateGL();
}
