/**
 * @file
 * Source: What the SPIERSview tests do in the viewer, one scenario a process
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

#include "viewscenarios.h"
#include "viewdialogresponder.h"
#include "viewgolden.h"
#include "viewstatedump.h"

#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/compressedslice.h"
#include "project/projectmanager.h"
#include "project/spv.h"
#include "project/svobject.h"
#include "ui_mainwindow.h"
#include "../SPIERScommon/src/customstyletheme.h"
#include "../SPIERScommon/src/linkchannel.h"
#include "../SPIERScommon/src/linkmessages.h"

#include <QApplication>
#include <QColor>
#include <QDeadlineTimer>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QSurfaceFormat>
#include <QTest>
#include <QTreeWidget>

#include <cstdio>
#include <functional>

namespace {

/**
 *
 * Swallows the application's quit request (QCoreApplication::quit(), which SPIERSview calls when a
 * file cannot be opened) and notes it, so the scenario can still report what happened.
 *
 **/
class QuitCatcher : public QObject
{
public:
    bool quitRequested = false;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::Quit)
        {
            quitRequested = true;
            return true;
        }
        return QObject::eventFilter(watched, event);
    }
};

QuitCatcher *quitCatcher = nullptr;
QString workFolder;

/// The link's name; fixed, so the dump (linkName) is the same every run. The rows run one at a time.
const QString LINK_NAME = QStringLiteral("spiersview-viewcore-link");
/// The link name the window is started with, as SPIERSedit's "--link NAME" (empty: no link)
QString startupLinkName;

/// The open project's objects (the manager keeps the project alive)
QList<SVObject *> &openObjects()
{
    return requireProject()->objects();
}

/**
 *
 * SPIERSedit's end of the live link, played by the scenario process: listens before the window
 * starts (StartTimer_fired() connects to it), then sends messages and waits for their answers.
 *
 **/
class LinkStandIn
{
public:
    QLocalServer server;
    LinkChannel *channel = nullptr;
    QList<QPair<LinkMessage, QByteArray>> received;
    bool isClosed = false;

    bool listen()
    {
        QLocalServer::removeServer(LINK_NAME);
        return server.listen(LINK_NAME);
    }

    /// Takes the viewer's connection; false if none came
    bool accept()
    {
        if (!server.hasPendingConnections() && !server.waitForNewConnection(10000))
        {
            return false;
        }
        channel = new LinkChannel(server.nextPendingConnection());
        QObject::connect(channel, &LinkChannel::received, channel, [this](LinkMessage kind, const QByteArray &payload)
        {
            received.append(qMakePair(kind, payload));
        });
        QObject::connect(channel, &LinkChannel::closed, channel, [this] { isClosed = true; });
        return true;
    }

