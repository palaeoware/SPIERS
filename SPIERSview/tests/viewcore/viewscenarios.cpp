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

#include "globals.h"
#include "mainwindow.h"
#include "svobject.h"
#include "ui_mainwindow.h"
#include "../SPIERScommon/src/customstyletheme.h"

#include <QApplication>
#include <QColor>
#include <QDeadlineTimer>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEvent>
#include <QMessageBox>
#include <QSurfaceFormat>
#include <QTest>
#include <QTreeWidget>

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

/// Makes the window, waits for its OpenGL context, and opens @p path as the program's start does. False if nothing opened.
bool openViewer(const QString &path, QStringList *lines)
{
    fname = path;
    new MainWindow(); // sets the mainWindow global; never deleted: its destructor runs at exit in the application either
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
    QMetaObject::invokeMethod(mainWindow, "StartTimer_fired", Qt::DirectConnection);
    processEventsFor(200);
    return !quitCatcher->quitRequested;
}

/// The dialogs seen and whether the program asked to quit
QStringList outcome()
{
    QStringList lines;
    lines << QStringLiteral("[dialogs]");
    for (const QString &message : ViewDialogResponder::instance()->messages())
    {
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
    for (SVObject *object : std::as_const(SVObjects))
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
    bool hasGroup = false;
    for (const SVObject *object : std::as_const(SVObjects))
    {
        hasGroup = hasGroup || object->IsGroup;
    }
    if (hasGroup && (fileName.endsWith(QStringLiteral(".spv")) || fileName.endsWith(QStringLiteral(".spvf"))))
    {
        // A group's colour is never set (uninitialised memory, a known bug), and these files store it
        lines << QStringLiteral("%1: %2").arg(fileName, QFile::exists(path) ? QStringLiteral("written (not hashed: holds a group's colour)")
                                                                            : QStringLiteral("missing"));
    }
    else
    {
        lines << QStringLiteral("%1: %2").arg(fileName, fileHash(path));
    }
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
        selectObjects({SVObjects.isEmpty() ? QString() : SVObjects.first()->Name});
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
        selectObjects({SVObjects.isEmpty() ? QString() : SVObjects.first()->Name});
        invoke("on_actionHide_All_triggered");
        invoke("on_actionShow_All_triggered");
        lines << QStringLiteral("[show all]") << dumpPanels();
        return lines;
    }});

    list.append({QStringLiteral("grouping"), [](const ScenarioRun &)
    {
        // Group the last two objects, move the group up, then ungroup it
        QStringList names;
        for (const SVObject *object : std::as_const(SVObjects))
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
        if (!SVObjects.isEmpty() && SVObjects.last()->widgetitem != nullptr)
        {
            SVObjects.last()->widgetitem->setSelected(true); // the new group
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

    list.append({QStringLiteral("rescale"), [](const ScenarioRun &)
    {
        QStringList lines;
        invoke("on_actionIncrease_Size_triggered");
        lines << QStringLiteral("[increase size]") << dumpModel(workFolder);
        invoke("on_actionReset_Size_triggered");
        lines << QStringLiteral("[reset size]") << dumpModel(workFolder);
        return lines;
    }});

    list.append({QStringLiteral("importSpv"), [](const ScenarioRun &run)
    {
        ViewDialogResponder::instance()->answerNextFileDialog(run.second);
        invoke("on_actionImport_SPV_triggered");
        return dumpEverything(workFolder);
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
        QStringList opened;
        if (!openViewer(run.file, &opened))
        {
            *lines << QStringLiteral("[open failed]") << opened << outcome() << dumpModel(workFolder);
            return true;
        }
        *lines << scenario.scenario(run) << outcome();
        return true;
    }
    *lines << QStringLiteral("unknown scenario ") + run.name;
    return false;
}