    /// Waits for the next message of @p kind; an empty payload if none came
    QByteArray next(LinkMessage kind, int milliseconds = 60000)
    {
        QDeadlineTimer deadline(milliseconds);
        while (!deadline.hasExpired())
        {
            for (int i = 0; i < received.count(); i++)
            {
                if (received.at(i).first == kind)
                {
                    return received.takeAt(i).second;
                }
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        return QByteArray();
    }

    /// Sends a message and returns SPIERSview's answer as a line
    QString sendAndWait(LinkMessage kind, const QByteArray &payload)
    {
        if (!channel->send(kind, payload))
        {
            return QStringLiteral("send failed");
        }
        const QByteArray answer = next(LinkMessage::Done);
        LinkDone done;
        if (answer.isEmpty() || !done.fromBytes(answer))
        {
            return QStringLiteral("no answer");
        }
        return QStringLiteral("done: model %1, isDone %2, problem \"%3\"").arg(done.model).arg(done.isDone ? QStringLiteral("yes") : QStringLiteral("no"), done.problem);
    }
};

LinkStandIn *linkStandIn = nullptr;

void processEventsFor(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    do
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    while (timer.elapsed() < milliseconds);
}

/// Runs a slot of the window by name, as its menu action would
bool invoke(const char *slot)
{
    const bool invoked = QMetaObject::invokeMethod(mainWindow, slot, Qt::DirectConnection);
    processEventsFor(50);
    return invoked;
}

/// Time since the scenario process started to trace its steps
QElapsedTimer &processClock()
{
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();
    return clock;
}

/// Notes a step of the scenario process on its console: shown only if the row fails or times out, to say how far it got
void trace(const char *step)
{
    std::fprintf(stderr, "[%lld ms] %s\n", static_cast<long long>(processClock().elapsed()), step);
    std::fflush(stderr);
}

/// Makes the window, waits for its OpenGL context, and opens @p path as the program's start does. False if nothing opened.
bool openViewer(const QString &path, QStringList *lines)
{
    trace("making the window");
    new MainWindow(); // sets the mainWindow global; never deleted: its destructor runs at exit in the application either
    mainWindow->setStartupArguments(path, startupLinkName);
    trace("waiting for the OpenGL context");
    QDeadlineTimer deadline(20000);
    while (!mainWindow->gl3widget->isValid() && !deadline.hasExpired())
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    if (!mainWindow->gl3widget->isValid())
    {
        *lines << QStringLiteral("no OpenGL context");
        return false;
    }
    // StartTimer_fired() is what releaseStartup() starts once the update check is over
    trace("opening the file");
    QMetaObject::invokeMethod(mainWindow, "StartTimer_fired", Qt::DirectConnection);
    processEventsFor(200);
    trace("opened");
    return !quitCatcher->quitRequested;
}

/// The dialogs seen and whether the program asked to quit
QStringList outcome()
{
    QStringList lines;
    lines << QStringLiteral("[dialogs]");
    for (QString message : ViewDialogResponder::instance()->messages())
    {
        // The work folder is a new temporary folder each run
        const QString work = QDir::fromNativeSeparators(workFolder);
        if (!work.isEmpty())
        {
            message.replace(work, QStringLiteral("<work>"), Qt::CaseInsensitive);
            message.replace(QDir::toNativeSeparators(work), QStringLiteral("<work>"), Qt::CaseInsensitive);
        }
        lines << QStringLiteral("message: ") + message;
    }
    for (const QString &dialog : ViewDialogResponder::instance()->unexpectedDialogs())
    {
        lines << QStringLiteral("unexpected: ") + dialog;
    }
    if (ViewDialogResponder::instance()->pendingHandlers() > 0)
    {
        lines << QStringLiteral("unanswered handlers: %1").arg(ViewDialogResponder::instance()->pendingHandlers());
    }
    lines << QStringLiteral("quit requested = %1").arg(quitCatcher->quitRequested ? QStringLiteral("yes") : QStringLiteral("no"));
    return lines;
}

/// Hashes of every file in @p folder and below, by path from it
QStringList folderHashes(const QString &folder)
{
    QStringList names;
    QDirIterator iterator(folder, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext())
    {
        names.append(QDir(folder).relativeFilePath(iterator.next()));
    }
    names.sort();
    QStringList lines;
    for (const QString &name : names)
    {
        lines << QStringLiteral("%1: %2").arg(name, fileHash(folder + QLatin1Char('/') + name));
    }
    return lines;
}

void selectAllObjects()
{
    invoke("on_actionSelect_All_triggered");
}

/// Selects the objects named @p names in the tree, and only them
void selectObjects(const QStringList &names)
{
    mainWindow->ui->treeWidget->clearSelection();
    for (SVObject *object : std::as_const(openObjects()))
    {
        if (object->widgetitem != nullptr && names.contains(object->Name))
        {
            object->widgetitem->setSelected(true);
        }
    }
    processEventsFor(20);
}

/// Saves through @p slot, answering its file dialog with @p fileName in the work folder
QStringList saveThrough(const char *slot, const QString &fileName)
{
    const QString path = workFolder + QLatin1Char('/') + fileName;
    ViewDialogResponder::instance()->answerNextFileDialog(path);
    QStringList lines;
    lines << QStringLiteral("[%1]").arg(QString::fromLatin1(slot));
    if (!invoke(slot))
    {
        lines << QStringLiteral("slot not found");
        return lines;
    }
    lines << QStringLiteral("%1: %2").arg(fileName, fileHash(path));
    return lines;
}

using Scenario = std::function<QStringList(const ScenarioRun &run)>;

struct NamedScenario
{
    QString name;
    Scenario scenario;
};

QList<NamedScenario> scenarios()
{
    QList<NamedScenario> list;

    list.append({QStringLiteral("open"), [](const ScenarioRun &)
    {
        return dumpEverything(workFolder);
    }});

    list.append({QStringLiteral("openPart"), [](const ScenarioRun &)
    {
        // Opened by openViewer(), answering "Open What Is There" for a damaged file
        return dumpEverything(workFolder);
    }});

    list.append({QStringLiteral("saveAs"), [](const ScenarioRun &)
    {
        QStringList lines = saveThrough("on_actionSave_As_triggered", QStringLiteral("saved.spv"));
        return lines + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("saveChanges"), [](const ScenarioRun &run)
    {
        // Saves over the file opened, after a change
        selectObjects({openObjects().isEmpty() ? QString() : openObjects().first()->Name});
        invoke("on_actionWeak_triggered");
        QStringList lines;
        lines << QStringLiteral("[on_actionSave_Changes_triggered]");
        invoke("on_actionSave_Changes_triggered");
        lines << QStringLiteral("%1: %2").arg(QFileInfo(run.file).fileName(), fileHash(run.file));
        return lines + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("savePresurfaced"), [](const ScenarioRun &)
    {
        QStringList lines = saveThrough("on_actionSave_Presurfaced_triggered", QStringLiteral("presurfaced.spv"));
        return lines + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("saveFinalised"), [](const ScenarioRun &)
    {
        QStringList lines = saveThrough("on_actionSave_Finalised_As_triggered", QStringLiteral("finalised.spvf"));
        return lines + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("exportStl"), [](const ScenarioRun &)
    {
        QDir().mkpath(workFolder + QStringLiteral("/stl"));
        saveThrough("on_actionSTL_triggered", QStringLiteral("stl/model.vaxml"));
        return QStringList{QStringLiteral("[STL]")} + folderHashes(workFolder + QStringLiteral("/stl"));
    }});

    list.append({QStringLiteral("exportDxf"), [](const ScenarioRun &)
    {
        return saveThrough("on_actionDXF_triggered", QStringLiteral("model.dxf"));
    }});

    list.append({QStringLiteral("exportObj"), [](const ScenarioRun &)
    {
        QDir().mkpath(workFolder + QStringLiteral("/obj"));
        saveThrough("on_actionExport_as_OBJ_triggered", QStringLiteral("obj/model.obj"));
        return QStringList{QStringLiteral("[OBJ]")} + folderHashes(workFolder + QStringLiteral("/obj"));
    }});

    list.append({QStringLiteral("exportFbx"), [](const ScenarioRun &)
    {
        return saveThrough("on_actionExport_as_FBX_triggered", QStringLiteral("model.fbx"));
    }});

    list.append({QStringLiteral("filters"), [](const ScenarioRun &)
    {
        // Smoothing, island removal and fidelity on every object, resurfaced
        selectAllObjects();
        invoke("on_actionWeak_triggered");
        invoke("on_actionRemove_Small_triggered");
        ViewDialogResponder::instance()->answerNextIntegerDialog(50);
        invoke("on_actionSet_Resampling_triggered");
        invoke("on_actionResurface_Now_triggered");
        return dumpObjects() + dumpPanels();
    }});

    list.append({QStringLiteral("autoResurface"), [](const ScenarioRun &)
    {
        // Auto Resurface on (which resurfaces at once), then a resampling change resurfaces with no Resurface Now
        QStringList lines;
        mainWindow->ui->actionAuto_Resurface->trigger();
        lines << QStringLiteral("[auto resurface on]") << dumpObjects();
        selectAllObjects();
        ViewDialogResponder::instance()->answerNextIntegerDialog(50);
        invoke("on_actionSet_Resampling_triggered");
        lines << QStringLiteral("[resampling 50]") << dumpObjects();
        return lines;
    }});

    list.append({QStringLiteral("saveMemory"), [](const ScenarioRun &)
    {
        // Save Memory on (the objects keep only their compressed surfaces), then saved: the file keeps the switch
        QStringList lines;
        mainWindow->ui->actionSave_Memory->trigger();
        lines << QStringLiteral("[save memory on]") << dumpObjects();
        lines << saveThrough("on_actionSave_As_triggered", QStringLiteral("saved.spv"));
        return lines;
    }});

    list.append({QStringLiteral("exportHidden"), [](const ScenarioRun &)
    {
        // Export Hidden Objects off, one object hidden: the exports leave it out
        QStringList lines;
        if (!openObjects().isEmpty()) openObjects().first()->Visible = false;
        mainWindow->ui->actionExport_Hidden_Objects->trigger();
        lines << saveThrough("on_actionDXF_triggered", QStringLiteral("model.dxf"));
        lines << saveThrough("on_actionSave_Finalised_As_triggered", QStringLiteral("finalised.spvf"));
        return lines + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("quadricFilters"), [](const ScenarioRun &)
    {
        // Fidelity reduction with quadric decimation switched on
        mainWindow->ui->actionQuadric_Fidelity_Reduction->setChecked(true);
        selectAllObjects();
        ViewDialogResponder::instance()->answerNextIntegerDialog(40);
        invoke("on_actionSet_Resampling_triggered");
        invoke("on_actionResurface_Now_triggered");
        return dumpObjects();
    }});

    list.append({QStringLiteral("visibility"), [](const ScenarioRun &)
    {
        QStringList lines;
        invoke("on_actionHide_All_triggered");
        lines << QStringLiteral("[hide all]") << dumpPanels();
        invoke("on_actionInvert_Show_triggered");
        lines << QStringLiteral("[invert]") << dumpPanels();
        selectObjects({openObjects().isEmpty() ? QString() : openObjects().first()->Name});
        invoke("on_actionHide_All_triggered");
        invoke("on_actionShow_All_triggered");
        lines << QStringLiteral("[show all]") << dumpPanels();
        return lines;
    }});

    list.append({QStringLiteral("grouping"), [](const ScenarioRun &)
    {
        // Group the last two objects, move the group up, then ungroup it
        QStringList names;
        for (const SVObject *object : std::as_const(openObjects()))
        {
            if (!object->IsGroup && object->InGroup == -1)
            {
                names.append(object->Name);
            }
        }
        QStringList lines;
        selectObjects(names.mid(qMax(0, static_cast<int>(names.count()) - 2)));
        invoke("on_actionGroup_triggered");
        lines << QStringLiteral("[grouped]") << dumpObjects() << dumpPanels();
        mainWindow->ui->treeWidget->clearSelection();
        if (!openObjects().isEmpty() && openObjects().last()->widgetitem != nullptr)
        {
            openObjects().last()->widgetitem->setSelected(true); // the new group
        }
        invoke("on_action_Move_Up_triggered");
        lines << QStringLiteral("[moved up]") << dumpPanels();
        invoke("on_actionMove_Down_triggered");
        lines << QStringLiteral("[moved down]") << dumpPanels();
        invoke("on_actionUngroup_triggered");
        lines << QStringLiteral("[ungrouped]") << dumpObjects() << dumpPanels();
        return lines;
    }});

    list.append({QStringLiteral("viewSettings"), [](const ScenarioRun &)
    {
        // Everything the SPV file saves about the view set away from its default, then saved
        Ui::MainWindow *ui = mainWindow->ui;
        ViewDialogResponder *responder = ViewDialogResponder::instance();
        responder->answerNextColourDialog(QColor(10, 20, 30));
        invoke("on_actionBackground_Colour_triggered");
        responder->answerNextColourDialog(QColor(200, 100, 50));
        invoke("on_actionScale_Grid_Colour_triggered");
        responder->answerNextColourDialog(QColor(40, 160, 80));
        invoke("on_actionMinor_Grid_Colour_triggered");
        ui->actionShow_Scale_Grid->trigger();
        ui->actionShow_Minor_Values->trigger();
        ui->actionShow_Minor_Scale_Lines->trigger();
        ui->actionQuadric_Fidelity_Reduction->trigger();
        ui->actionShow_Ball_2->trigger();
        ui->dialMainLightXY->setValue(200);
        ui->mainLightZ->setValue(ui->mainLightZ->minimum() + 3);
        ui->mainLightPower->setValue(ui->mainLightPower->maximum() - 1);
        ui->dialSecondaryLightXY->setValue(45);
        ui->secondaryLightZ->setValue(ui->secondaryLightZ->maximum() - 2);
        ui->secondaryLightPower->setValue(ui->secondaryLightPower->minimum() + 1);
        ui->headlightPower->setValue(ui->headlightPower->maximum());
        ui->chkSecondaryLightActive->setChecked(!ui->chkSecondaryLightActive->isChecked());
        ui->chkHeadlightActive->setChecked(!ui->chkHeadlightActive->isChecked());
        ui->cmbShadowsMain->setCurrentIndex(1);
        ui->cmbShadowsSecondary->setCurrentIndex(2);
        responder->answerNextColourDialog(QColor(255, 240, 200));
        invoke("on_mainLightColourButton_clicked");
        responder->answerNextColourDialog(QColor(180, 200, 255));
        invoke("on_secondaryLightColourButton_clicked");
        responder->answerNextColourDialog(QColor(250, 250, 180));
        invoke("on_headlightColourButton_clicked");
        QStringList lines = QStringList{QStringLiteral("[set]")} + dumpView();
        return lines + saveThrough("on_actionSave_As_triggered", QStringLiteral("saved.spv")) + dumpModel(workFolder);
    }});

    list.append({QStringLiteral("liveLink"), [](const ScenarioRun &run)
    {
        // SPIERSview started by SPIERSedit (F12): the model comes over the link, then edited slices, names and colours
        QStringList lines;
        LinkStandIn *link = linkStandIn;
        if (!link->accept())
        {
            return QStringList{QStringLiteral("no connection")};
        }
        LinkHello hello;
        const bool helloRead = hello.fromBytes(link->next(LinkMessage::Hello));
        lines << QStringLiteral("[hello] read %1, protocol %2, program %3").arg(helloRead ? QStringLiteral("yes") : QStringLiteral("no"))
              .arg(hello.protocol).arg(hello.program.replace(QStringLiteral(SOFTWARE_VERSION), QStringLiteral("<version>")));
        const auto windowState = [&]()
        {
            return QStringList{QStringLiteral("title: ") + mainWindow->windowTitle(), QStringLiteral("status: ") + mainWindow->ui->OutputLabelOverall->text(),
                               QStringLiteral("save memory enabled %1").arg(mainWindow->ui->actionSave_Memory->isEnabled() ? QStringLiteral("yes") : QStringLiteral("no"))};
        };
        const auto linkState = []()
        {
            QStringList states;
            for (const SVObject *object : std::as_const(openObjects()))
            {
                states << QStringLiteral("link: \"%1\" entry %2, id %3, resample %4").arg(object->Name).arg(object->linkEntry).arg(object->linkId).arg(object->linkResample);
            }
            return states;
        };

        LinkLoad load;
        load.model = 1;
        load.path = run.file;
        load.title = QStringLiteral("Linked project");
        LinkEntry cube;
        cube.id = 10;
        cube.object = 0;
        cube.name = QStringLiteral("Cube");
        cube.key = 'C';
        cube.red = 200;
        cube.green = 60;
        cube.blue = 60;
        LinkEntry sphere;
        sphere.id = 11;
        sphere.object = 1;
        sphere.name = QStringLiteral("Sphere");
        sphere.key = 'S';
        sphere.red = 60;
        sphere.green = 200;
        sphere.blue = 60;
        load.entries = {cube, sphere};
        lines << QStringLiteral("[load model 1]") << link->sendAndWait(LinkMessage::Load, load.toBytes());
        lines << windowState() << linkState() << dumpEverything(workFolder);

        // The cube's slice 12 becomes the sphere's, its slice 8 empty
        SVObject *sphereObject = openObjects().value(1);
        LinkSlices slices;
        slices.model = 1;
        const CompressedSlice *source = sphereObject != nullptr ? sphereObject->compressedslices.value(12) : nullptr;
        if (source == nullptr || source->empty)
        {
            return lines << QStringLiteral("sphere slice 12 is empty");
        }
        LinkSlice filled;
        filled.object = 0;
        filled.slice = 12;
        filled.data = QByteArray(reinterpret_cast<const char *>(source->data), source->datasize);
        filled.grid = QByteArray(reinterpret_cast<const char *>(source->grid), requireProject()->spvs().first()->GridSize);
        LinkSlice emptied;
        emptied.object = 0;
        emptied.slice = 8;
        slices.slices = {filled, emptied};
        lines << QStringLiteral("[slices]") << link->sendAndWait(LinkMessage::Slices, slices.toBytes());
        lines << dumpObjects();

        LinkSlices misfits;
        misfits.model = 1;
        LinkSlice outside;
        outside.object = 1;
        outside.slice = 500;
        LinkSlice badGrid = filled;
        badGrid.object = 1;
        badGrid.grid.chop(1);
        misfits.slices = {outside, badGrid};
        lines << QStringLiteral("[slices that do not fit]") << link->sendAndWait(LinkMessage::Slices, misfits.toBytes());
        LinkSlices otherModel = slices;
        otherModel.model = 7;
        lines << QStringLiteral("[slices of another model]") << link->sendAndWait(LinkMessage::Slices, otherModel.toBytes());

        LinkLooks looks;
        looks.model = 1;
        cube.name = QStringLiteral("Block");
        cube.key = 'B';
        cube.red = 1;
        cube.green = 2;
        cube.blue = 3;
        looks.entries = {cube, sphere};
        lines << QStringLiteral("[looks]") << link->sendAndWait(LinkMessage::Looks, looks.toBytes());
        lines << dumpObjects() << dumpPanels();

        // What the user set here is kept when the next model comes
        sphereObject->Visible = false;
        sphereObject->Transparency = 3;
        sphereObject->Smoothing = 1;
        LinkLoad reload = load;
        reload.model = 2;
        reload.entries = {cube, sphere};
        lines << QStringLiteral("[load model 2]") << link->sendAndWait(LinkMessage::Load, reload.toBytes());
        lines << windowState() << linkState() << dumpEverything(workFolder);

        link->channel->close();
        QDeadlineTimer deadline(10000);
        while (mainWindow->ui->actionSave_Memory->isEnabled() == false && !deadline.hasExpired())
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        lines << QStringLiteral("[link closed]") << windowState() << dumpModel(workFolder);
        return lines;
    }});

    list.append({QStringLiteral("information"), [](const ScenarioRun &)
    {
        // Every kind of information field added through the Info panel, one edited and one deleted, then saved
        ViewDialogResponder *responder = ViewDialogResponder::instance();
        QTreeWidget *tree = mainWindow->ui->infoTreeWidget;
        QDockWidget *dock = nullptr;
        for (QWidget *parent = tree->parentWidget(); parent != nullptr && dock == nullptr; parent = parent->parentWidget())
        {
            dock = qobject_cast<QDockWidget *>(parent);
        }
        if (dock != nullptr)
        {
            dock->show();
            processEventsFor(50);
        }
        const auto category = [tree](const QString &text) -> QTreeWidgetItem *
        {
            for (int i = 0; i < tree->topLevelItemCount(); i++)
            {
                if (tree->topLevelItem(i)->text(0) == text)
                {
                    return tree->topLevelItem(i);
                }
            }
            return nullptr;
        };
        const auto doubleClick = [](QTreeWidgetItem *item)
        {
            QMetaObject::invokeMethod(mainWindow, "on_infoTreeWidget_itemDoubleClicked", Qt::DirectConnection, Q_ARG(QTreeWidgetItem *, item), Q_ARG(int, 0));
            processEventsFor(50);
        };
        QStringList lines;
        const QList<QPair<QString, QString>> additions = {{QStringLiteral("Title"), QStringLiteral("Known shapes")},
            {QStringLiteral("Comments"), QStringLiteral("First comment")}, {QStringLiteral("Comments"), QStringLiteral("Second comment")},
            {QStringLiteral("Authors"), QStringLiteral("A. Author")}, {QStringLiteral("References"), QStringLiteral("A reference")},
            {QStringLiteral("Provenance"), QStringLiteral("Made by the tests")}, {QStringLiteral("Specimen"), QStringLiteral("Specimen 1")}};
        for (const auto &addition : additions)
        {
            QTreeWidgetItem *item = category(addition.first);
            if (item == nullptr)
            {
                lines << QStringLiteral("no category ") + addition.first;
                continue;
            }
            responder->answerNextTextDialog(addition.second);
            doubleClick(item);
        }
        responder->answerNextTextDialog(QStringLiteral("Order"));
        responder->answerNextTextDialog(QStringLiteral("Cubida"));
        doubleClick(category(QStringLiteral("Classification")));
        doubleClick(category(QStringLiteral("Title"))); // a second title is refused with a message

        QTreeWidgetItem *comments = category(QStringLiteral("Comments"));
        if (comments != nullptr && comments->childCount() == 2)
        {
            responder->answerNextTextDialog(QStringLiteral("First comment, edited"));
            doubleClick(comments->child(0));
        }
        comments = category(QStringLiteral("Comments"));
        if (comments != nullptr && comments->childCount() == 2)
        {
            tree->clearSelection();
            comments->child(1)->setSelected(true);
            responder->answerNextMessageBox(QMessageBox::Yes);
            invoke("deleteinfo");
        }
        lines << QStringLiteral("info panel shown %1").arg(tree->isVisible() ? QStringLiteral("yes") : QStringLiteral("no"));
        lines << dumpModel(workFolder);
        return lines + saveThrough("on_actionSave_As_triggered", QStringLiteral("saved.spv"));
    }});

    list.append({QStringLiteral("rescale"), [](const ScenarioRun &)
    {
        QStringList lines;
        invoke("on_actionIncrease_Size_triggered");
        lines << QStringLiteral("[increase size]") << dumpModel(workFolder);
        invoke("on_actionReset_Size_triggered");
        lines << QStringLiteral("[reset size]") << dumpModel(workFolder);
        return lines;
    }});

    list.append({QStringLiteral("moveView"), [](const ScenarioRun &)
    {
        // The rotation and translation counters (shown in the status bar) and the objects' matrices
        QStringList lines;
        const Ui::MainWindow *ui = mainWindow->ui;
        ui->SpinXInc->setValue(10);
        ui->SpinYInc->setValue(20);
        ui->SpinZInc->setValue(30);
        ui->XTrans->setValue(1);
        ui->YTrans->setValue(2);
        ui->ZTrans->setValue(3);
        ui->AnimSpinZoom->setValue(0);
        invoke("on_actionApply_Step_triggered");
        invoke("on_actionRotate_Clockwise_triggered");
        invoke("on_actionLarge_Rotate_Anticlockwise_triggered");
        invoke("on_actionMove_away_from_viewer_triggered");
        lines << QStringLiteral("[moved]") << dumpModel(workFolder) << dumpObjects();
        invoke("on_actionSet_new_default_position_triggered");
        lines << QStringLiteral("[new default]") << dumpModel(workFolder);
        invoke("on_actionLarge_Rotate_Clockwise_triggered");
        invoke("on_actionApply_Step_triggered");
        lines << QStringLiteral("[moved again]") << dumpModel(workFolder);
        invoke("on_actionReset_to_default_position_triggered");
        lines << QStringLiteral("[reset]") << dumpModel(workFolder) << dumpObjects();
        return lines;
    }});

    list.append({QStringLiteral("antiAliasing"), [](const ScenarioRun &)
    {
        // Each setting makes a new view widget (setSamples()) and surfaces every object again for it
        QStringList lines;
        invoke("on_action2x_triggered");
        lines << QStringLiteral("[2x]") << dumpObjects();
        invoke("on_actionAANone_triggered");
        lines << QStringLiteral("[none]") << dumpObjects();
        return lines;
    }});

    list.append({QStringLiteral("importSpv"), [](const ScenarioRun &run)
    {
        ViewDialogResponder::instance()->answerNextFileDialog(run.second);
        invoke("on_actionImport_SPV_triggered");
        return dumpEverything(workFolder);
    }});

    list.append({QStringLiteral("failures"), [](const ScenarioRun &)
    {
        // Files that cannot be read or written: the model code reports them (the [dialogs] lines)
        QStringList lines;
        const QString empty = workFolder + QStringLiteral("/empty.spv");
        QFile emptyFile(empty);
        if (emptyFile.open(QIODevice::WriteOnly)) emptyFile.close();
        ViewDialogResponder::instance()->answerNextFileDialog(empty);
        invoke("on_actionImport_SPV_triggered");
        lines << QStringLiteral("[import empty.spv]") << QStringLiteral("pieces %1").arg(requireProject()->spvs().count());
        const QString readOnly = workFolder + QStringLiteral("/readonly.spv");
        QFile file(readOnly);
        if (file.open(QIODevice::WriteOnly)) file.close();
        QFile::setPermissions(readOnly, QFileDevice::ReadOwner | QFileDevice::ReadUser);
        requireProject()->fileState().fileName = readOnly; // Save As's dialog would ask about the file first
        invoke("on_actionSave_Changes_triggered");
        lines << QStringLiteral("[save over readonly.spv]") << QStringLiteral("readonly.spv: %1").arg(fileHash(readOnly));
        QFile::setPermissions(readOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser);
        return lines;
    }});

    list.append({QStringLiteral("importThenRemove"), [](const ScenarioRun &run)
    {
        ViewDialogResponder::instance()->answerNextFileDialog(run.second);
        invoke("on_actionImport_SPV_triggered");
        mainWindow->ui->PiecesList->setCurrentRow(0);
        ViewDialogResponder::instance()->answerNextMessageBox(QMessageBox::Yes);
        invoke("on_actionRemove_Piece_triggered");
        return dumpEverything(workFolder);
    }});

    list.append({QStringLiteral("importReplacement"), [](const ScenarioRun &run)
    {
        mainWindow->ui->PiecesList->setCurrentRow(0);
        ViewDialogResponder::instance()->answerNextFileDialog(run.second);
        invoke("on_actionImport_Replacement_triggered");
        return dumpEverything(workFolder);
    }});

    return list;
}

}

QStringList scenarioNames()
{
    QStringList names;
    for (const NamedScenario &scenario : scenarios())
    {
        names.append(scenario.name);
    }
    return names;
}

void prepareViewerEnvironment()
{
    // As SPIERSview's main() (Windows and Linux branch)
    QSurfaceFormat surfaceFormat;
    surfaceFormat.setMajorVersion(GL_MAJOR);
    surfaceFormat.setMinorVersion(GL_MINOR);
    surfaceFormat.setRenderableType(QSurfaceFormat::OpenGL);
    surfaceFormat.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // Qt's own file dialogs can be answered by the dialog responder; native ones cannot
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
}

void prepareViewerApplication()
{
    QApplication::setStyle(new CustomStyleTheme(CustomStyleTheme::readThemeSetting()));
    ViewDialogResponder::instance();
    quitCatcher = new QuitCatcher();
    qApp->installEventFilter(quitCatcher);
}

bool runScenario(const ScenarioRun &run, QStringList *lines)
{
    for (const NamedScenario &scenario : scenarios())
    {
        if (scenario.name != run.name)
        {
            continue;
        }
        workFolder = QDir::fromNativeSeparators(run.work);
        if (run.name == QStringLiteral("openPart"))
        {
            ViewDialogResponder::instance()->answerNextMessageBoxButton(QStringLiteral("Open What Is There"));
        }
        if (run.name == QStringLiteral("liveLink"))
        {
            // As SPIERSedit starts it: --link NAME, no file
            linkStandIn = new LinkStandIn;
            if (!linkStandIn->listen())
            {
                *lines << QStringLiteral("cannot listen as ") + LINK_NAME;
                return true;
            }
            startupLinkName = LINK_NAME;
        }
        QStringList opened;
        if (!openViewer(run.file, &opened))
        {
            *lines << QStringLiteral("[open failed]") << opened << outcome() << dumpModel(workFolder);
            return true;
        }
        trace("running the scenario");
        *lines << scenario.scenario(run) << outcome();
        trace("scenario done");
        return true;
    }
    *lines << QStringLiteral("unknown scenario ") + run.name;
    return false;
}
