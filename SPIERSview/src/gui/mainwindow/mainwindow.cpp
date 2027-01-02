/**
 * @file
 * Main Window
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include <QtWidgets/QApplication>
#include "gui/mainwindow/livelink.h"
#include "app/failurereport.h"
#include "../SPIERScommon/src/colourswatchlabel.h"
#include "../SPIERScommon/src/customstyletheme.h"
#include "gui/dialogs/settingsimpl.h"
#include <QActionGroup>
#include <QFileDialog>
#include <QMenuBar>
#include <QDebug>
#include <QtWidgets/QHBoxLayout>
#include <QElapsedTimer>
#include <QtWidgets/QMessageBox>
#include <QTextStream>
#include <QtWidgets/QFileDialog>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPicture>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QColorDialog>
#include <QDir>
#include <QPalette>
#include <QMutableListIterator>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QImageWriter>
#include "gui/views/scalegridoverlay.h"

#include <QScreen>

#include "gui/mainwindow/mainwindow.h"
#include "project/spv.h"
#include "ui_mainwindow.h"
#include "project/svobject.h"
#include "io/vaxml.h"
#include "gui/dialogs/quickhelpbox.h"
#include "gui/dialogs/aboutdialog.h"
#include "io/blenderbridge.h"
#include "io/fbxexporter.h"
#include "app/globals.h"
#include "surfacing/marchingcubes.h"
#include "io/objexporter.h"
#include "io/spvreader.h"
#include "io/spvwriter.h"
#include "../SPIERScommon/src/netmodule.h"
#include "../SPIERScommon/src/crashdetector.h"
#include "gui/dialogs/movetogroup.h"
#include "gui/views/positionclickhandler.h"
#include "project/projectmanager.h"
/**
 * @brief MainWindow::MainWindow
 * Constructor sets up VTK widget and one-shot timer to do load.
 *
 * @param parent
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow)
{
    //qDebug() << "[Where I'm I?] In MainWindow";

    // The open project, before anything uses it
    m_projectManager = new ProjectManager(this);
    const ProjectPtr project = m_projectManager->replaceWithFreshProject();

    // Get available screen info and store

    specificprogress = 0;
    ui->setupUi(this);
    mainWindow = this; //set global pointer to this window

    // The menu switches the project holds: a tick writes the project before the action's triggered() slot runs
    connect(ui->actionAuto_Resurface, &QAction::toggled, this, [](bool isChecked) { requireProject()->options().autoResurface = isChecked; });
    connect(ui->actionSave_Memory, &QAction::toggled, this, [](bool isChecked) { requireProject()->options().saveMemory = isChecked; });
    connect(ui->actionQuadric_Fidelity_Reduction, &QAction::toggled, this, [](bool isChecked) { requireProject()->options().quadricFidelityReduction = isChecked; });
    connect(ui->actionExport_Hidden_Objects, &QAction::toggled, this, [](bool isChecked) { requireProject()->options().exportHiddenObjects = isChecked; });
    connect(ui->actionShow_Ball_2, &QAction::toggled, this, [](bool isChecked) { requireProject()->viewSettings().showScaleBall = isChecked; });
    showProjectSwitchesInMenus();

    // Failures reported outside gui/ are shown over this window (or with none, where the code asked for none)
    setFailureHandler([this](FailureSeverity severity, const QString &title, const QString &message, bool isOverWindow)
    {
        QWidget *parent = isOverWindow ? this : nullptr;
        switch (severity)
        {
        case FailureSeverity::Warning:
            QMessageBox::warning(parent, title, message);
            break;
        case FailureSeverity::Critical:
            QMessageBox::critical(parent, title, message);
            break;
        case FailureSeverity::Information:
            QMessageBox::information(parent, title, message);
            break;
        }
    });
    showMaximized();

    setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION));

    // Disable "Export as Blend" menu item if Blender is not available
    if (!BlenderBridge::isBlenderAvailable())
    {
        ui->actionExport_as_Blend->setEnabled(false);
        ui->actionExport_as_Blend->setText(ui->actionExport_as_Blend->text() + " (Blender not found)");
    }

    // The Test menu is for developers: hide it in release builds (hiding the QMenu itself
    // leaves its title in the menu bar, so hide its menu action) and disable its actions
#ifndef QT_DEBUG
    ui->menuTest->menuAction()->setVisible(false);
    for (QAction *action : ui->menuTest->actions())
    {
        action->setEnabled(false);
    }
#endif

    FilterKeys = true; //set to true to turn off interception of keys needed for type-in boxes

    //set up action group
    QActionGroup *StereoGroup = new QActionGroup(this);
    StereoGroup->addAction(ui->actionNo_Stereo);
    StereoGroup->addAction(ui->actionAnaglyph_Stereo);
    StereoGroup->addAction(ui->actionSplit_Stereo);
    StereoGroup->addAction(ui->actionOrthographic_View);
    ui->actionNo_Stereo->setChecked(true);

    QActionGroup *OutputFormatGroup = new QActionGroup(this);

    OutputFormatGroup->addAction(ui->actionBitmap_BMP);
    OutputFormatGroup->addAction(ui->actionJPEG_High_Quality_JPG);
    OutputFormatGroup->addAction(ui->actionJPEG_Medium_Quality_JPG);
    OutputFormatGroup->addAction(ui->actionJPEG_Low_Quality_JPG);
    OutputFormatGroup->addAction(ui->actionPortable_Network_Graphic_PNG);
    OutputFormatGroup->addAction(ui->actionTagged_Image_File_Format_TIFF);
    ui->actionBitmap_BMP->setChecked(true);

    StereoGroup->addAction(ui->actionNo_Stereo);
    StereoGroup->addAction(ui->actionAnaglyph_Stereo);
    StereoGroup->addAction(ui->actionSplit_Stereo);
    StereoGroup->addAction(ui->actionOrthographic_View);
    ui->actionNo_Stereo->setChecked(true);

    gl3widget = new GlWidget(ui->frameVTK);
    gl3widget->setScreenRatio(m_screenRatio, m_screenRatio);
    project->setSurfaceUploads(gl3widget); // the objects send their surfaces to the view
    project->setListener(this); // the model code tells the window about its work
    gridOverlay = new ScaleGridOverlay(gl3widget, ui->frameVTK);
    gridOverlay->setGeometry(gl3widget->geometry());
    gridOverlay->show();
    // And connect to resize events so it stays aligned:
    connect(gl3widget, &GlWidget::resized, this, [=]() {
        gridOverlay->setGeometry(gl3widget->geometry());
        gridOverlay->update();
    });

    //and update event
    connect(gl3widget, &GlWidget::glUpdate,
            gridOverlay, [=]() { gridOverlay->update(); });

    gllayout = new QHBoxLayout;
    gllayout->addWidget(gl3widget);
    gllayout->setSpacing(2);
    gllayout->setContentsMargins(2, 2, 2, 2);
    ui->frameVTK->setLayout(gllayout);

    QObject::connect(ui->actionExit, SIGNAL(triggered()), this, SLOT(close())); //quit

    //qDebug() << "[Where I'm I?] In MainWindow - Starting Timers";
    StartTimer = new QTimer(this);
    StartTimer->setSingleShot(true);
    StartTimer->setInterval(0); // fires as soon as the event loop is idle after releaseStartup() starts it
    QObject::connect(StartTimer, SIGNAL(timeout()), this, SLOT(StartTimer_fired()));

    SpinTimer = new QTimer(this);
    SpinTimer->setSingleShot(true);
    SpinTimer->setInterval(SPINTIMERINTERVAL);
    QObject::connect(SpinTimer, SIGNAL(timeout()), this, SLOT(SpinTimer_fired()));
    SpinTimer->start();

    PBtimer = new QTimer(this);
    PBtimer->setSingleShot(false);
    PBtimer->setInterval(100);//10 times per second at most
    QObject::connect(PBtimer, SIGNAL(timeout()), this, SLOT(showSpecificProgress()));
    PBtimer->start();

    time = new QElapsedTimer(); //used by spin timer
    time->start();

    ui->dockWidgetPieces->setVisible(false);
    ui->InfoDock->setVisible(false);
    ui->ProgressDock->setVisible(true);
    ui->ClipDock->setVisible(false);
    ui->AnimDock->setVisible(false);
    ui->dockWidgetLighting->setVisible(false);

    QPalette p = ui->PiecesList->palette();
    p.setColor(QPalette::Highlight, Qt::blue);
    ui->PiecesList->setPalette(p);

    p = ui->treeWidget->palette();
    p.setColor(QPalette::Highlight, Qt::blue);
    ui->treeWidget->setPalette(p);

    gl3widget->SetClip(ui->ClipStart->value(), ui->ClipDepth->value(), ui->ClipAngle->value());

    project->fileState().isVaxmlMode = false;
    project->viewSettings().scaleMatrix[0] = 1.0;
    project->viewSettings().scaleMatrix[1] = 0.0;
    project->viewSettings().scaleMatrix[2] = 0.0;
    project->viewSettings().scaleMatrix[3] = 0.0;
    project->viewSettings().scaleMatrix[4] = 0.0;
    project->viewSettings().scaleMatrix[5] = 1.0;
    project->viewSettings().scaleMatrix[6] = 0.0;
    project->viewSettings().scaleMatrix[7] = 0.0;
    project->viewSettings().scaleMatrix[8] = 0.0;
    project->viewSettings().scaleMatrix[9] = 0.0;
    project->viewSettings().scaleMatrix[10] = 1.0;
    project->viewSettings().scaleMatrix[11] = 0.0;
    project->viewSettings().scaleMatrix[12] = 0.0;
    project->viewSettings().scaleMatrix[13] = 0.0;
    project->viewSettings().scaleMatrix[14] = 0.0;
    project->viewSettings().scaleMatrix[15] = 1.0;

    project->geometry().mmPerUnit = 1.0;
    project->geometry().globalRescale = 1.0;

    scalelabel = new QLabel(this);
    ui->statusBar->addPermanentWidget(scalelabel);

    ktrlabel = new QLabel(this);
    ui->statusBar->addPermanentWidget(ktrlabel);

    project->triangleCounts().modelKTr = 0;

    ui->ZoomSlider->setVisible(false);
    ui->label_7->setVisible(false);

    ui->treeWidget->setColumnWidth(0, 100);
    ui->treeWidget->setColumnWidth(1, 20);
    ui->treeWidget->setColumnWidth(2, 20);
    ui->treeWidget->setColumnWidth(3, 28);
    ui->treeWidget->setColumnWidth(4, 44);
    ui->treeWidget->setColumnWidth(5, 40);
    ui->treeWidget->setColumnWidth(6, 90);
    ui->treeWidget->setColumnWidth(7, 90);

    // Set default colours
    project->viewSettings().colorBackgroundRed = 0;
    project->viewSettings().colorBackgroundGreen = 0;
    project->viewSettings().colorBackgroundBlue = 0;
    project->viewSettings().colorGridRed = 255;
    project->viewSettings().colorGridGreen = 255;
    project->viewSettings().colorGridBlue = 255;
    project->viewSettings().colorGridMinorRed = 168;
    project->viewSettings().colorGridMinorGreen = 181;
    project->viewSettings().colorGridMinorBlue = 212;

    project->geometry().globalMatrix.setToIdentity();

    project->fileState().containsPresurfaced = false;
    project->fileState().containsNonPresurfaced = false;

    project->viewSettings().mainLightPower = 5;
    project->viewSettings().mainLightColour = Qt::white;
    project->viewSettings().mainLightXYAngle = 120;
    project->viewSettings().mainLightZPos = -20;

    AnimOutputDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    mainWindowReady = true;

    new PositionClickHandler(gridOverlay, this);
}

/**
 * @brief MainWindow::ActionKey
 * @param C
 */
void MainWindow::ActionKey(QChar C)
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
        if (project->objects()[i]->Key.toLatin1() == C.toLatin1()) project->objects()[i]->Visible = !project->objects()[i]->Visible;
    UpdateGL();
    RefreshObjects();
}

/**
 * @brief MainWindow::~MainWindow
 */
MainWindow::~MainWindow()
{
    setFailureHandler({});
    delete ui;
}

/**
 * @brief MainWindow::UpdateGL
 */
void MainWindow::UpdateGL()
{
    //qDebug() << "[Where I'm I?] In UpdateGL";

    gl3widget->update();
}

// Timer handlers

/**
 * @brief MainWindow::releaseStartup
 * Called once the update check has finished (or timed out) so it is safe
 * to start the file-open sequence.  Starting the timer here guarantees that
 * the update dialog has already closed before StartTimer_fired() runs.
 * Qt::QueuedConnection (used from main.cpp) means this slot is always called
 * from the event loop, so no re-entrancy issues.
 */
void MainWindow::releaseStartup()
{
    if (!StartTimer->isActive() && !m_isStartTimerFired) {
        m_isStartTimerFired = true; // guard against double starts
        StartTimer->start();
    }
}

/**
 * @brief MainWindow::onConnectivityChanged
 * Enables or disables network-dependent menu items as internet access changes.
 */
void MainWindow::onConnectivityChanged(bool online)
{
    ui->actionCheck_for_Updates->setEnabled(online);
}

/**
 *
 * What the command line asked for: the file to open at start (empty: ask for
 * one) and the live link's name (SPIERSedit's "--link NAME"). Set before
 * releaseStartup() starts the load.
 *
 **/
void MainWindow::setStartupArguments(const QString &fileName, const QString &linkName)
{
    m_startupFileName = fileName;
    m_linkName = linkName;
}

/**
 *
 * The live link's name; empty if the program was not started by SPIERSedit.
 *
 **/
QString MainWindow::linkName() const
{
    return m_linkName;
}

/**
 *
 * The open file's name, or the start-up file's before it is opened.
 *
 **/
QString MainWindow::openFileName() const
{
    const ProjectPtr project = ProjectManager::current();
    const QString openName = project ? project->fileState().fileName : QString();
    return openName.isEmpty() ? m_startupFileName : openName;
}

/**
 * @brief MainWindow::StartTimer_fired
 * start up timer should fire this only once - starts SPV load process
 */
void MainWindow::StartTimer_fired()
{
    const ProjectPtr project = requireProject();
    project->fileState().fileName = m_startupFileName;
    qDebug() << "[Where I'm I?] In StartTimer_fired | fname = " << project->fileState().fileName;

    //Get Filename
    DisableRenderCommands();

    if (!m_linkName.isEmpty()) // started by SPIERSedit, which sends the model
    {
        ui->OutputLabelOverall->setText("Waiting for SPIERSedit");
        m_liveLink = new LiveLink(this);
        if (m_liveLink->open(m_linkName)) return;
        QMessageBox::warning(this, "Can't connect", "SPIERSedit could not be reached. It may have been closed.");
        QCoreApplication::quit();
        return;
    }

    if (project->fileState().fileName == "") //no filename provided
    {
        //qDebug() << "[Where I'm I?] In StartTimer_fired - no fname provided... opening file dialog";
    agin:
        FilterKeys = false;

        project->fileState().fileName = QFileDialog::getOpenFileName(
            this,
            "Select " + QString(PRODUCTNAME) + " file",
            QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
            QString(PRODUCTNAME) + " files (*.spv *.sp2 *spvf *.xml *.vaxml)");
        FilterKeys = true;

        if (macClickedNoForUpdateDownload == true && project->fileState().fileName.isNull())
        {
            macClickedNoForUpdateDownload = false;
            goto agin;
        }
        if (project->fileState().fileName.isNull()) QCoreApplication::quit(); //if nothing there, cancel
    }

    //qDebug() << "[Where I'm I?] In StartTimer_fired - fname should now be set fname = " << fname;

    if (project->fileState().fileName.right(3) == "xml") //catches xml or vaxml
    {
        //qDebug() << "[Where I'm I?] In StartTimer_fired - file is XML or VAXML";

        VAXML v(*project, *this);
        if (v.readVAXML(project->fileState().fileName))
        {
            QString shortfname = QString(PRODUCTNAME) + "  - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
            this->setWindowTitle(shortfname);
            EnableRenderCommands();
            RefreshObjects();
            StripDownForVoxml(); //reduce interface to view-only level

            //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call RefreshInfo()";
            RefreshUIFromData();

            //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call UpdateGL()";
            UpdateGL();
        }
        else QCoreApplication::quit();
    }
    else if (project->fileState().fileName.right(4) == "spvf") //finalised files
    {
        //qDebug() << "[Where I'm I?] In StartTimer_fired - file is SPVF";

        VAXML v(*project, *this);
        if (v.readSPVF(project->fileState().fileName))
        {
            QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
            this->setWindowTitle(shortfname);
            EnableRenderCommands();
            RefreshObjects();
            StripDownForVoxml(); //reduce interface to view-only level

            //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call RefreshInfo()";
            RefreshUIFromData();

            //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call UpdateGL()";
            UpdateGL();
        }
        else QCoreApplication::quit();
    }
    else
    {
        //qDebug() << "[Where I'm I?] In StartTimer_fired - file is SPV OR SP2";

        QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
        this->setWindowTitle(shortfname);
        SPVReader reader(*project, *this);
        const bool isRead = reader.processFile(project->fileState().fileName);
        showProjectSwitchesInMenus();
        if (!isRead)
        {
            QCoreApplication::quit();
            return;
        }

        //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call RefreshInfo()";
        RefreshUIFromData();

        //qDebug() << "[Where I'm I?] In StartTimer_fired - about to call UpdateGL()";
        UpdateGL();
    }
}

/**
 * @brief MainWindow::StripDownForVoxml
 * This function hides/disables many of the menu items availbe normally for VAXML files.
 */
void MainWindow::StripDownForVoxml()
{
    ui->actionSave_Changes->setVisible(false);
    ui->actionSave_Changes->setEnabled(false);
    ui->actionSave_As->setVisible(false);
    ui->actionSave_As->setEnabled(false);
    ui->actionSave_Presurfaced->setVisible(false);
    ui->actionSave_Presurfaced->setEnabled(false);
    ui->actionSave_Finalised_As->setVisible(false);
    ui->actionSave_Finalised_As->setEnabled(false);
    ui->actionImport_SPV->setVisible(false);
    ui->actionImport_SPV->setEnabled(false);
    ui->actionImport_Replacement->setVisible(false);
    ui->actionImport_Replacement->setEnabled(false);
    ui->actionRemove_Piece->setVisible(false);
    ui->actionRemove_Piece->setEnabled(false);
    ui->actionExport_Hidden_Objects->setVisible(false);
    ui->actionExport_Hidden_Objects->setEnabled(false);
    ui->actionAuto_Resurface->setVisible(false);
    ui->actionAuto_Resurface->setEnabled(false);
    ui->actionResurface_Now->setVisible(false);
    ui->actionResurface_Now->setEnabled(false);
    ui->actionSave_Memory->setVisible(false);
    ui->actionSave_Memory->setEnabled(false);
    ui->actionReposition_Selected->setVisible(false);
    ui->actionReposition_Selected->setEnabled(false);
    ui->actionPieces_Panel->setVisible(false);
    ui->actionPieces_Panel->setEnabled(false);
    ui->actionGroup->setVisible(false);
    ui->actionGroup->setEnabled(false);
    ui->actionUngroup->setVisible(false);
    ui->actionUngroup->setEnabled(false);
    ui->actionMove_to_group->setVisible(false);
    ui->actionMove_to_group->setEnabled(false);
    ui->action_Move_Up->setVisible(false);
    ui->action_Move_Up->setEnabled(false);
    ui->actionMove_Down->setVisible(false);
    ui->actionMove_Down->setEnabled(false);
    ui->actionSet_Resampling->setVisible(false);
    ui->actionSet_Resampling->setEnabled(false);
    ui->actionQuadric_Fidelity_Reduction->setVisible(false);
    ui->actionQuadric_Fidelity_Reduction->setEnabled(false);
    ui->menuSmoothing->setVisible(false);
    ui->menuSmoothing->setEnabled(false);
    ui->menuIsland_Removal->setVisible(false);
    ui->menuIsland_Removal->setEnabled(false);
    ui->actionIncrease_Size->setEnabled(false);
    ui->actionDecrease_Size->setEnabled(false);
    ui->actionReset_Size->setVisible(false);
    ui->actionReset_Size->setEnabled(false);
    ui->actionProgress_Bars->setChecked(false);
    on_actionProgress_Bars_triggered();
}

/**
 * @brief MainWindow::DegConvert
 * @param angle
 * @return
 */
QString MainWindow::DegConvert(float angle)
{
    if (angle > 360)
        angle = fmod(angle, static_cast<float>(360.0));
    while (angle < 0)
        angle += 360;

    QString retval;
    retval = QString::asprintf("%05.1f", static_cast<double>(angle));
    return retval;
}

/**
 * @brief MainWindow::TransConvert
 * @param trans
 * @return
 */
QString MainWindow::TransConvert(float trans)
{
    QString retval;
    retval = QString::asprintf("%04.1f", static_cast<double>(trans));
    return retval;
}

/**
 * @brief MainWindow::SpinTimer_fired
 */
void MainWindow::SpinTimer_fired()
{
    const ProjectPtr project = requireProject();
    int millisecs = time->elapsed();
    time->restart();

    Framenumbs.append(millisecs);
    if (Framenumbs.count() > 10)
    {
        QString message;
        QTextStream string(&message);

        // If there is a model loaded in the GL widget...
        if (project->fileState().isFileLoaded)
        {
            double tot = 0;
            for (int i = 0; i < 10; i++)
            {
                tot += static_cast<double>(Framenumbs[i]);
            }
            tot /= 10; //tot is average ms
            tot += 1;
            int framerate = static_cast<int>(1000.0 / tot);


            QString XrotS = DegConvert(gl3widget->viewState().rotationX);
            QString YrotS = DegConvert(gl3widget->viewState().rotationY);
            QString ZrotS = DegConvert(gl3widget->viewState().rotationZ);

            QString XtransS = TransConvert(gl3widget->viewState().transformX);
            QString YtransS = TransConvert(gl3widget->viewState().transformY);
            QString ZtransS = TransConvert(gl3widget->viewState().transformZ);

            string << "Frame rate: " << framerate;
            string << "  Rotations: X = " << XrotS;
            string << " Y = " << YrotS;
            string << " Z = " << ZrotS;
            string << "  Translations: X = " << XtransS;
            string << " Y = " << YtransS;
            string << " Z = " << ZtransS;
            string << " FOV: " << gl3widget->getFOV() << "mm";
        }
        else
        {
            string << "Frame rate: 0";
            string << "  Rotations: X = 000.0";
            string << " Y = 000.0";
            string << " Z = 000.0" ;
            string << "  Translations: X = 00.0";
            string << " Y = 00.0";
            string << " Z = 00.0";
            string << " FOV: 0.0mm";
        }

        ui->statusBar->showMessage(message);//should be m
        Framenumbs.clear();
    }

    // Also a good place to recalc the width of output
    int wheight = gl3widget->height();
    int wwidth = gl3widget->width();

    int aheight = static_cast<int>(static_cast<double>(wheight) / (static_cast<double>(wwidth) / static_cast<double>(ui->AnimRescaleX->value())));
    QString s;
    s = QString::asprintf("%d px", aheight);
    ui->LabelAnimHeight->setText(s);

    if (ui->actionAuto_Spin->isChecked())
    {
        gl3widget->YRotate(static_cast<float>(millisecs) * static_cast<float>(SPINRATE));
        UpdateGL();
    }

    SpinTimer->setInterval(SPINTIMERINTERVAL);
    SpinTimer->start();

    QString mess;

    int totalTriangles = 0;
    double Volume = 0.0; //in mm cubed
    int ObjCount = 0;

    for (int j = 0; j < project->objects().count(); j++)
    {
        if (project->objects()[j]->widgetitem && project->objects()[j]->spv)
        {
            if (project->objects()[j]->widgetitem->isSelected())
            {
                //qDebug()<<"j,SVJ"<<j<<SVObjects[j];
                //qDebug()<<"SVJ"<<SVObjects[j]->spv;
                //qDebug()<<"SVJ"<<SVObjects[j]->spv->PixPerMM;
                if (!project->fileState().isVaxmlMode)
                {
                    double spvscale = (1.0 / project->objects()[j]->spv->PixPerMM) * project->objects()[j]->scale;
                    spvscale = spvscale * spvscale * (1.0 / project->objects()[j]->spv->SlicePerMM) * project->objects()[j]->scale; //square it, multiply by slice spacing
                    Volume += static_cast<double>(project->objects()[j]->voxels) * spvscale;
                }
                totalTriangles += project->objects()[j]->Triangles;
                ObjCount++;
            }
        }
    }

    if (ObjCount == 0)
        mess = QString::asprintf("Whole Model: %d KTr  ", project->triangleCounts().modelKTr / 1000);
    else
    {
        QString oc;
        if (ObjCount == 1) oc = "object";
        else oc = "objects";
        if (project->fileState().isVaxmlMode)
        {
            mess = QString("%1 %3: %2 KTr ").arg(ObjCount).arg(totalTriangles / 1000).arg(oc);
        }
        else
        {
            int dp = static_cast<int>(log10(1.0 / Volume) + 5);
            if (dp < 0) dp = 0;

            if (dp > 10)
                mess = QString("%1 %4: %2 KTr, %3 cubic mm ").arg(ObjCount).arg(totalTriangles / 1000).arg(Volume, 0, 'e').arg(oc);
            else
                mess = QString("%1 %4: %2 KTr, %3 cubic mm ").arg(ObjCount).arg(totalTriangles / 1000).arg(Volume, 0, 'f', dp).arg(oc);
        }
    }
    ktrlabel->setText(mess);
}

/**
 * @brief MainWindow::on_ClipStart_valueChanged
 * @param clip
 */
void MainWindow::on_ClipStart_valueChanged(int clip)
{
    Q_UNUSED(clip)

    gl3widget->SetClip(ui->ClipStart->value(), ui->ClipDepth->value(), ui->ClipAngle->value());
    UpdateGL();
}

/**
 * @brief MainWindow::on_ClipDepth_valueChanged
 * @param clip
 */
void MainWindow::on_ClipDepth_valueChanged(int clip)
{
    //call the above
    on_ClipStart_valueChanged(clip);
}

/**
 * @brief MainWindow::on_ClipAngle_valueChanged
 * @param clip
 */
void MainWindow::on_ClipAngle_valueChanged(int clip)
{
    //call the above
    on_ClipStart_valueChanged(clip);
}

/**
 * @brief MainWindow::on_actionZoom_In_triggered
 */
void MainWindow::on_actionZoom_In_triggered()
{
    ui->ClipAngle->setValue(ui->ClipAngle->value() - 10);
}

/**
 * @brief MainWindow::on_actionZoom_Out_triggered
 */
void MainWindow::on_actionZoom_Out_triggered()
{
    ui->ClipAngle->setValue(ui->ClipAngle->value() + 10);
}

/**
 * @brief MainWindow::on_actionAnaglyph_Stereo_triggered
 */
void MainWindow::on_actionAnaglyph_Stereo_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionSplit_Stereo_triggered
 */
void MainWindow::on_actionSplit_Stereo_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionNo_Stereo_triggered
 */
void MainWindow::on_actionNo_Stereo_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionMute_Colours_triggered
 */
void MainWindow::on_actionMute_Colours_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionRotate_Clockwise_triggered
 */
void MainWindow::on_actionRotate_Clockwise_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Rotate(-1);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionRotate_Anticlockwise_triggered
 */
void MainWindow::on_actionRotate_Anticlockwise_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Rotate(1);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

void MainWindow::on_actionLarge_Rotate_Clockwise_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Rotate(-30);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

void MainWindow::on_actionLarge_Rotate_Anticlockwise_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Rotate(30);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionMove_away_from_viewer_triggered
 */
void MainWindow::on_actionMove_away_from_viewer_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->moveCameraZ(.02);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionMove_towards_viewer_triggered
 */
void MainWindow::on_actionMove_towards_viewer_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->moveCameraZ(-.02);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionLarge_Move_Closer_triggered
 */
void MainWindow::on_actionLarge_Move_Closer_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->moveCameraZ(-.5);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionLarge_Move_Away_triggered
 */
void MainWindow::on_actionLarge_Move_Away_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->moveCameraZ(0.5);
    UpdateGL();
    project->fileState().isFileDirty = true;
}

/**
 * @brief MainWindow::on_actionScreen_Capture_triggered
 */
void MainWindow::on_actionScreen_Capture_triggered()
{
    UpdateGL();

    // 32-bit RGB image from GLWidget
    QImage screenCapture = gl3widget->grabFramebuffer();

    // Find all available image formats that the program can use for saving
    QString availableFormats = "";
    for (int i = 0; i < QImageWriter::supportedImageFormats().size(); ++i)
    {
        if (i > 0) availableFormats.append(";;");
        availableFormats.append(QString(QImageWriter::supportedImageFormats().at(i).constData()).toUpper());
        availableFormats.append(" image (*.");
        availableFormats.append(QImageWriter::supportedImageFormats().at(i).constData());
        availableFormats.append(")");
    }

    FilterKeys = false;
    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Save Current View"),
        "",
        tr(availableFormats.toLocal8Bit())
        );
    FilterKeys = true;

    // Only save if there is a file name, otherwise assume it is canceled
    if (!fileName.isNull())
    {
        bool didItSave = screenCapture.save(fileName);

        if (!didItSave)
        {
            QMessageBox messageBox;
            messageBox.warning(nullptr, "Saving Error", "The program could not save the image format to your selected location.");
            messageBox.setFixedSize(500, 200);
        }
    }
}

/**
 * @brief MainWindow::UnsetAllStereo
 */
void MainWindow::UnsetAllStereo()
{
    ui->actionVery_Low->setChecked(false);
    ui->actionLow->setChecked(false);
    ui->actionMedium->setChecked(false);
    ui->actionHigh->setChecked(false);
    ui->actionVery_High->setChecked(false);
}

/**
 * @brief MainWindow::on_actionVery_Low_triggered
 */
void MainWindow::on_actionVery_Low_triggered()
{
    gl3widget->SetStereoSeparation(static_cast<float>(.005));
    UnsetAllStereo();
    ui->actionVery_Low->setChecked(true);
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionLow_triggered
 */
void MainWindow::on_actionLow_triggered()
{
    gl3widget->SetStereoSeparation(static_cast<float>(.015));
    UnsetAllStereo();
    ui->actionLow->setChecked(true);
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionMedium_triggered
 */
void MainWindow::on_actionMedium_triggered()
{
    gl3widget->SetStereoSeparation(static_cast<float>(.04));
    UnsetAllStereo();
    ui->actionMedium->setChecked(true);
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionHigh_triggered
 */
void MainWindow::on_actionHigh_triggered()
{
    gl3widget->SetStereoSeparation(static_cast<float>(.07));
    UnsetAllStereo();
    ui->actionHigh->setChecked(true);
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionVery_High_triggered
 */
void MainWindow::on_actionVery_High_triggered()
{
    gl3widget->SetStereoSeparation(static_cast<float>(.10));
    UnsetAllStereo();
    ui->actionVery_High->setChecked(true);
    UpdateGL();
}

//Functions for drawing object tree
/**
 * @brief MainWindow::RefreshOneItem
 * @param item
 * @param i
 */
void MainWindow::RefreshOneItem(QTreeWidgetItem *item, int i)
{
    const ProjectPtr project = requireProject();
    if (i < 0) return;
    //We need
    //0 - Name
    //1 - Show
    //2 - Key
    //3 - Colour
    //4 - Fidelity
    //5 - Transparency
    //6 - Island Removal
    //7 - Smoothing
    //8 - Shininess

    //Sort out colour box (2)
    QLabel *test = new ColourSwatchLabel(QColor(project->objects()[i]->Colour[0], project->objects()[i]->Colour[1], project->objects()[i]->Colour[2]));

    if (project->objects()[i]->IsGroup)
    {
        QLabel *l = new QLabel("");
        ui->treeWidget->setItemWidget (item, 3, l);
    }
    else
        ui->treeWidget->setItemWidget (item, 3, test);

    QString KeySt(project->objects()[i]->Key);
    if (project->objects()[i]->Key == nullptr)
    {
        KeySt = "[-]";
    }

    QString ResampleSt;
    QTextStream rs(&ResampleSt);
    rs << project->objects()[i]->Resample << "%";

    // This forces models with blank or missing object names to have something
    if (project->objects()[i]->Name.isEmpty() || project->objects()[i]->Name.isNull())
    {
        item->setText(0, QString ("Unknown %1").arg(i));
    }
    else
    {
        item->setText(0, project->objects()[i]->Name);
    }

    auto themedPixmap = [](const QString &iconName) -> QPixmap {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    show->setAlignment(Qt::AlignCenter);
    if (project->objects()[i]->Visible)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    ui->treeWidget->setItemWidget(item, 1, show);

    item->setText(2, KeySt);

    if (project->objects()[i]->IsGroup)
    {
        item->setText(4, "");
        item->setText(5, "");
        item->setText(6, "");
        item->setText(7, "");
        item->setText(8, "");
        item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    }
    else
    {
        item->setText(4, ResampleSt);

        //Transparency
        QString t;
        if (project->objects()[i]->Transparency == 0) t = "Off";
        if (project->objects()[i]->Transparency == 1) t = "Low";
        if (project->objects()[i]->Transparency == 2) t = "Lowish";
        if (project->objects()[i]->Transparency == 3) t = "Med";
        if (project->objects()[i]->Transparency == 4) t = "High";
        if (project->objects()[i]->Transparency < 0) t = QString::asprintf("Custom (%d%%)", 0 - project->objects()[i]->Transparency);
        item->setText(5, t);

        if (project->objects()[i]->IslandRemoval == 0) t = "Off";
        if (project->objects()[i]->IslandRemoval == 1) t = "Remove Tiny";
        if (project->objects()[i]->IslandRemoval == 2) t = "Remove Small";
        if (project->objects()[i]->IslandRemoval == 3) t = "Remove Medium";
        if (project->objects()[i]->IslandRemoval == 4) t = "Remove Large";
        if (project->objects()[i]->IslandRemoval == 5) t = "Remove All";
        if (project->objects()[i]->IslandRemoval < 0) t = QString::asprintf("Custom (%d)", 0 - project->objects()[i]->IslandRemoval);
        item->setText(6, t);

        if (project->objects()[i]->Smoothing == 0) t = "Off";
        if (project->objects()[i]->Smoothing == 1) t = "Very weak";
        if (project->objects()[i]->Smoothing == 2) t = "Weak";
        if (project->objects()[i]->Smoothing == 3) t = "Medium";
        if (project->objects()[i]->Smoothing == 4) t = "Strongish";
        if (project->objects()[i]->Smoothing == 5) t = "Strong";
        if (project->objects()[i]->Smoothing == 6) t = "Strongest";
        if (project->objects()[i]->Smoothing < 0) t = QString::asprintf("Custom (%d)", 0 - project->objects()[i]->Smoothing);
        item->setText(7, t);

        if (project->objects()[i]->Shininess == 0) t = "Off";
        if (project->objects()[i]->Shininess == 1) t = "Less";
        if (project->objects()[i]->Shininess == 2) t = "Default";
        if (project->objects()[i]->Shininess == 3) t = "Full";
        if (project->objects()[i]->Shininess < 0) t = QString::asprintf("Custom (%d%%)", 0 - project->objects()[i]->Shininess);
        item->setText(8, t);
    }

    // Resize tree so name is fully shown
    ui->treeWidget->resizeColumnToContents(0);
}

/**
 * @brief MainWindow::DrawChildObjects
 * @param selflags
 * @param parent
 */
void MainWindow::DrawChildObjects(QList <bool> selflags, int parent)
{
    const ProjectPtr project = requireProject();
    QTreeWidgetItem *item;

    //first find lowest Position in list...
    QList <bool> usedflags;
    for (int i = 0; i < project->objects().count(); i++) usedflags.append(false);
    for (int kloop = 0; kloop < project->objects().count(); kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < project->objects().count(); j++)
        {
            if (project->objects()[j]->Position < lowestval && usedflags[j] == false && project->objects()[j]->Parent() == parent)
            {
                lowestval = project->objects()[j]->Position;
                lowestindex = j;
            }
        }
        int i = lowestindex;

        if (lowestindex >= 0)
        {
            usedflags[i] = true;

            QStringList strings;
            for (int ii = 0; ii < 8; ii++) strings.append("");
            item = new QTreeWidgetItem(strings);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            if (parent == -1) ui->treeWidget->addTopLevelItem(item);
            else project->objects()[parent]->widgetitem->addChild(item);

            RefreshOneItem(item, i);
            if (selflags[i]) item->setSelected(true);
            project->objects()[i]->widgetitem = item; //store pointer
            if (project->objects()[i]->IsGroup) DrawChildObjects(selflags, i);
        }
    }
    return;
}

/**
 * @brief MainWindow::RefreshObjects
 */
void MainWindow::RefreshObjects()
{
    const ProjectPtr project = requireProject();
    if (project->objects().count() == 0)
    {
        ui->treeWidget->clear();
        return;
    }

    //set columwidths
    ui->treeWidget->setUniformRowHeights(true);

    if (project->fileState().isVaxmlMode)
    {
        ui->treeWidget->setColumnHidden(6, true);
        ui->treeWidget->setColumnHidden(7, true);
        ui->treeWidget->setColumnHidden(4, true);
    }

    QList <bool> selflags;

    ui->treeWidget->setUpdatesEnabled(false);

    for (int i = 0; i < project->objects().count(); i++)
    {
        bool sf;
        sf = false;
        if (project->objects()[i]->widgetitem)
        {
            if ((project->objects()[i]->widgetitem)->isSelected())
                sf = true;
            if ((project->objects()[i]->widgetitem)->isExpanded())
                project->objects()[i]->Expanded = true;
            else
                project->objects()[i]->Expanded = false;
        }
        selflags.append(sf);
    }

    ui->treeWidget->clear();
    DrawChildObjects(selflags, -1); //start by drawing root children

    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem && project->objects()[i]->IsGroup)
        {
            if (project->objects()[i]->Expanded) project->objects()[i]->widgetitem->setExpanded(true);
            else project->objects()[i]->widgetitem->setExpanded(false);
        }
    }

    ui->treeWidget->setUpdatesEnabled(true);
    RefreshPieces();
    return;
}

/**
 * @brief MainWindow::RefreshUIFromData
 */
void MainWindow::RefreshUIFromData()
{
    const ProjectPtr project = requireProject();
    //redo the info window
    if (project->spvs().count() == 0) return;

    //First - if there is a title use it for window title
    if (project->information().titles.count() == 1)
        setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->information().titles[0]);
    else
    {
        QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
        setWindowTitle(shortfname);
    }
    ui->infoTreeWidget->clear();

    QTreeWidgetItem *title = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    title->setText(0, "Title");
    QString rootdata = "";
    for (int i = 0; i < project->information().titles.count(); i++)
    {
        QTreeWidgetItem *titleitem = new QTreeWidgetItem();
        titleitem->setText(0, project->information().titles[i]);
        titleitem->setData(0, Qt::UserRole, project->information().titles[i]);
        title->addChild(titleitem);
        rootdata += project->information().titles[i] + "\n";
    }
    title->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(title);

    rootdata = "";
    QTreeWidgetItem *classification = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    classification->setText(0, "Classification");
    for (int i = 0; i < project->information().classificationNames.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem;
        commentitem->setText(0, project->information().classificationRanks[i] + ": " + project->information().classificationNames[i]);
        commentitem->setData(0, Qt::UserRole, + ": " + project->information().classificationNames[i]);
        classification->addChild(commentitem);
        rootdata += project->information().classificationRanks[i] + ": " + project->information().classificationNames[i] + "\n";
    }
    classification->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(classification);

    rootdata = "";
    QTreeWidgetItem *author = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    author->setText(0, "Authors");
    for (int i = 0; i < project->information().authors.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem;
        commentitem->setText(0, project->information().authors[i]);
        commentitem->setData(0, Qt::UserRole, project->information().authors[i]);
        author->addChild(commentitem);
        rootdata += project->information().authors[i] + "\n";
    }
    author->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(author);

    rootdata = "";
    QTreeWidgetItem *reference = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    reference->setText(0, "References");
    for (int i = 0; i < project->information().references.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem;
        commentitem->setText(0, project->information().references[i]);
        commentitem->setData(0, Qt::UserRole, project->information().references[i]);
        reference->addChild(commentitem);
        rootdata += project->information().references[i] + "\n";
    }
    reference->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(reference);

    rootdata = "";
    QTreeWidgetItem *specimen = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    specimen->setText(0, "Specimen");
    for (int i = 0; i < project->information().specimens.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem;
        commentitem->setText(0, project->information().specimens[i]);
        commentitem->setData(0, Qt::UserRole, project->information().specimens[i]);
        specimen->addChild(commentitem);
        rootdata += project->information().specimens[i] + "\n";
    }
    specimen->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(specimen);

    rootdata = "";
    QTreeWidgetItem *provenance = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    provenance->setText(0, "Provenance");
    for (int i = 0; i < project->information().provenances.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem;
        commentitem->setText(0, project->information().provenances[i]);
        commentitem->setData(0, Qt::UserRole, project->information().provenances[i]);
        provenance->addChild(commentitem);
        rootdata += project->information().provenances[i] + "\n";
    }
    provenance->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(provenance);

    QTreeWidgetItem *comments = new QTreeWidgetItem(QTreeWidgetItem::UserType);
    comments->setText(0, "Comments");
    rootdata = "";
    for (int i = 0; i < project->information().comments.count(); i++)
    {
        QTreeWidgetItem *commentitem = new QTreeWidgetItem();
        commentitem->setText(0, project->information().comments[i]);
        commentitem->setData(0, Qt::UserRole, project->information().comments[i]);
        comments->addChild(commentitem);
        rootdata += project->information().comments[i] + "\n";
    }
    comments->setData(0, Qt::UserRole, rootdata);
    ui->infoTreeWidget->addTopLevelItem(comments);

    RedoInfoText();



    //Lighting UI
    updateLightColourButtons();
    ui->dialMainLightXY->setValue(project->viewSettings().mainLightXYAngle);
    ui->mainLightZ->setValue(project->viewSettings().mainLightZPos);
    ui->mainLightPower->setValue(project->viewSettings().mainLightPower);
    ui->dialSecondaryLightXY->setValue(project->viewSettings().secondaryLightXYAngle);
    ui->secondaryLightZ->setValue(project->viewSettings().secondaryLightZPos);
    ui->secondaryLightPower->setValue(project->viewSettings().secondaryLightPower);
    if (project->viewSettings().secondaryLightActive)
        ui->chkSecondaryLightActive->setCheckState(Qt::Checked);
    else
        ui->chkSecondaryLightActive->setCheckState(Qt::Unchecked);
    if (project->viewSettings().headlightActive)
        ui->chkHeadlightActive->setCheckState(Qt::Checked);
    else
        ui->chkHeadlightActive->setCheckState(Qt::Unchecked);

    ui->cmbShadowsMain->setCurrentIndex((int)project->viewSettings().mainLightShadows);
    ui->cmbShadowsSecondary->setCurrentIndex((int)project->viewSettings().secondaryLightShadows);
}

/**
 * @brief MainWindow::RedoInfoText
 */
void MainWindow::RedoInfoText()
{
    ui->infoText->setPlainText("");
    QString text;
    if (ui->infoTreeWidget->selectedItems().count() != 1) return;
    text = ui->infoTreeWidget->selectedItems().at(0)->data(0, Qt::UserRole).toString();
    ui->infoText->setPlainText(text);
}

/**
 * @brief MainWindow::on_infoTreeWidget_itemSelectionChanged
 */
void MainWindow::on_infoTreeWidget_itemSelectionChanged()
{
    RedoInfoText();
}

/**
 * @brief MainWindow::on_infoTreeWidget_itemDoubleClicked
 * @param item
 * @param column
 */
void MainWindow::on_infoTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    Q_UNUSED(column)

    if (project->fileState().isVaxmlMode) return; //disabled in VAXML mode
    project->fileState().isFileDirty = true;

    //work out if this is a root or child item
    if (item->type() == QTreeWidgetItem::UserType)
    {
        //a category
        QString title;
        if (item->text(0) == "Title") title = "title";
        if (item->text(0) == "Comments") title = "comment";
        if (item->text(0) == "Authors") title = "author";
        if (item->text(0) == "References") title = "reference";
        if (item->text(0) == "Provenance") title = "provenance note";
        if (item->text(0) == "Specimen") title = "specimen note";
        if (item->text(0) == "Classification") title = "classification";
        //it's an add item
        if (title == "title" && project->information().titles.count() != 0)
        {
            QMessageBox::warning(this, "Only one title!", "Only one title is allowed", QMessageBox::Ok);
            return;
        }

        if (title == "classification")
        {
            FilterKeys = false;
            QString text1 = QInputDialog::getText(this, "Classification item", "Rank:", QLineEdit::Normal, "");
            QString text2 = QInputDialog::getText(this, "Classification item", "Name:", QLineEdit::Normal, "");
            FilterKeys = true;
            project->information().classificationRanks.append(text1);
            project->information().classificationNames.append(text2);

            RefreshUIFromData();
        }
        else
        {
            FilterKeys = false;
            QString text = QInputDialog::getText(this, "New " + title, "Enter text for new " + title);
            FilterKeys = true;
            if (text.length() > 0)
            {
                if (item->text(0) == "Title") project->information().titles.append(text);
                if (item->text(0) == "Comments") project->information().comments.append(text);
                if (item->text(0) == "Authors") project->information().authors.append(text);
                if (item->text(0) == "References") project->information().references.append(text);
                if (item->text(0) == "Provenance") project->information().provenances.append(text);
                if (item->text(0) == "Specimen") project->information().specimens.append(text);
                RefreshUIFromData();
            }
        }
    }
    else //A data item
    {
        QString oldtext = item->text(0);
        QString title;
        if (item->parent()->text(0) == "Title") title = "title";
        if (item->parent()->text(0) == "Comments") title = "comment";
        if (item->parent()->text(0) == "Authors") title = "author";
        if (item->parent()->text(0) == "References") title = "reference";
        if (item->parent()->text(0) == "Specimen") title = "specimen note";
        if (item->parent()->text(0) == "Provenance") title = "provenance note";
        if (item->parent()->text(0) == "Classification") title = "classification";
        //it's an add item
        if (title == "classification")
        {
            FilterKeys = false;
            QString text1 = QInputDialog::getText(this, "Edit classification item", "Rank:", QLineEdit::Normal, "");
            QString text2 = QInputDialog::getText(this, "Edit classification item", "Name:", QLineEdit::Normal, "");
            FilterKeys = true;

            for (int i = 0; i < project->information().classificationRanks.count(); i++) if (project->information().classificationRanks[i] + ": " + project->information().classificationNames[i] == oldtext)
                {
                    project->information().classificationRanks[i] = text1;
                    project->information().classificationNames[i] = text2;
                }

            RefreshUIFromData();
        }
        else
        {
            FilterKeys = false;
            QString text = QInputDialog::getText(this, "Edit " + title, "Modify text for " + title, QLineEdit::Normal, item->text(0));
            FilterKeys = true;

            if (text.length() > 0)
            {
                if (item->parent()->text(0) == "Title")
                    for (int i = 0; i < project->information().titles.count(); i++) if (project->information().titles[i] == oldtext) project->information().titles[i] = text;
                if (item->parent()->text(0) == "Comments")
                    for (int i = 0; i < project->information().comments.count(); i++) if (project->information().comments[i] == oldtext) project->information().comments[i] = text;
                if (item->parent()->text(0) == "Authors")
                    for (int i = 0; i < project->information().authors.count(); i++) if (project->information().authors[i] == oldtext) project->information().authors[i] = text;
                if (item->parent()->text(0) == "Specimen")
                    for (int i = 0; i < project->information().specimens.count(); i++) if (project->information().specimens[i] == oldtext) project->information().specimens[i] = text;
                if (item->parent()->text(0) == "Provenance")
                    for (int i = 0; i < project->information().provenances.count(); i++) if (project->information().provenances[i] == oldtext) project->information().provenances[i] = text;
                if (item->parent()->text(0) == "References")
                    for (int i = 0; i < project->information().references.count(); i++) if (project->information().references[i] == oldtext) project->information().references[i] = text;

                RefreshUIFromData();
            }
        }
    }
}

/**
 * @brief MainWindow::deleteinfo
 */
void MainWindow::deleteinfo()
{
    const ProjectPtr project = requireProject();
    if (ui->infoTreeWidget->isVisible() == false) return;
    if (ui->infoTreeWidget->selectedItems().count() != 1) return;
    if (project->fileState().isVaxmlMode) return;
    QTreeWidgetItem *item = ui->infoTreeWidget->selectedItems().at(0);

    QString oldtext = item->text(0);
    QString title;
    if (item->text(0) == "Title") title = "title";
    if (item->text(0) == "Comments") title = "comment";
    if (item->text(0) == "Authors") title = "author";
    if (item->text(0) == "Provenance") title = "provenance note";
    if (item->text(0) == "Specimen") title = "specimen note";
    if (item->text(0) == "References") title = "reference";
    if (item->text(0) == "Classification") title = "classification item";

    if (item->type() == QTreeWidgetItem::UserType)
    //all of something
    {
        if (item->text(0) == "Comments") title = "comment";
        if (item->text(0) == "Title") title = "title";
        if (item->text(0) == "Authors") title = "author";
        if (item->text(0) == "Provenance") title = "provenance note";
        if (item->text(0) == "Specimen") title = "specimen note";
        if (item->text(0) == "References") title = "reference";
        if (item->text(0) == "Classification") title = "classification item";

        if (QMessageBox::question(this, "Delete", "Delete ALL " + title + "s?", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            if (item->text(0) == "Title") project->information().titles.clear();
            if (item->text(0) == "Comments") project->information().comments.clear();
            if (item->text(0) == "Authors")  project->information().authors.clear();
            if (item->text(0) == "Specimen")  project->information().specimens.clear();
            if (item->text(0) == "Provenance")  project->information().provenances.clear();
            if (item->text(0) == "References") project->information().references.clear();
            if (item->text(0) == "Classification")
            {
                project->information().classificationNames.clear();
                project->information().classificationRanks.clear();
            }
            RefreshUIFromData();
        }
    }
    else
    //single item
    {
        if (item->parent()->text(0) == "Title") title = "title";
        if (item->parent()->text(0) == "Comments") title = "comment";
        if (item->parent()->text(0) == "Authors") title = "author";
        if (item->parent()->text(0) == "References") title = "reference";
        if (item->text(0) == "Provenance") title = "provenance note";
        if (item->text(0) == "Specimen") title = "specimen note";
        if (item->parent()->text(0) == "Classification") title = "classification item";

        if (QMessageBox::question(this, "Delete", "Really delete " + title + "?", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
        {
            if (item->parent()->text(0) == "Title") project->information().titles.clear();

            if (item->parent()->text(0) == "Comments")
                for (int i = 0; i < project->information().comments.count(); i++) if (project->information().comments[i] == oldtext)
                    {
                        project->information().comments.removeAt(i);
                        break;
                    }
            if (item->parent()->text(0) == "Authors")
                for (int i = 0; i < project->information().authors.count(); i++) if (project->information().authors[i] == oldtext)
                    {
                        project->information().authors.removeAt(i);
                        break;
                    }
            if (item->parent()->text(0) == "Specimen")
                for (int i = 0; i < project->information().specimens.count(); i++) if (project->information().specimens[i] == oldtext)
                    {
                        project->information().specimens.removeAt(i);
                        break;
                    }
            if (item->parent()->text(0) == "Provenance")
                for (int i = 0; i < project->information().provenances.count(); i++) if (project->information().provenances[i] == oldtext)
                    {
                        project->information().provenances.removeAt(i);
                        break;
                    }
            if (item->parent()->text(0) == "References")
                for (int i = 0; i < project->information().references.count(); i++) if (project->information().references[i] == oldtext)
                    {
                        project->information().references.removeAt(i);
                        break;
                    }
            if (item->parent()->text(0) == "Classification")
                for (int i = 0; i < project->information().classificationRanks.count(); i++) if (project->information().classificationRanks[i] + ": " + project->information().classificationNames[i] == oldtext)
                    {
                        project->information().classificationRanks.removeAt(i);
                        project->information().classificationNames.removeAt(i);
                        break;
                    }
            RefreshUIFromData();
        }
    }
}

/**
 * @brief MainWindow::on_treeWidget_itemDoubleClicked
 * Handler for double clicking in my list
 *
 * @param item
 * @param column
 */
void MainWindow::on_treeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    //We need
    //0 - Name
    //1 - Show
    //2 - Key
    //3 - Colour
    //4 - Resample/Simplify

    //Currently not handled for everything else

    //First find index of item
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (item == project->objects()[i]->widgetitem) //found it
        {
            if (column == 0)
            {
                FilterKeys = false;
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, project->objects()[i]->Name);
                FilterKeys = true;

                if (temp != "")
                {
                    project->objects()[i]->Name = temp;
                    project->fileState().isFileDirty = true;
                }

                RefreshObjects();
            }

            if (column == 1)
            {
                project->objects()[i]->Visible = !(project->objects()[i]->Visible);
                project->fileState().isFileDirty = true;
                RefreshOneItem(item, i);
                UpdateGL();
            }

            if (column == 2) //Key
            {
                QStringList items;
                items << "[None]" << "A" << "B" << "C" << "D" << "E" << "F" << "G" << "H" << "I" << "J" << "K" << "L" << "M" << "N" << "O" << "P" << "Q" << "R" << "S" << "T" << "U" << "V" << "W" << "X" << "Y" << "Z";
                items << "0" << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";

                bool ok;

                int asc = static_cast<char>((project->objects()[i]->Key).toLatin1());
                if (asc >= 65 && asc <= 90) asc -= 64;
                else if (asc >= 48 && asc <= 57) asc -= 21;
                FilterKeys = false;

                QString qitem = QInputDialog::getItem(this, tr("Shortcut Key"),
                                                      "", items, asc, false, &ok);
                FilterKeys = true;

                if (ok && !qitem.isEmpty())
                {
                    project->fileState().isFileDirty = true;
                    if (qitem == "[None]") project->objects()[i]->Key = QChar(0);
                    else project->objects()[i]->Key = QChar(qitem.toLatin1()[0]);
                }
                RefreshOneItem(item, i);
            }

            //Is this a group?
            if (project->objects()[i]->IsGroup) return; //don't check colour or resample
            if (column == 3) //colour
            {
                QColor newcol;
                FilterKeys = false;

                newcol = QColorDialog::getColor(QColor(project->objects()[i]->Colour[0], project->objects()[i]->Colour[1], project->objects()[i]->Colour[2]));
                FilterKeys = true;

                if (newcol.isValid())
                {
                    project->fileState().isFileDirty = true;
                    project->objects()[i]->Colour[0] = static_cast<uchar>(newcol.red());
                    project->objects()[i]->Colour[1] = static_cast<uchar>(newcol.green());
                    project->objects()[i]->Colour[2] = static_cast<uchar>(newcol.blue());
                    RefreshOneItem(item, i);
                    UpdateGL();
                }
            }

            if (column == 4)
            {
                SetResample();
            }
        }
    }
}

/**
 * @brief MainWindow::SetResample
 * For all selected objects set new resample %age
 */
void MainWindow::SetResample()
{
    const ProjectPtr project = requireProject();
    bool flag;
    FilterKeys = false;

    int temp = QInputDialog::getInt (this, "Fidelity Percentage", "Enter new fidelity value for all selected objects", 50, 10, 100, 5, &flag);;
    FilterKeys = true;
    if (flag)
    {
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->widgetitem->isSelected())
            {
                project->objects()[i]->Resample = temp;
                project->objects()[i]->Dirty = true;
                project->fileState().isFileDirty = true;
            }
        }
        RefreshObjects();
        if (project->options().autoResurface && ui->actionResurface_Now->isEnabled()) on_actionResurface_Now_triggered();
    }
}

/**
 * @brief MainWindow::on_actionSet_Resampling_triggered
 */
void MainWindow::on_actionSet_Resampling_triggered()
{
    SetResample();
}

/**
 * @brief MainWindow::on_actionOff_triggered
 */
void MainWindow::on_actionOff_triggered()
{
    SetSmoothing(0);
};

/**
 * @brief MainWindow::on_actionVery_Weak_triggered
 */
void MainWindow::on_actionVery_Weak_triggered()
{
    SetSmoothing(1);
};

/**
 * @brief MainWindow::on_actionWeak_triggered
 */
void MainWindow::on_actionWeak_triggered()
{
    SetSmoothing(2);
};

/**
 * @brief MainWindow::on_actionMedium_2_triggered
 */
void MainWindow::on_actionMedium_2_triggered()
{
    SetSmoothing(3);
}

/**
 * @brief MainWindow::on_actionStrongish_triggered
 */
void MainWindow::on_actionStrongish_triggered()
{
    SetSmoothing(4);
};

/**
 * @brief MainWindow::on_actionStrong_triggered
 */
void MainWindow::on_actionStrong_triggered()
{
    SetSmoothing(5);
};

/**
 * @brief MainWindow::on_actionStrongest_triggered
 */
void MainWindow::on_actionStrongest_triggered()
{
    SetSmoothing(6);
};

/**
 * @brief MainWindow::on_actionSmoothing_Custom_triggered
 */
void MainWindow::on_actionSmoothing_Custom_triggered()
{
    bool flag;
    FilterKeys = false;
    int temp = QInputDialog::getInt (this, "Smoothing", "Enter custom number of smoothing iterations. Normal range is 0 to 100, but up to 500 are supported.", 20, 0, 500, 1, &flag);
    FilterKeys = true;
    if (flag) SetSmoothing(0 - temp);
}

/**
 * @brief MainWindow::on_actionOff_2_triggered
 */
void MainWindow::on_actionOff_2_triggered()
{
    SetIslands(0);
};

/**
 * @brief MainWindow::on_actionRemove_Tiny_triggered
 */
void MainWindow::on_actionRemove_Tiny_triggered()
{
    SetIslands(1);
};

/**
 * @brief MainWindow::on_actionRemove_Small_triggered
 */
void MainWindow::on_actionRemove_Small_triggered()
{
    SetIslands(2);
};

/**
 * @brief MainWindow::on_actionRemove_Medium_triggered
 */
void MainWindow::on_actionRemove_Medium_triggered()
{
    SetIslands(3);
};

/**
 * @brief MainWindow::on_actionRemove_Large_triggered
 */
void MainWindow::on_actionRemove_Large_triggered()
{
    SetIslands(4);
};

/**
 * @brief MainWindow::on_actionRemove_All_triggered
 */
void MainWindow::on_actionRemove_All_triggered()
{
    SetIslands(5);
};

/**
 * @brief MainWindow::on_actionIsland_Removal_Custom_triggered
 */
void MainWindow::on_actionIsland_Removal_Custom_triggered()
{
    bool flag;
    FilterKeys = false;
    int temp = QInputDialog::getInt (this, "Island Removal", "Enter cut-off size; islands with fewer triangles with this will be removed.", 20, 0, 999999999, 1, &flag);
    FilterKeys = true;

    if (flag) SetIslands(0 - temp);
}

/**
 * @brief MainWindow::SetSmoothing
 * @param v
 */
void MainWindow::SetSmoothing(int v)
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected())
        {
            project->objects()[i]->Smoothing = v;
            project->fileState().isFileDirty = true;
            project->objects()[i]->Dirty = true;
        }
    }
    RefreshObjects();
    if (project->options().autoResurface && ui->actionResurface_Now->isEnabled()) on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::SetIslands
 * @param v
 */
void MainWindow::SetIslands(int v)
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected())
        {
            project->objects()[i]->IslandRemoval = v;
            project->fileState().isFileDirty = true;
            project->objects()[i]->Dirty = true;
        }
    }
    RefreshObjects();
    if (project->options().autoResurface && ui->actionResurface_Now->isEnabled()) on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::SetTrans
 * @param v
 */
void MainWindow::SetTrans(int v)
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected())
        {
            project->fileState().isFileDirty = true;
            project->objects()[i]->Transparency = v;
        }
    }
    RefreshObjects();
    UpdateGL();
}

/**
 * @brief MainWindow::SetShininess
 * @param s
 */
void MainWindow::SetShininess(int s)
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected())
        {
            project->fileState().isFileDirty = true;
            project->objects()[i]->Shininess = s;
        }
    }
    RefreshObjects();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionResurface_Now_triggered
 */
void MainWindow::on_actionResurface_Now_triggered()
{
    const ProjectPtr project = requireProject();
    {
        //show prog bars if needbe
        if (ui->actionProgress_Bars->isChecked() == false && project->fileState().isVaxmlMode == true)
        {
            ui->actionProgress_Bars->setEnabled(false);
            ui->ProgressDock->setVisible(true);
        }
        if (project->fileState().isVaxmlMode == false) mainWindow->DisableRenderCommands();
        //How many to change?
        int ObjectsRedoing = 0;
        for (int i = 0; i < project->objects().count(); i++) if (project->objects()[i]->Dirty && project->objects()[i]->IsGroup == false) ObjectsRedoing++;

        int ThisObject = 0;

        //have to clear VBOs first or there are problems
        gl3widget->makeCurrent();
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->Dirty)
            {
                project->objects()[i]->clearDrawnSurface();
            }
        }

        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->Dirty)
            {
                project->objects()[i]->ForceUpdates(*this, ThisObject++, ObjectsRedoing);
                UpdateGL();
            }
        }

        ui->OutputLabelOverall->setText("Complete");
        ui->ProgBarOverall->setValue(100);

        if (project->fileState().isVaxmlMode == false) mainWindow->EnableRenderCommands();
        if (ui->actionProgress_Bars->isChecked() == false && project->fileState().isVaxmlMode == true)
        {
            ui->actionProgress_Bars->setEnabled(true);
            ui->ProgressDock->setVisible(false);
        }
    }
}

/**
 * @brief MainWindow::on_actionOpaque_2_triggered
 */
void  MainWindow::on_actionOpaque_2_triggered()
{
    SetTrans(0);
};

/**
 * @brief MainWindow::on_action75_Opaque_2_triggered
 */
void  MainWindow::on_action75_Opaque_2_triggered()
{
    SetTrans(1);
};

/**
 * @brief MainWindow::on_action62_Opaque_triggered
 */
void  MainWindow::on_action62_Opaque_triggered()
{
    SetTrans(2);
};

/**
 * @brief MainWindow::on_action50_Opaque_triggered
 */
void  MainWindow::on_action50_Opaque_triggered()
{
    SetTrans(3);
};

/**
 * @brief MainWindow::on_action25_Opaque_triggered
 */
void  MainWindow::on_action25_Opaque_triggered()
{
    SetTrans(4);
};

/**
 * @brief MainWindow::on_actionTransparency_Custom_triggered
 */
void  MainWindow::on_actionTransparency_Custom_triggered()
{
    bool flag;
    FilterKeys = false;
    int temp = QInputDialog::getInt (this, "Transparency", "Enter custom transparency percentage from 0 (opaque) to 99 for all selected objects", 50, 0, 99, 1, &flag);
    FilterKeys = true;
    if (flag) SetTrans(0 - temp);
}

/**
 * @brief MainWindow::on_actionMatte_triggered
 */
void  MainWindow::on_actionMatte_triggered()
{
    SetShininess(0);
};

/**
 * @brief MainWindow::on_actionSlightly_Shiny_triggered
 */
void  MainWindow::on_actionSlightly_Shiny_triggered()
{
    SetShininess(1);
};

/**
 * @brief MainWindow::on_actionFairly_Shiny_triggered
 */
void  MainWindow::on_actionFairly_Shiny_triggered()
{
    SetShininess(2);
};

/**
 * @brief MainWindow::on_actionShiny_triggered
 */
void  MainWindow::on_actionShiny_triggered()
{
    SetShininess(3);
};

/**
 * @brief MainWindow::on_actionShininessCustom_triggered
 */
void  MainWindow::on_actionShininessCustom_triggered()
{
    bool flag;
    FilterKeys = false;
    int temp = QInputDialog::getInt (this, "Shininess Percentage", "Enter custom shininess percentage from 0 to 100 for all selected objects", 50, 0, 100, 1, &flag);
    FilterKeys = true;
    if (flag) SetShininess(0 - temp);
}

/**
 * @brief MainWindow::EnableRenderCommands
 */
void MainWindow::EnableRenderCommands()
{
    const ProjectPtr project = requireProject();
    //qDebug()<<"Here";
    ui->actionAuto_Resurface->setEnabled(true);
    ui->actionResurface_Now->setEnabled(true);
    ui->actionOff->setEnabled(true);
    ui->actionMedium_2->setEnabled(true);
    ui->actionOff_2->setEnabled(true);
    ui->actionRemove_All->setEnabled(true);
    ui->actionRemove_Large->setEnabled(true);
    ui->actionRemove_Medium->setEnabled(true);
    ui->actionRemove_Small->setEnabled(true);
    ui->actionRemove_Tiny->setEnabled(true);
    ui->actionSet_Resampling->setEnabled(true);
    ui->actionQuadric_Fidelity_Reduction->setEnabled(true);
    ui->actionRemove_Piece->setEnabled(true);
    ui->actionImport_Replacement->setEnabled(true);
    ui->actionSmoothing_Custom->setEnabled(true);
    ui->actionIsland_Removal_Custom->setEnabled(true);
    ui->actionStrong->setEnabled(true);
    ui->actionStrongest->setEnabled(true);
    ui->actionStrongish->setEnabled(true);
    ui->actionVery_Weak->setEnabled(true);
    ui->actionWeak->setEnabled(true);
    ui->actionSave_Presurfaced->setEnabled(true);
    ui->actionSave_Finalised_As->setEnabled(true);

    if (project->fileState().isSP2) ui->actionSave_Changes->setEnabled(false);
    else ui->actionSave_Changes->setEnabled(true);
    ui->actionSave_As->setEnabled(true);
    ui->actionSTL->setEnabled(true);
    ui->actionDXF->setEnabled(true);
    ui->actionExport_as_OBJ->setEnabled(true);
    ui->actionExport_as_FBX->setEnabled(true);
    ui->actionExport_as_Blend->setEnabled(BlenderBridge::isBlenderAvailable());
    ui->actionImport_SPV->setEnabled(true);

    ui->actionAANone->setEnabled(true);
    ui->action2x->setEnabled(true);
    ui->action4x->setEnabled(true);
    ui->action8x->setEnabled(true);
    ui->action16x->setEnabled(true);

    m_isEnablingRenderCommands = true;
    qApp->processEvents();
    m_isEnablingRenderCommands = false;
}

bool MainWindow::isEnablingRenderCommands() const
{
    return m_isEnablingRenderCommands;
}

/**
 * @brief MainWindow::DisableRenderCommands
 */
void MainWindow::DisableRenderCommands()
{
    //qDebug() << "[Where I'm I?] In DisableRenderCommands";

    ui->actionAuto_Resurface->setEnabled(false);
    ui->actionResurface_Now->setEnabled(false);
    ui->actionOff->setEnabled(false);
    ui->actionMedium_2->setEnabled(false);
    ui->actionOff_2->setEnabled(false);
    ui->actionRemove_All->setEnabled(false);
    ui->actionRemove_Large->setEnabled(false);
    ui->actionRemove_Medium->setEnabled(false);
    ui->actionRemove_Small->setEnabled(false);
    ui->actionRemove_Tiny->setEnabled(false);
    ui->actionSet_Resampling->setEnabled(false);
    ui->actionQuadric_Fidelity_Reduction->setEnabled(false);
    ui->actionRemove_Piece->setEnabled(false);
    ui->actionImport_Replacement->setEnabled(false);

    ui->actionStrong->setEnabled(false);
    ui->actionStrongest->setEnabled(false);
    ui->actionStrongish->setEnabled(false);
    ui->actionVery_Weak->setEnabled(false);
    ui->actionWeak->setEnabled(false);
    ui->actionSave_Presurfaced->setEnabled(false);
    ui->actionSave_Finalised_As->setEnabled(false);
    ui->actionSave_Changes->setEnabled(false);
    ui->actionSave_As->setEnabled(false);
    ui->actionSTL->setEnabled(false);
    ui->actionDXF->setEnabled(false);
    ui->actionExport_as_OBJ->setEnabled(false);
    ui->actionExport_as_FBX->setEnabled(false);
    ui->actionExport_as_Blend->setEnabled(false);
    ui->actionImport_SPV->setEnabled(false);
    ui->actionAuto_Spin->setChecked(false);

    ui->actionAANone->setEnabled(false);
    ui->action2x->setEnabled(false);
    ui->action4x->setEnabled(false);
    ui->action8x->setEnabled(false);
    ui->action16x->setEnabled(false);

    ui->actionIsland_Removal_Custom->setEnabled(false);
    ui->actionSmoothing_Custom->setEnabled(false);
    qApp->processEvents();
}

/**
 * @brief MainWindow::on_actionObject_Panel_triggered
 */
void MainWindow::on_actionObject_Panel_triggered()
{
    if (ui->actionObject_Panel->isChecked())
    {
        ui->dockWidget->setVisible(true);
    }
    else
    {
        ui->dockWidget->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionOrthographic_View_triggered
 */
void MainWindow::on_actionOrthographic_View_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionPieces_Panel_triggered
 */
void  MainWindow::on_actionPieces_Panel_triggered()
{
    if (ui->actionPieces_Panel->isChecked())
    {
        ui->dockWidgetPieces->setVisible(true);
    }
    else
    {
        ui->dockWidgetPieces->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionAbout_triggered
 */
void MainWindow::on_actionAbout_triggered()
{
    aboutdialog d;
    FilterKeys = false;
    d.exec();
    FilterKeys = true;
}

/**
 * @brief MainWindow::on_actionCheck_for_Updates_triggered
 */
void MainWindow::on_actionCheck_for_Updates_triggered()
{
    NetModule *netModule = new NetModule(this);
    netModule->checkForNewManual();
}

/**
 * @brief MainWindow::on_actionTestCrashHandler_triggered
 * Tests the crash handler by triggering an intentional crash.
 */
void MainWindow::on_actionTestCrashHandler_triggered()
{
    if (QMessageBox::question(this, QStringLiteral("Test Crash Handler"),
        QStringLiteral("This will intentionally crash the application to test the crash handler.\n\n"
                       "Continue?"))
        == QMessageBox::Yes)
    {
        CrashDetector::testCrash(QStringLiteral("SPIERSview"));
    }
}

/**
 * @brief MainWindow::on_actionQuick_Guide_triggered
 */
void MainWindow::on_actionQuick_Guide_triggered()
{
    QuickHelpBox d;
    d.exec();
}

/**
 * @brief MainWindow::on_actionInfo_triggered
 */
void MainWindow::on_actionInfo_triggered()
{
    if (ui->actionInfo->isChecked())
    {
        ui->InfoDock->setVisible(true);
    }
    else
    {
        ui->InfoDock->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionProgress_Bars_triggered
 */
void MainWindow::on_actionProgress_Bars_triggered()
{
    if (ui->actionProgress_Bars->isChecked())
    {
        ui->ProgressDock->setVisible(true);
    }
    else
    {
        ui->ProgressDock->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionAnimation_Panel_triggered
 */
void MainWindow::on_actionAnimation_Panel_triggered()
{
    if (ui->actionAnimation_Panel->isChecked())
    {
        ui->AnimDock->setVisible(true);
    }
    else
    {
        ui->AnimDock->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionClip_Controls_triggered
 */
void MainWindow::on_actionClip_Controls_triggered()
{
    if (ui->actionClip_Controls->isChecked())
    {
        ui->ClipDock->setVisible(true);
    }
    else
    {
        ui->ClipDock->setVisible(false);
    }
}

/**
 * @brief MainWindow::on_actionSave_Changes_triggered
 */
void MainWindow::on_actionSave_Changes_triggered()
{
    const ProjectPtr project = requireProject();
    bool flag = false;
    if (project->fileState().containsPresurfaced && !project->fileState().containsNonPresurfaced) flag = true;
    if (!project->fileState().containsPresurfaced && project->fileState().containsNonPresurfaced) flag = false;
    if (project->fileState().containsPresurfaced && project->fileState().containsNonPresurfaced)
    {
        if (QMessageBox::question(
                this,
                "Ambiguous save",
                "This file contains items with both presurfaced and compact data. Proceeding will save as compact - is this OK?",
                QMessageBox::Yes | QMessageBox::No
                ) != QMessageBox::Yes) return;
    }

    SPVWriter w(*project, *this);
    if (w.writeFile(flag)) ui->statusBar->showMessage("Save Complete");
    project->fileState().isFileDirty = false;

    ui->OutputLabelOverall->setText("Saved");
}

/**
 * @brief MainWindow::on_actionSave_As_triggered
 */
void MainWindow::on_actionSave_As_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath;
    cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));

    FilterKeys = false;

    QString f = QFileDialog::getSaveFileName(
        this,
        tr("Save File (Compact Mode)"),
        cpath,
        tr("SPV files (*.spv)")
        );
    FilterKeys = true;

    if (f.isEmpty()) return;
    if (!f.endsWith(".spv"))f.append(".spv");
    project->fileState().fileName = f;
    QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
    this->setWindowTitle(shortfname);

    SPVWriter w(*project, *this);
    if (w.writeFile(false)) ui->statusBar->showMessage("Save Complete");

    project->fileState().isFileDirty = false;

    ui->OutputLabelOverall->setText("Saved");
}

/**
 * @brief MainWindow::on_actionSave_Presurfaced_triggered
 */
void MainWindow::on_actionSave_Presurfaced_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath;
    cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));

    FilterKeys = false;
    QString f = QFileDialog::getSaveFileName(
        this,
        tr("Save File (Presurfaced Mode)"),
        cpath,
        tr("SPV files (*.spv)")
        );
    FilterKeys = true;

    if (f.isEmpty()) return;
    if (!f.endsWith(".spv"))f.append(".spv");
    project->fileState().fileName = f;
    QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
    this->setWindowTitle(shortfname);

    SPVWriter w(*project, *this);
    if (w.writeFile(true)) ui->statusBar->showMessage("Save Complete"); //with polydata structures tagged on

    project->fileState().containsPresurfaced = true;
    project->fileState().containsNonPresurfaced = false;
    project->fileState().isFileDirty = false;

    ui->OutputLabelOverall->setText("Saved");

}

/**
 * @brief MainWindow::on_actionDXF_triggered
 */
void MainWindow::on_actionDXF_triggered()
{
    const ProjectPtr project = requireProject();
    FilterKeys = false;

    QString filename = QFileDialog::getSaveFileName(
        this,
        "Filename for DXF export",
        "",
        "DXF files (*.dxf)");
    FilterKeys = true;

    //Now we do a whole load of initialisation!
    if (filename.isNull()) return; //if nothing there, cancel
    if (!filename.endsWith(".dxf"))filename.append(".dxf");

    DisableRenderCommands();

    QFile dxffile(filename);
    if (dxffile.open(QIODevice::WriteOnly | QIODevice::Text) == false)
        QMessageBox::warning(this, "Can't open file for writing", "Error - I can't open the file. Is it write-protected?");
    else
    {
        QTextStream dxf(&dxffile);
        //basic header
        dxf << "999\nCreated by SPIERSview\n0\n";
        dxf << "SECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1006\n9\n$INSBASE\n10\n0.0\n20\n0.0\n30\n0.0\n9\n$EXTMIN\n10\n0.0\n20\n0.0\n9\n$EXTMAX\n10\n1000.0\n20\n1000.0\n0\nENDSEC\n";
        dxf << "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nLTYPE\n70\n1\n0\nLTYPE\n2\nCONTINUOUS\n70\n64\n3\nSolid line\n72\n65\n73\n0\n40\n0.000000\n0\nENDTAB\n0\n";

        //now layer definitions

        //layer header
        dxf << "TABLE\n2\nLAYER\n70\n6\n0\n";
        int counto = 1;
        for (int i = 0; i < project->objects().count(); i++)
            if (!(project->objects()[i]->IsGroup))
            {
                counto++;
                QString name;
                if (project->objects()[i]->Name.isEmpty()) name = QString::asprintf("%d", counto);
                else name = project->objects()[i]->Name;
                dxf << "LAYER\n2\n" << name.toLatin1() << "\n70\n64\n62\n7\n6\nCONTINUOUS\n0\n";
            }

        //last few bits
        dxf << "ENDTAB\n0\nSECTION\n2\nBLOCKS\n0\nENDSEC\n";

        dxf << "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nLTYPE\n70\n1\n0\nLTYPE\n2\nCONTINUOUS\n70\n64\n3\nSolid line\n72\n65\n73\n0";
        dxf << "\n40\n0.0\n0\nENDTAB\n0\nTABLE\n2\nLAYER\n70\n1\n0\nLAYER\n2\nIso\n70\n64\n62\n1\n6\nCONTINUOUS\n0\nENDTAB\n0\nENDSEC\n";

        //setup entities section
        dxf << "0\nSECTION\n2\nENTITIES\n";

        dxf.flush();
        //now do all the objects
        long count = 0;
        for (int i = 0; i < project->objects().count(); i++)
            if (!(project->objects()[i]->IsGroup) && (project->objects()[i]->Visible || project->options().exportHiddenObjects))
            {
                QString status;
                status = QString::asprintf("Exporting object %d of %f", i + 1, project->objects().count());
                ui->OutputLabelOverall->setText(status);
                ui->ProgBarOverall->setValue((i * 100) / project->objects().count());
                //find name
                count += static_cast<long>(project->objects()[i]->WriteDXFfaces(*this, &dxffile));
            }

        ui->OutputLabelOverall->setText("DXF export complete");
        ui->ProgBarOverall->setValue(100);
        dxf << "0\nENDSEC\n0\nEOF\n";
    }
    EnableRenderCommands();
}

/**
 * @brief MainWindow::on_actionSave_Finalised_As_triggered
 */
void MainWindow::on_actionSave_Finalised_As_triggered()
{
    const ProjectPtr project = requireProject();

    QString cpath, oldfname;
    oldfname = cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));
    FilterKeys = false;

    QString f = QFileDialog::getSaveFileName(this, tr("Save File (Finalised Mode)"),
                                             cpath,
                                             tr("SPVF files (*.spvf)"));
    FilterKeys = true;

    if (f.isEmpty()) return;
    if (!f.endsWith(".spvf"))f.append(".spvf");
    project->fileState().fileName = f;

    DisableRenderCommands();

    int objcount = 0;
    for (int i = 0; i < project->objects().count(); i++)
        if (!(project->objects()[i]->IsGroup && (project->objects()[i]->Visible || project->options().exportHiddenObjects))) objcount++;

    VAXML v(*project, *this);
    if (v.writeVAXML(project->fileState().fileName, true) == false)
    {
        EnableRenderCommands();
        return;
    }

    long count = 0;
    for (int i = 0; i < project->objects().count(); i++)
        if (!(project->objects()[i]->IsGroup && (project->objects()[i]->Visible || project->options().exportHiddenObjects)))
        {
            QString status;
            status = QString::asprintf("Saving object %d of %d", i + 1, objcount);
            ui->OutputLabelOverall->setText(status);
            ui->ProgBarOverall->setValue((i * 100) / objcount);

            //find name
            QString fname2;
            fname2 = QString::asprintf("%d", project->objects()[i]->Index + 1);
            if (!(project->objects()[i]->Name.isEmpty()))
            {
                fname2.append("-");
                fname2.append(project->objects()[i]->Name);
            }
            fname2.append(".stl");

            count += static_cast<long>(project->objects()[i]->AppendCompressedFaces(*this, project->fileState().fileName, fname2, &(v.dataout)));
        }

    ui->OutputLabelOverall->setText("SPVF export complete");
    ui->ProgBarOverall->setValue(100);
    setSpecificProgress(100);

    EnableRenderCommands();
    QString shortfname = QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->fileState().fileName.mid(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")) + 1);
    this->setWindowTitle(shortfname);
    project->fileState().fileName = oldfname; //restore project->fileState().fileName for use in save as
}

/**
 * @brief MainWindow::on_actionSTL_triggered
 */
void MainWindow::on_actionSTL_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath, oldfname;
    oldfname = cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));
    FilterKeys = false;

    QString f = QFileDialog::getSaveFileName(this, tr("Save VAXML File"),
                                             cpath,
                                             tr("VAXML files (*.vaxml)"));
    FilterKeys = true;
    if (f.isEmpty()) return;
    if (!f.endsWith(".vaxml"))f.append(".vaxml");
    project->fileState().fileName = f;


    DisableRenderCommands();
    int objcount = 0;
    for (int i = 0; i < project->objects().count(); i++)
        if (!(project->objects()[i]->IsGroup)) objcount++;

    //    //qDebug()<<fname;
    //Now write the vaxml file - use current file name - do first to avoid finding problems after long STL export!
    VAXML v(*project, *this);
    if (v.writeVAXML(project->fileState().fileName, false) == false)
    {
        ui->OutputLabelOverall->setText("VAXML export failed");
        EnableRenderCommands();
        return;
    }
    else
        ui->OutputLabelOverall->setText("VAXML export complete, exporting STL component objects");

    long count = 0;
    for (int i = 0; i < project->objects().count(); i++)
        if (!(project->objects()[i]->IsGroup))
        {
            QString status;
            status = QString::asprintf("Exporting object %d of %d", i + 1, objcount);
            ui->OutputLabelOverall->setText(status);
            ui->ProgBarOverall->setValue((i * 100) / objcount);
            //find name

            QString fname2;
            fname2 = QString::asprintf("%d", project->objects()[i]->Index + 1);
            if (!(project->objects()[i]->Name.isEmpty()))
            {
                fname2.append("-");
                fname2.append(project->objects()[i]->Name);
            }
            fname2.append(".stl");

            QFileInfo fi(project->fileState().fileName);

            fname2 = fi.dir().absolutePath() + "/" + fi.baseName() + "_stl/" + fname2;
            // //qDebug()<<"Outputting"<<fname2<<fi.dir().absolutePath() + "/" + fi.baseName() + "_stl";
            count += static_cast<long>(project->objects()[i]->WriteSTLfaces(*this, fi.dir().absolutePath() + "/" + fi.baseName() + "_stl", fname2));
        }

    ui->OutputLabelOverall->setText("VAXML / STL export complete");
    ui->ProgBarOverall->setValue(100);

    EnableRenderCommands();
    project->fileState().fileName = oldfname; //restore project->fileState().fileName for use in save as
}

/**
 * @brief MainWindow::on_actionAuto_Resurface_triggered
 */
void MainWindow::on_actionAuto_Resurface_triggered()
{
    const ProjectPtr project = requireProject();
    if (project->options().autoResurface) on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::on_actionShow_All_triggered
 */
void MainWindow::on_actionShow_All_triggered()
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)   project->objects()[i]->Visible = true;
    project->fileState().isFileDirty = true;
    RefreshObjects();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionHide_All_triggered
 */
void MainWindow::on_actionHide_All_triggered()
{
    const ProjectPtr project = requireProject();
    //hide everything except groups
    for (int i = 0; i < project->objects().count(); i++)  if (project->objects()[i]->IsGroup == false) project->objects()[i]->Visible = false;
    project->fileState().isFileDirty = true;
    RefreshObjects();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionInvert_Show_triggered
 */
void MainWindow::on_actionInvert_Show_triggered()
{
    const ProjectPtr project = requireProject();
    //First - note what is visible
    QList <bool> visible;
    for (int i = 0; i < project->objects().count(); i++) if (project->objects()[i]->IsGroup) visible.append(false);
        else visible.append(gl3widget->CanISee(i));

    //then go through - turn ON all groups, everything else as in visible list
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->IsGroup) project->objects()[i]->Visible = true;
        else project->objects()[i]->Visible = !visible[i];
    }
    project->fileState().isFileDirty = true;
    RefreshObjects();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionSave_Memory_triggered
 */
void MainWindow::on_actionSave_Memory_triggered()
{
    const ProjectPtr project = requireProject();
    project->fileState().isFileDirty = true;
    if (ui->actionSave_Memory->isChecked())
        for (int i = 0; i < project->objects().count(); i++) project->objects()[i]->CompressPolyData(*this, false);
}

/**
 * @brief MainWindow::on_actionRemove_Piece_triggered
 */
void MainWindow::on_actionRemove_Piece_triggered()
{
    const ProjectPtr project = requireProject();
    if (ui->PiecesList->selectedItems().count() == 0)
    {
        QMessageBox::warning(this, "Can't Delete", "Select a piece to delete first!");
    }
    else if (ui->PiecesList->count() == 1)
    {
        QMessageBox::warning(this, "Can't Delete", "Can't delete the final piece");
    }
    else
    {
        int i = ui->PiecesList->currentRow();
        QString piecename = project->spvs()[i]->filenamenopath;

        QMessageBox msgBox;
        msgBox.setText("Delete a Piece");
        msgBox.setInformativeText("Do you really delete the piece '" + piecename + "?");
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.setDefaultButton(QMessageBox::No);
        int ret = msgBox.exec();
        if (ret == QMessageBox::No) return;

        //OK, we are go!
        KillSPV(i);
    }
}

/**
 * @brief MainWindow::on_actionImport_SPV_triggered
 */
void MainWindow::on_actionImport_SPV_triggered()
{
    const ProjectPtr project = requireProject();
    FilterKeys = false;

    QString ifname = QFileDialog::getOpenFileName(
        this,
        "Select " + QString(PRODUCTNAME) + " file to import",
        "",
        QString(PRODUCTNAME) + " files (*.spv)");
    FilterKeys = true;

    //Now we do a whole load of initialisation!
    if (ifname.isNull()) return; //if nothing there, cancel

    //OK, we have a file. Try
    SPVReader r(*project, *this);
    const bool isRead = r.processFile(ifname);
    showProjectSwitchesInMenus();
    if (!isRead) return;
    project->fileState().isFileDirty = true;
    RefreshUIFromData();
}

/**
 *
 * Sets the menu ticks from the switches the project holds (ProjectOptions, the grid and scale ball in
 * ProjectViewSettings): after a file is read, which sets them.
 *
 **/
void MainWindow::showProjectSwitchesInMenus()
{
    const ProjectPtr project = requireProject();
    const ProjectOptions options = project->options();
    const ProjectViewSettings &view = project->viewSettings();
    ui->actionAuto_Resurface->setChecked(options.autoResurface);
    ui->actionSave_Memory->setChecked(options.saveMemory);
    ui->actionQuadric_Fidelity_Reduction->setChecked(options.quadricFidelityReduction);
    ui->actionExport_Hidden_Objects->setChecked(options.exportHiddenObjects);
    ui->actionShow_Ball_2->setChecked(view.showScaleBall);
    ui->actionShow_Scale_Grid->setChecked(view.showScaleGrid);
    ui->actionShow_Minor_Values->setChecked(view.showMinorGridValues);
    ui->actionShow_Minor_Scale_Lines->setChecked(view.showMinorGridLines);
}

/**
 * @brief MainWindow::KillSPV
 * @param retcode
 */
void MainWindow::KillSPV(int retcode)
{
    const ProjectPtr project = requireProject();
    SPV *s = project->spvs()[retcode];
    //OK. Now a horrible job. Need to remove all objects first. Perhaps go through all non-groups in this SPV and flag them for removal
    for (int i = 0; i < s->ComponentObjects.count(); i++)
        if (!(s->ComponentObjects[i]->IsGroup)) s->ComponentObjects[i]->killme = true;

    //Second, go through the main object list and remove anything flagged(use mutable iterator), deleting it too.
    //Don't have to bother removing stuff from SPVs list, as entire SPV is going to be deleted
    QMutableListIterator<SVObject *> it(project->objects());
    while (it.hasNext())
    {
        SVObject *o = it.next();
        if (o->killme)
        {
            delete o;
            it.remove();
        }
    };

    //Then remove the SPV from the SPVs list and delete that - Put a dealloc in the destructor for stretches at least
    delete project->spvs().takeAt(retcode);

    //remove any empty groups (for each group do a trawl for children. Mark any with none.
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->IsGroup)
        {
            int children = 0; //now count children
            for (int j = 0; j < project->objects().count(); j++)
            {
                if (project->objects()[j]->InGroup == project->objects()[i]->Index) children++;
            }
            if (children == 0) project->objects()[i]->killme = true;
        }
    }

    //Another delete run  - remove any empty groups found
    //first from SPV lists
    for (int i = 0; i < project->spvs().count(); i++)
    {
        QMutableListIterator<SVObject *> it2(project->spvs()[i]->ComponentObjects);
        while (it2.hasNext())
        {
            SVObject *o = it2.next();
            if (o->killme)
            {
                it2.remove();
            }
        };
    }

    //Now from overall item list, this time deleting object
    QMutableListIterator<SVObject *> it2(project->objects());
    while (it2.hasNext())
    {
        SVObject *o = it2.next();
        if (o->killme)
        {
            delete o;
            it2.remove();
        }
    };

    //Newer code to sort out all the indexes:
    //go through entire list of SVobjects
    //Create conversion table of old index to new index just loop through each, put oldindex in oldindexfor[n]
    //Now go through and fix old indices
    //Then go through and fix parents using same lookup table (called InGroup)
    QList <int> indices;

    //work out my lookuptable
    for (int i = 0; i < project->objects().count(); i++)
    {
        int ind = project->objects()[i]->Index;
        //does it exist?
        if (indices.indexOf(ind) == -1) //didn't find item
            indices.append(ind);
    }

    //go through and correct
    for (int i = 0; i < project->objects().count(); i++)
        project->objects()[i]->Index = indices.indexOf(project->objects()[i]->Index);

    //now go through and correct the InGroups
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->InGroup != -1)
            project->objects()[i]->InGroup = indices.indexOf(project->objects()[i]->InGroup);
    }

    project->fileState().isFileDirty = true;
    RefreshObjects();
}

/**
 * @brief MainWindow::on_actionImport_Replacement_triggered
 */
void MainWindow::on_actionImport_Replacement_triggered()
{
    const ProjectPtr project = requireProject();
    //import, but check we have a piece selected first
    if (ui->PiecesList->selectedItems().count() == 0)
    {
        QMessageBox::warning(this, "Can't Replace", "Select a piece to replace first!");
    }
    else
    {
        FilterKeys = false;

        QString ifname = QFileDialog::getOpenFileName(
            this,
            "Select " + QString(PRODUCTNAME) + " file to import",
            "",
            QString(PRODUCTNAME) + " files (*.spv)");
        FilterKeys = true;

        //Now we do a whole load of initialisation!
        if (ifname.isNull()) return; //if nothing there, cancel

        //OK, we have a file. Try
        SPVReader r(*project, *this);
        int retcode = r.processFileReplacement(ifname, ui->PiecesList->currentRow());
        showProjectSwitchesInMenus();
        if (retcode == -2) QMessageBox::warning(this, "Can't Replace", "Replacement file must contain a single piece only");
        if (retcode == -3) QMessageBox::warning(this, "Can't Replace", "Replacement file format too old");

        if (retcode < 0) return;

        KillSPV(retcode);
    }
}

/**
 * @brief MainWindow::RefreshPieces
 */
void MainWindow::RefreshPieces()
{
    const ProjectPtr project = requireProject();
    ui->PiecesList->clear();
    for (int i = 0; i < project->spvs().count(); i++)
    {
        QString name;
        name = QString::asprintf("%d: ", i + 1);
        name.append(project->spvs()[i]->filenamenopath);
        ui->PiecesList->addItem(name);
    }
}

/**
 * @brief MainWindow::on_PiecesList_itemSelectionChanged
 */
void MainWindow::on_PiecesList_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    if (ui->PiecesList->count() < project->spvs().count()) return;
    for (int i = 0; i < project->spvs().count(); i++)
    {
        if (ui->PiecesList->item(i)->isSelected())
        {
            for (int j = 0; j < project->objects().count(); j++)
                project->objects()[j]->widgetitem->setSelected(false);

            for (int j = 0; j < project->spvs()[i]->ComponentObjects.count(); j++)
            {
                project->spvs()[i]->ComponentObjects[j]->widgetitem->setSelected(true);
            }
        }
    }
}

/**
 * @brief MainWindow::on_actionSelect_All_triggered
 */
void MainWindow::on_actionSelect_All_triggered()
{
    const ProjectPtr project = requireProject();
    for (int j = 0; j < project->objects().count(); j++)
        project->objects()[j]->widgetitem->setSelected(true);
}

/**
 * @brief MainWindow::on_actionSelect_None_triggered
 */
void MainWindow::on_actionSelect_None_triggered()
{
    const ProjectPtr project = requireProject();
    for (int j = 0; j < project->objects().count(); j++)
        project->objects()[j]->widgetitem->setSelected(false);
}

/**
 * @brief MainWindow::on_PiecesList_itemDoubleClicked
 * @param item
 */
void MainWindow::on_PiecesList_itemDoubleClicked(QListWidgetItem *item)
{
    const ProjectPtr project = requireProject();
    Q_UNUSED(item)

    int i = ui->PiecesList->currentRow();
    FilterKeys = false;
    QString temp =
        QInputDialog::getText (this, "", "", QLineEdit::Normal, project->spvs()[i]->filenamenopath);
    FilterKeys = true;

    if (temp != "") project->spvs()[i]->filenamenopath = temp;
    RefreshPieces();
}

/**
 * @brief MainWindow::on_actionIncrease_Size_triggered
 */
void MainWindow::on_actionIncrease_Size_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Resize(static_cast<float>(1.003));
    project->fileState().isFileDirty = true;
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionDecrease_Size_triggered
 */
void MainWindow::on_actionDecrease_Size_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->Resize(static_cast<float>(.997));
    project->fileState().isFileDirty = true;
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionReset_Size_triggered
 */
void MainWindow::on_actionReset_Size_triggered()
{
    const ProjectPtr project = requireProject();
    gl3widget->ResetSize();
    project->fileState().isFileDirty = true;
    UpdateGL();
}

/**
 * @brief MainWindow::closeEvent
 * @param event
 */
void MainWindow::closeEvent(QCloseEvent *event)
{
    const ProjectPtr project = requireProject();
    if (project->fileState().isVaxmlMode == true)
    {
        event->accept();
        QCoreApplication::quit();
        return;
    }

    if (!(ui->actionSave_As->isEnabled()))
    {
        //quitting during a surfacing action - confirm
        QMessageBox msgBox;
        msgBox.setText("Processing underway");
        msgBox.setInformativeText("Do you really want to quit while SPIERSview is working? You will not be able to save any changes.");
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Cancel);
        int ret = msgBox.exec();

        if (ret == QMessageBox::Yes)
        {
            QCoreApplication::quit();
        }

        event->ignore();
        return;
    }

    if (project->fileState().isFileDirty)
    {
        QMessageBox msgBox;
        msgBox.setText("Data has beeen modified");
        msgBox.setInformativeText("Do you want to save changes?");
        msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        msgBox.setDefaultButton(QMessageBox::Save);
        int ret = msgBox.exec();
        if (ret == QMessageBox::Save)
        {
            on_actionSave_Changes_triggered();
            event->accept();
            QCoreApplication::quit();
        }
        else if (ret == QMessageBox::Cancel)
        {
            event->ignore();
            return;
        }
        else if (ret == QMessageBox::Discard)
        {
            event->accept();
            QCoreApplication::quit();
        }
    }

    // If this has not been caught above then let close the application
    event->accept();
    QCoreApplication::quit();
}

/**
 * @brief MainWindow::on_action_Move_Up_triggered
 */
void MainWindow::on_action_Move_Up_triggered()
{
    const ProjectPtr project = requireProject();
    QList <QTreeWidgetItem *> selected = ui->treeWidget->selectedItems();
    if (selected.count() != 1) QMessageBox::information(this, "", "Select a single item to move up");
    else
    {
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->widgetitem == selected[0])
            {
                //i is now the correct index
                //find  one to swap with
                int highestval = -1;
                int highindex = -1;
                for (int j = 0; j < project->objects().count(); j++)
                {
                    if ((project->objects()[j]->Position) > highestval && (project->objects()[j]->Position) < project->objects()[i]->Position && (project->objects()[j]->InGroup) == (project->objects()[i]->InGroup))
                    {
                        highestval = project->objects()[j]->Position;
                        highindex = j;
                    }
                }

                if (highindex >= 0)
                {
                    //do the swap
                    int temp = project->objects()[highindex]->Position;
                    project->objects()[highindex]->Position = project->objects()[i]->Position;
                    project->objects()[i]->Position = temp;
                    project->fileState().isFileDirty = true;
                }
            }
        }
    }
    RefreshObjects();
}

/**
 * @brief MainWindow::on_actionMove_Down_triggered
 */
void MainWindow::on_actionMove_Down_triggered()
{
    const ProjectPtr project = requireProject();
    QList <QTreeWidgetItem *> selected = ui->treeWidget->selectedItems();
    if (selected.count() != 1) QMessageBox::information(this, "", "Select a single item to move down");
    else
    {
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->widgetitem == selected[0])
            {
                //i is now the correct index
                //find  one to swap with
                int lowestval = 9999999;
                int lowestindex = -1;
                for (int j = 0; j < project->objects().count(); j++)
                {
                    if ((project->objects()[j]->Position) < lowestval && (project->objects()[j]->Position) > project->objects()[i]->Position && (project->objects()[j]->InGroup) == (project->objects()[i]->InGroup))
                    {
                        lowestval = project->objects()[j]->Position;
                        lowestindex = j;
                    }
                }

                if (lowestindex >= 0)
                {
                    //do the swap
                    int temp = project->objects()[lowestindex]->Position;
                    project->objects()[lowestindex]->Position = project->objects()[i]->Position;
                    project->objects()[i]->Position = temp;
                    project->fileState().isFileDirty = true;
                }
            }
        }
    }
    RefreshObjects();
}

/**
 * @brief MainWindow::on_actionGroup_triggered
 */
void MainWindow::on_actionGroup_triggered()
{
    const ProjectPtr project = requireProject();
    QList <QTreeWidgetItem *> selected = ui->treeWidget->selectedItems();
    int oldparent = -2;
    bool flag = false;
    int nextindex = -1;
    for (int i = 0; i < project->objects().count(); i++)
        if (project->objects()[i]->Index > nextindex) nextindex = project->objects()[i]->Index;
    nextindex++;
    if (selected.count() == 0)
        QMessageBox::warning(this, "", "Select objects to group");
    else
    {
        //OK, do grouping
        for (int i = 0; i < selected.count(); i++)
            for (int j = 0; j < project->objects().count(); j++)
                if (project->objects()[j]->widgetitem == selected[i])
                {
                    if (oldparent == -2) oldparent = project->objects()[j]->InGroup;
                    if (oldparent != project->objects()[j]->InGroup) flag = true; //this will have to be root level
                    project->objects()[j]->InGroup = nextindex; //reparents if necessary of course
                }

        SVObject *o = new SVObject(*project, nextindex);
        o->Key = QChar(0); //no key
        o->Visible = true;
        o->Name = "Group";
        o->IsGroup = true;
        if (flag) o->InGroup = -1;
        else o->InGroup = oldparent;
        int max = -1;
        for (int i = 0; i < project->objects().count(); i++)
            if (project->objects()[i]->Position > max) max = project->objects()[i]->Position;

        o->Position = max + 1;
        project->objects().append(o);
        project->fileState().isFileDirty = true;
        RefreshObjects();
    }
}

/**
 * @brief MainWindow::on_actionUngroup_triggered
 */
void MainWindow::on_actionUngroup_triggered()
{
    const ProjectPtr project = requireProject();
    //Ungroup command
    //For all selected objects:
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected())
        {
            if (project->objects()[i]->InGroup != -1)
            {
                project->objects()[i]->InGroup = project->objects()[project->objects()[i]->Parent()]->InGroup;
            }
        }
    }

    //Also - any groups selected should simply reparent all their offspring (might already be done)
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->widgetitem->isSelected() && project->objects()[i]->IsGroup)
        {
            for (int j = 0; j < project->objects().count(); j++)
            {
                if (project->objects()[j]->InGroup == project->objects()[i]->Index) project->objects()[j]->InGroup = project->objects()[i]->InGroup;
            }
        }
    }

    //Now - are there any emtpty groups, and if so are they selected? If so we can delete them

    //remove any empty groups (for each group do a trawl for children. Mark any with none.
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (project->objects()[i]->IsGroup)
        {
            int children = 0; //now count children
            for (int j = 0; j < project->objects().count(); j++)
            {
                if (project->objects()[j]->InGroup == project->objects()[i]->Index) children++;
            }
            if (children == 0 && project->objects()[i]->widgetitem->isSelected()) project->objects()[i]->killme = true;
        }
    }

    //Another delete run  - remove any empty groups found

    //first from SPV lists
    for (int i = 0; i < project->spvs().count(); i++)
    {
        QMutableListIterator<SVObject *> it2(project->spvs()[i]->ComponentObjects);
        while (it2.hasNext())
        {
            SVObject *o = it2.next();
            if (o->killme)
            {
                it2.remove();
            }
        };
    }

    //Now from overall item list, this time deleting object
    QMutableListIterator<SVObject *> it2(project->objects());
    while (it2.hasNext())
    {
        SVObject *o = it2.next();
        if (o->killme)
        {
            delete o;
            it2.remove();
        }
    };

    project->fileState().isFileDirty = true;
    RefreshObjects();
}

/**
 * @brief MainWindow::on_actionMove_to_group_triggered
 */
void MainWindow::on_actionMove_to_group_triggered()
{
    const ProjectPtr project = requireProject();
    bool flag = false;
    MoveToGroup mov(this);
    if (mov.valid)
    {
        flag = false;
        for (int i = 0; i < project->objects().count(); i++)
            if (project->objects()[i]->widgetitem->isSelected()) flag = true;
        if (flag)
        {
            int parent = -2;
            flag = true;
            for (int i = 0; i < project->objects().count(); i++)
                if (project->objects()[i]->widgetitem->isSelected())
                {
                    if (parent == -2)
                        parent = project->objects()[i]->InGroup;
                    else if (parent != project->objects()[i]->InGroup) flag = false;
                }

            if (flag)
            {
                MoveToGroup mov(this);
                mov.exec();
                int Group;
                if (mov.Group == -2) return;
                if (mov.Group == -1) Group = -1;
                else Group = project->objects()[mov.Group]->Index;

                for (int i = 0; i < project->objects().count(); i++)
                    if (project->objects()[i]->widgetitem->isSelected())
                        project->objects()[i]->InGroup = Group;

                RefreshObjects();
                project->fileState().isFileDirty = true;
            }
            else
            {
                QMessageBox::warning(this, "", "Select objects/groups with same current parent to move");
            }

            //Catch - can't move to a child object. Also can't move self

        }
        else
        {
            QMessageBox::warning(this, "", "Select at least one object to move to a group");
        }
    }
    else
    {
        QMessageBox::warning(this, "", "No eligible groups exist");
    }
}

/**
 * @brief MainWindow::UnsetAllAA
 */
void MainWindow::UnsetAllAA()
{
    ui->actionAANone->setChecked(false);
    ui->action2x->setChecked(false);
    ui->action4x->setChecked(false);
    ui->action8x->setChecked(false);
    ui->action16x->setChecked(false);
}

/**
 * @brief MainWindow::setSamples
 * @param i
 */
void MainWindow::setSamples(int i)
{
    const ProjectPtr project = requireProject();
    Q_UNUSED(i)
    //qDebug()<<"InSS";
    //have to delete widget and recreate

    //first clear all VBOs or they try to redraw during widget creation
    gl3widget->makeCurrent();
    for (int i = 0; i < project->objects().count(); i++) //have to clear VBOs first or there are problems
    {
        project->objects()[i]->clearDrawnSurface();
    }

    // (Qt6: QGLFormat removed; fmt was already commented out of GlWidget constructor)
    GlWidget *gl3widget2 = new GlWidget(ui->frameVTK); //,fmt);

    gl3widget2->ClipStart = gl3widget->ClipStart;
    gl3widget2->ClipDepth = gl3widget->ClipDepth;
    gl3widget2->ClipAngle = gl3widget->ClipAngle;
    gl3widget2->defaultClipAngle = gl3widget->defaultClipAngle;
    gl3widget2->LastMouseXpos = gl3widget->LastMouseXpos;
    gl3widget2->LastMouseYpos = gl3widget->LastMouseYpos;
    gl3widget2->xdim = gl3widget->xdim;
    gl3widget2->ydim = gl3widget->ydim;
    gl3widget2->cameraZ = gl3widget->cameraZ;
    gl3widget2->StereoSeparation = gl3widget->StereoSeparation;
    gl3widget2->viewState() = gl3widget->viewState();
    gl3widget2->setScreenRatio(gl3widget->applicationScaleX(), gl3widget->applicationScaleY());

    project->setSurfaceUploads(gl3widget2);
    gllayout->removeWidget(gl3widget);
    delete gl3widget;
    gllayout->addWidget(gl3widget2);
    gl3widget = gl3widget2;
}

/**
 * @brief MainWindow::on_actionAANone_triggered
 */
void MainWindow::on_actionAANone_triggered()
{
    const ProjectPtr project = requireProject();
    setSamples(1);
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;

    UnsetAllAA();
    ui->actionAANone->setChecked(true);
    on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::on_action2x_triggered
 */
void MainWindow::on_action2x_triggered()
{
    const ProjectPtr project = requireProject();
    setSamples(2);
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;
    UnsetAllAA();
    ui->action2x->setChecked(true);
    on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::on_action4x_triggered
 */
void MainWindow::on_action4x_triggered()
{
    const ProjectPtr project = requireProject();
    setSamples(4);
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;

    UnsetAllAA();
    ui->action4x->setChecked(true);
    on_actionResurface_Now_triggered();
}

void MainWindow::on_action8x_triggered()
{
    const ProjectPtr project = requireProject();
    setSamples(8);
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;
    UnsetAllAA();
    ui->action8x->setChecked(true);
    on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::on_action16x_triggered
 */
void MainWindow::on_action16x_triggered()
{
    const ProjectPtr project = requireProject();
    setSamples(16);
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;
    UnsetAllAA();
    ui->action16x->setChecked(true);
    on_actionResurface_Now_triggered();
}

/**
 * @brief MainWindow::on_actionRescale_by_triggered
 */
void MainWindow::on_actionRescale_by_triggered()
{
    const ProjectPtr project = requireProject();
    bool ok;
    FilterKeys = false;

    double d = QInputDialog::getDouble(this, "Rescale object", tr("Amount (1 = no rescale):"), 1, 0.00001, 1000, 4, &ok);
    FilterKeys = true;
    if (ok)
    {
        gl3widget->Resize(static_cast<float>(d));
        project->fileState().isFileDirty = true;
        UpdateGL();
    }
    else
        return;
}

/**
 * @brief MainWindow::on_actionBackground_Colour_triggered
 */
void MainWindow::on_actionBackground_Colour_triggered()
{
    const ProjectPtr project = requireProject();
    FilterKeys = false;

    QColor newcolour = QColorDialog::getColor(QColor(project->viewSettings().colorBackgroundRed, project->viewSettings().colorBackgroundGreen, project->viewSettings().colorBackgroundBlue));
    FilterKeys = true;
    project->viewSettings().colorBackgroundRed = newcolour.red();
    project->viewSettings().colorBackgroundGreen = newcolour.green();
    project->viewSettings().colorBackgroundBlue = newcolour.blue();
}

/**
 * @brief MainWindow::on_actionManual_triggered
 */
void MainWindow::on_actionManual_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(READTHEDOCS)));
}

/**
 * @brief MainWindow::wheelEvent
 * @param event
 */
void MainWindow::wheelEvent(QWheelEvent *event)
{
    if (ui->actionInvert_Mouse_Wheel->isChecked())
        ui->ClipAngle->setValue(ui->ClipAngle->value() - event->angleDelta().y() / 12);
    else
        ui->ClipAngle->setValue(ui->ClipAngle->value() + event->angleDelta().y() / 12);
}

/**
 * @brief MainWindow::on_actionScale_Grid_Colour_triggered
 * Updates the major grid line color using a QColorDialog.
 */
void MainWindow::on_actionScale_Grid_Colour_triggered()
{
    const ProjectPtr project = requireProject();
    FilterKeys = false;
    QColor newColor = QColorDialog::getColor(QColor(project->viewSettings().colorGridRed, project->viewSettings().colorGridGreen, project->viewSettings().colorGridBlue));
    FilterKeys = true;

    // Only update if color is valid; this won't be valid if Cancel has been pressed.
    if (newColor.isValid())
    {
        project->viewSettings().colorGridRed = newColor.red();
        project->viewSettings().colorGridGreen = newColor.green();
        project->viewSettings().colorGridBlue = newColor.blue();
        project->fileState().isFileDirty = true;
    }

    UpdateGL();
}

/**
 * @brief MainWindow::on_actionMinor_Grid_Colour_triggered
 * Updates the minor grid line color using a QColorDialog.
 */
void MainWindow::on_actionMinor_Grid_Colour_triggered()
{
    const ProjectPtr project = requireProject();
    FilterKeys = false;
    QColor newColor = QColorDialog::getColor(QColor(project->viewSettings().colorGridMinorRed, project->viewSettings().colorGridMinorGreen, project->viewSettings().colorGridMinorBlue));
    FilterKeys = true;

    // Only update if color is valid; this won't be valid if Cancel has been pressed.
    if (newColor.isValid())
    {
        project->viewSettings().colorGridMinorRed = newColor.red();
        project->viewSettings().colorGridMinorGreen = newColor.green();
        project->viewSettings().colorGridMinorBlue = newColor.blue();
        project->fileState().isFileDirty = true;
    }

    UpdateGL();
}

/**
 * @brief MainWindow::on_actionSet_Image_Folder_triggered
 */
void MainWindow::on_actionSet_Image_Folder_triggered()
{
    //Select output directory
    FilterKeys = false;

    QString dir = QFileDialog::getExistingDirectory(this, tr("Open Directory"), AnimOutputDir, QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    FilterKeys = true;

    if (dir != "")
    {
        AnimOutputDir = dir;

        //do enables of a bunch of stuff
        ui->AnimSpinFileNum->setEnabled(true);
        ui->AnimFilenameStub->setEnabled(true);
        ui->AnimRescaleX->setEnabled(true);
        ui->actionSave_Image_and_Apply_Step->setEnabled(true);
        ui->actionApply_Multiple_Steps_Saving_Images->setEnabled(true);
        ui->menuSet_Image_Output_Format->setEnabled(true);
        ui->actionRescale_Output->setEnabled(true);
        ui->CheckSave->setEnabled(true);
    }
}

/**
 * @brief MainWindow::animationApplyStep
 */
void MainWindow::animationApplyStep()
{
    gl3widget->YRotate(static_cast<float>(ui->SpinYInc->value()));
    gl3widget->XRotate(static_cast<float>(ui->SpinXInc->value()));
    gl3widget->ZRotate(static_cast<float>(ui->SpinZInc->value()));
    gl3widget->Translate(static_cast<float>(ui->XTrans->value()), static_cast<float>(ui->YTrans->value()), static_cast<float>(ui->ZTrans->value()));
    int before = ui->ClipAngle->value();
    ui->ClipAngle->setValue(ui->ClipAngle->value() - ui->AnimSpinZoom->value());
    if (before == ui->ClipAngle->value()) UpdateGL(); //Not needed otherwise - clipangle update should do it
}

/**
 * @brief MainWindow::animationSaveImage
 */
void MainWindow::animationSaveImage()
{
    QImage screenCapture = gl3widget->grabFramebuffer();//false);

    if (ui->actionRescale_Output->isChecked())
    {
        int wheight = gl3widget->height();
        int wwidth = gl3widget->width();

        int aheight = static_cast<int>(static_cast<double>(wheight) / (static_cast<double>(wwidth) / static_cast<double>(ui->AnimRescaleX->value())));
        screenCapture = screenCapture.scaled(QSize(ui->AnimRescaleX->value(), aheight), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    QString fileName;
    QTextStream s(&fileName);

    QString num;
    num = QString::asprintf("%.5d", ui->AnimSpinFileNum->value());

    QString formatstring = ".bmp";
    int qual = 100;

    if (ui->actionBitmap_BMP->isChecked()) formatstring = ".bmp";
    if (ui->actionJPEG_High_Quality_JPG->isChecked()) formatstring = ".jpg";
    if (ui->actionJPEG_Medium_Quality_JPG->isChecked())
    {
        formatstring = ".jpg";
        qual = 80;
    }
    if (ui->actionJPEG_Low_Quality_JPG->isChecked())
    {
        formatstring = ".jpg";
        qual = 40;
    }
    if (ui->actionPortable_Network_Graphic_PNG->isChecked())
    {
        formatstring = ".png";
        qual = 0;
    }
    if (ui->actionTagged_Image_File_Format_TIFF->isChecked()) formatstring = ".tiff";

    s << AnimOutputDir << "/" << ui->AnimFilenameStub->text() << num << formatstring;

    screenCapture.save(fileName, nullptr, qual);

    ui->AnimSpinFileNum->setValue(ui->AnimSpinFileNum->value() + 1);
}

/**
 * @brief MainWindow::on_actionSave_Image_and_Apply_Step_triggered
 */
void MainWindow::on_actionSave_Image_and_Apply_Step_triggered()
{
    animationSaveImage();
    animationApplyStep();
}

/**
 * @brief MainWindow::on_actionApply_Step_triggered
 */
void MainWindow::on_actionApply_Step_triggered()
{
    animationApplyStep();
}

/**
 * @brief MainWindow::on_actionApply_Steps_triggered
 */
void MainWindow::on_actionApply_Steps_triggered()
{
    bool ok;
    FilterKeys = false;

    int numsteps = QInputDialog::getInt(nullptr, "Number of Steps", "Enter number of animation steps required", 1, 1, 100000, 1, &ok);
    FilterKeys = true;
    if (!ok) return;
    UpdateGL();
    ui->OutputLabelOverall->setText("Applying Steps");
    ui->ProgBarOverall->setValue(0);
    ui->OutputLabelSpecific->setText("");
    setSpecificProgress(0);
    for (int i = 0; i < numsteps; i++)
    {
        ui->ProgBarOverall->setValue((i * 100) / numsteps);
        animationApplyStep();
        UpdateGL();
        QApplication::processEvents();
    }
    ui->OutputLabelOverall->setText("Animation Complete");
    ui->ProgBarOverall->setValue(100);
}

/**
 * @brief MainWindow::on_actionApply_Multiple_Steps_Saving_Images_triggered
 */
void MainWindow::on_actionApply_Multiple_Steps_Saving_Images_triggered()
{
    bool ok;
    FilterKeys = false;

    int numsteps = QInputDialog::getInt(nullptr, "Number of Steps", "Enter number of animation steps required", 1, 1, 100000, 1, &ok);
    FilterKeys = true;
    if (!ok) return;
    UpdateGL();
    ui->OutputLabelOverall->setText("Creating Files");
    ui->ProgBarOverall->setValue(0);
    ui->OutputLabelSpecific->setText("");
    setSpecificProgress(0);
    for (int i = 0; i < numsteps; i++)
    {
        ui->ProgBarOverall->setValue((i * 100) / numsteps);
        animationSaveImage();
        animationApplyStep();
        UpdateGL();
        QApplication::processEvents();
    }
    ui->OutputLabelOverall->setText("Animation Complete");
    ui->ProgBarOverall->setValue(100);
}

/**
 * @brief MainWindow::on_SingleStepButton_pressed
 */
void MainWindow::on_SingleStepButton_pressed()
{
    if (ui->CheckSave->isChecked())
        animationSaveImage();
    animationApplyStep();
}

/**
 * @brief MainWindow::on_MultipleStepButton_pressed
 */
void MainWindow::on_MultipleStepButton_pressed()
{
    if (ui->CheckSave->isChecked())
        on_actionApply_Multiple_Steps_Saving_Images_triggered();
    else
        on_actionApply_Steps_triggered();
}

/**
 * @brief MainWindow::on_actionReset_to_default_position_triggered
 */
void MainWindow::on_actionReset_to_default_position_triggered()
{
    gl3widget->ResetToDefault();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionSet_new_default_position_triggered
 */
void MainWindow::on_actionSet_new_default_position_triggered()
{
    gl3widget->NewDefault();
    UpdateGL();
}

/**
 * @brief MainWindow::on_actionBounding_Box_triggered
 */
void MainWindow::on_actionBounding_Box_triggered()
{
    UpdateGL();
}

/**
 * @brief MainWindow::eventFilter
 * Event filter receiver - to deal with glitchy accelerator keys
 *
 * @param object
 * @param event
 * @return
 */
bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
    Q_UNUSED(object)

    if (FilterKeys == false) return false;

    //is focus in a spin box?
    if (qApp->focusWidget())
    {
        QString name = qApp->focusWidget()->metaObject()->className();
        //qDebug()<<name;
        if (name == "QSpinBox" || name == "QDoubleSpinBox") return false;
    }

    if (event->type() == QEvent::KeyPress)
    {

        QKeyEvent *kevent = static_cast<QKeyEvent *>(event);

        //info box delete key
        if (kevent->key() == Qt::Key_Delete)
        {
            deleteinfo();
            return true;
        }

        //Simple trigger filters
        if (kevent->key() ==  Qt::Key_F5  && kevent->modifiers() == Qt::NoModifier && ui->actionResurface_Now->isEnabled())
        {
            ui->actionResurface_Now->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_V  && kevent->modifiers() == Qt::ControlModifier && ui->actionSave_Changes->isEnabled())
        {
            ui->actionSave_Changes->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_X  && kevent->modifiers() == Qt::ControlModifier && ui->actionExit->isEnabled())
        {
            ui->actionExit->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_N  && kevent->modifiers() == Qt::ControlModifier && ui->actionApply_Step->isEnabled())
        {
            ui->actionApply_Step->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_N  && kevent->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier) && ui->actionSave_Image_and_Apply_Step->isEnabled())
        {
            ui->actionSave_Image_and_Apply_Step->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_H  && kevent->modifiers() == Qt::ControlModifier && ui->actionHide_All->isEnabled())
        {
            ui->actionHide_All->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_H  && kevent->modifiers() == Qt::ShiftModifier && ui->actionShow_All->isEnabled())
        {
            ui->actionShow_All->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_I  && kevent->modifiers() == Qt::ControlModifier && ui->actionInvert_Show->isEnabled())
        {
            ui->actionInvert_Show->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_G  && kevent->modifiers() == Qt::ControlModifier && ui->actionGroup->isEnabled())
        {
            ui->actionGroup->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_E  && kevent->modifiers() == Qt::ControlModifier && ui->actionMove_to_group->isEnabled())
        {
            ui->actionMove_to_group->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F12  && kevent->modifiers() == Qt::NoModifier && ui->action_Move_Up->isEnabled())
        {
            ui->action_Move_Up->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F11  && kevent->modifiers() == Qt::NoModifier && ui->actionMove_Down->isEnabled())
        {
            ui->actionMove_Down->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_1  && kevent->modifiers() == Qt::ControlModifier && ui->actionOpaque_2->isEnabled())
        {
            ui->actionOpaque_2->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_2  && kevent->modifiers() == Qt::ControlModifier && ui->action75_Opaque_2->isEnabled())
        {
            ui->action75_Opaque_2->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_3  && kevent->modifiers() == Qt::ControlModifier && ui->action62_Opaque->isEnabled())
        {
            ui->action62_Opaque->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_4  && kevent->modifiers() == Qt::ControlModifier && ui->action50_Opaque->isEnabled())
        {
            ui->action50_Opaque->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_5  && kevent->modifiers() == Qt::ControlModifier && ui->action25_Opaque->isEnabled())
        {
            ui->action25_Opaque->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_PageUp  && kevent->modifiers() == Qt::NoModifier && ui->actionZoom_In->isEnabled())
        {
            ui->actionZoom_In->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_PageDown  && kevent->modifiers() == Qt::NoModifier && ui->actionZoom_Out->isEnabled())
        {
            ui->actionZoom_Out->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Right  && kevent->modifiers() == Qt::NoModifier && ui->actionRotate_Clockwise->isEnabled())
        {
            ui->actionRotate_Clockwise->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Left  && kevent->modifiers() == Qt::NoModifier && ui->actionRotate_Anticlockwise->isEnabled())
        {
            ui->actionRotate_Anticlockwise->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_1  && kevent->modifiers() == Qt::AltModifier && ui->actionVery_Low->isEnabled())
        {
            ui->actionVery_Low->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_2  && kevent->modifiers() == Qt::AltModifier && ui->actionLow->isEnabled())
        {
            ui->actionLow->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_3  && kevent->modifiers() == Qt::AltModifier && ui->actionMedium->isEnabled())
        {
            ui->actionMedium->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_4  && kevent->modifiers() == Qt::AltModifier && ui->actionHigh->isEnabled())
        {
            ui->actionHigh->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_5  && kevent->modifiers() == Qt::AltModifier && ui->actionVery_High->isEnabled())
        {
            ui->actionVery_High->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F5  && kevent->modifiers() == Qt::NoModifier && ui->actionResurface_Now->isEnabled())
        {
            ui->actionResurface_Now->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Equal  && kevent->modifiers() == Qt::NoModifier && ui->actionIncrease_Size->isEnabled())
        {
            ui->actionIncrease_Size->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Minus  && kevent->modifiers() == Qt::NoModifier && ui->actionDecrease_Size->isEnabled())
        {
            ui->actionDecrease_Size->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_BracketLeft  && kevent->modifiers() == Qt::NoModifier && ui->actionMove_towards_viewer->isEnabled())
        {
            ui->actionMove_towards_viewer->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_BracketRight  && kevent->modifiers() == Qt::NoModifier && ui->actionMove_away_from_viewer->isEnabled())
        {
            ui->actionMove_away_from_viewer->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_BraceLeft  && kevent->modifiers() == Qt::NoModifier && ui->actionLarge_Move_Closer->isEnabled())
        {
            ui->actionLarge_Move_Closer->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_BraceRight  && kevent->modifiers() == Qt::NoModifier && ui->actionLarge_Move_Away->isEnabled())
        {
            ui->actionLarge_Move_Away->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Right  && kevent->modifiers() == Qt::ShiftModifier && ui->actionLarge_Rotate_Clockwise->isEnabled())
        {
            ui->actionLarge_Rotate_Clockwise->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_Left  && kevent->modifiers() == Qt::ShiftModifier && ui->actionLarge_Rotate_Anticlockwise->isEnabled())
        {
            ui->actionLarge_Rotate_Anticlockwise->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_D  && kevent->modifiers() == (Qt::ControlModifier | Qt::AltModifier) && ui->actionSet_new_default_position->isEnabled())
        {
            ui->actionSet_new_default_position->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_R  && kevent->modifiers() == (Qt::ControlModifier | Qt::AltModifier) && ui->actionReset_to_default_position->isEnabled())
        {
            ui->actionReset_to_default_position->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_A  && kevent->modifiers() == Qt::ControlModifier && ui->actionAnaglyph_Stereo->isEnabled())
        {
            ui->actionAnaglyph_Stereo->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_S  && kevent->modifiers() == Qt::ControlModifier && ui->actionSplit_Stereo->isEnabled())
        {
            ui->actionSplit_Stereo->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_P  && kevent->modifiers() == Qt::ControlModifier && ui->actionNo_Stereo->isEnabled())
        {
            ui->actionNo_Stereo->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_O  && kevent->modifiers() == Qt::ControlModifier && ui->actionOrthographic_View->isEnabled())
        {
            ui->actionOrthographic_View->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_M  && kevent->modifiers() == Qt::ControlModifier && ui->actionMute_Colours->isEnabled())
        {
            ui->actionMute_Colours->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_U  && kevent->modifiers() == Qt::ControlModifier && ui->actionAuto_Spin->isEnabled())
        {
            ui->actionAuto_Spin->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_B  && kevent->modifiers() == Qt::ControlModifier && ui->actionRotate_Lock->isEnabled())
        {
            ui->actionRotate_Lock->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F1  && kevent->modifiers() == Qt::NoModifier && ui->actionObject_Panel->isEnabled())
        {
            ui->actionObject_Panel->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F5  && kevent->modifiers() == Qt::ShiftModifier && ui->actionAuto_Resurface->isEnabled())
        {
            ui->actionAuto_Resurface->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F3  && kevent->modifiers() == Qt::NoModifier && ui->actionProgress_Bars->isEnabled())
        {
            ui->actionProgress_Bars->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F2  && kevent->modifiers() == Qt::NoModifier && ui->actionPieces_Panel->isEnabled())
        {
            ui->actionPieces_Panel->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F6  && kevent->modifiers() == Qt::NoModifier && ui->actionClip_Controls->isEnabled())
        {
            ui->actionClip_Controls->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F4  && kevent->modifiers() == Qt::NoModifier && ui->actionInfo->isEnabled())
        {
            ui->actionInfo->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F7  && kevent->modifiers() == Qt::NoModifier && ui->actionAnimation_Panel->isEnabled())
        {
            ui->actionAnimation_Panel->activate(QAction::Trigger);
            return true;
        }
        if (kevent->key() ==  Qt::Key_F && kevent->modifiers() == Qt::ControlModifier)
        {
            on_actionFull_Screen_triggered();
            return true;
        }

        //Now the object keys
        if ( kevent->modifiers() == Qt::NoModifier)
        {
            //qDebug() << "Key" << kevent->key();
            if (kevent->key() >= Qt::Key_0 && kevent->key() <= Qt::Key_9) ActionKey(QChar(kevent->text().at(0)));
            if (kevent->key() >= Qt::Key_A && kevent->key() <= Qt::Key_Z) ActionKey(QChar(kevent->text().toUpper().at(0)));
            return true; //DO pass it through
        }
    }

    return false;
}

/**
 * @brief MainWindow::setSpecificProgress
 * @param p
 */
void MainWindow::setSpecificProgress(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    specificprogress = p;
}

/**
 * @brief MainWindow::setSpecificLabel
 * @param t
 */
void MainWindow::setSpecificLabel(QString t)
{
    specificlabel = t;
}

/**
 *
 * WorkProgress: the label above the upper bar, the whole task's.
 *
 **/
void MainWindow::setOverallLabel(const QString &label)
{
    ui->OutputLabelOverall->setText(label);
}

/**
 *
 * WorkProgress: the upper bar, the whole task's.
 *
 **/
void MainWindow::setOverallPercent(int percent)
{
    ui->ProgBarOverall->setValue(percent);
}

/**
 *
 * WorkProgress: the label of the current step, shown by the progress timer (showSpecificProgress()).
 *
 **/
void MainWindow::setStepLabel(const QString &label)
{
    setSpecificLabel(label);
}

/**
 *
 * WorkProgress: the lower bar, the current step's, shown by the progress timer.
 *
 **/
void MainWindow::setStepPercent(int percent)
{
    setSpecificProgress(percent);
}

/**
 *
 * WorkProgress: lets every waiting event through, user input included.
 *
 **/
void MainWindow::keepResponsive()
{
    qApp->processEvents();
}

/**
 *
 * WorkProgress: a question over the window, with a warning icon: @p goOnButton or Cancel (the default).
 *
 **/
bool MainWindow::ask(const QString &title, const QString &text, const QString &goOnButton)
{
    QMessageBox question(QMessageBox::Warning, title, text, QMessageBox::NoButton, this);
    QPushButton *goOn = question.addButton(goOnButton, QMessageBox::AcceptRole);
    question.setDefaultButton(question.addButton(QMessageBox::Cancel));
    question.exec();
    return question.clickedButton() == goOn;
}

/**
 *
 * ProjectListener: work that lets events through has started; the commands that remove or export objects wait.
 *
 **/
void MainWindow::workStarted()
{
    DisableRenderCommands();
}

/**
 *
 * ProjectListener: that work is over.
 *
 **/
void MainWindow::workFinished()
{
    EnableRenderCommands();
}

/**
 *
 * ProjectListener: objects were added or changed.
 *
 **/
void MainWindow::objectsChanged()
{
    RefreshObjects();
}

/**
 *
 * ProjectListener: settings were read from a file.
 *
 **/
void MainWindow::settingsChanged()
{
    RefreshUIFromData();
}

/**
 *
 * ProjectListener: the 3D view draws again.
 *
 **/
void MainWindow::redrawNeeded()
{
    UpdateGL();
}

/**
 * @brief MainWindow::showSpecificProgress
 */
void MainWindow::showSpecificProgress()
{
    //qDebug()<<"Timer called";
    ui->ProgBarSpecific->setValue(specificprogress);
    ui->OutputLabelSpecific->setText(specificlabel);
    qApp->processEvents();
}

/**
 * @brief MainWindow::on_actionBugIssueFeatureRequest_triggered
 */
void MainWindow::on_actionBugIssueFeatureRequest_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(GITURL) + QString(GITREPOSITORY) + QString(GITISSUE)));
}

/**
 * @brief MainWindow::on_actionCode_on_GitHub_triggered
 */
void MainWindow::on_actionCode_on_GitHub_triggered()
{
    QDesktopServices::openUrl(QUrl(QString(GITURL) + QString(GITREPOSITORY)));
}

/**
 * @brief MainWindow::on_actionAdvancedPrefs_triggered
 */
void MainWindow::on_actionAdvancedPrefs_triggered()
{
    SettingsImpl dlg;
    dlg.exec();
}

/**
 * @brief MainWindow::resizeEvent
 * @param event
 */
void MainWindow::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
    updateScreenRatio();
}

/**
 * @brief MainWindow::moveEvent
 * @param event
 */
void MainWindow::moveEvent(QMoveEvent *event)
{
    Q_UNUSED(event)
    updateScreenRatio();
}

/**
 * @brief MainWindow::changeEvent
 * @param event
 */
void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::WindowStateChange)
    {
        QWindowStateChangeEvent *windowStateEvent = static_cast<QWindowStateChangeEvent *>(event);

        if ( windowStateEvent->oldState() & Qt::WindowMinimized )
        {
            updateScreenRatio();
        }
        else if ( windowStateEvent->oldState() == Qt::WindowNoState && this->windowState() == Qt::WindowMaximized )
        {
            updateScreenRatio();
        }
    }
    else if (event->type() == QEvent::StyleChange)
    {
        /// RefreshObjects() guards on SVObjects.count() == 0 and returns early
        /// when no dataset is loaded, so this is safe to call unconditionally.
        RefreshObjects();
    }
    QMainWindow::changeEvent(event);
}

/**
 * @brief MainWindow::updateScreenRatio
 */
void MainWindow::updateScreenRatio()
{
    //qDebug() << "[SCREEN UPDATE] Main Window has been resized.";

    QScreen *currentScreen = this->screen();

    double ratio = currentScreen->devicePixelRatio();
    m_screenRatio = ratio;
    if (gl3widget) gl3widget->setScreenRatio(ratio, ratio); // resize events come before the view is made

    if (mainWindowReady)
    {
        gl3widget->adjustSize();
    }

    //qDebug() << "[SCREEN UPDATE] Current Screen = " << currentScreen << "Current Ratio = " << ratio;
}

/**
 * @brief MainWindow::on_actionFull_Screen_triggered
 */
void MainWindow::on_actionFull_Screen_triggered()
{
    if (isGLFullScreen == false)
    {
        fullScreenDialog = new FullScreenWindow(this, gl3widget);
        isGLFullScreen = true;

#ifdef __linux__
        fullScreenDialog->setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
        fullScreenDialog->show();

#elif __APPLE__
        // MacOS is anoying! Need to get the mainn window geomtry when it is at full screen
        // so need to know if it is already at full screen to return to it previous state on
        // glwidget full screen close.
        wasFullScreen = false;
        if (isFullScreen())
        {
            wasFullScreen = true;
        }
        else
        {
            lastGeometry = geometry();
            showFullScreen();
        }
        fullScreenDialog->setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
        fullScreenDialog->setGeometry(geometry());
        fullScreenDialog->showFullScreen();
#else
        fullScreenDialog->showFullScreen();
#endif
        //qDebug() << "[Full Screen Mode] Opening full screen mode";
    }
    else
    {
        gl3widget = fullScreenDialog->glwidget;
        ui->frameVTK->layout()->addWidget(gl3widget);
        fullScreenDialog->close();
        gl3widget->update();

#ifdef __APPLE__
        // Return the main window back to it previosu state if needed
        if (wasFullScreen == false)
        {
            showNormal();
            setGeometry(lastGeometry);
        }
#endif

        isGLFullScreen = false;

        //qDebug() << "[Full Screen Mode] Closing full screen mode";
    }
}

/**
 * @brief MainWindow::on_actionShow_Scale_Grid_triggered
 */
void MainWindow::on_actionShow_Scale_Grid_triggered()
{
    const ProjectPtr project = requireProject();
    if (ui->actionShow_Scale_Grid->isChecked())
    {
        project->viewSettings().showScaleGrid = true;
    }
    else
    {
        project->viewSettings().showScaleGrid = false;
    }

    UpdateGL();
}

/**
 * @brief MainWindow::on_actionShow_Minor_Values_triggered
 */
void MainWindow::on_actionShow_Minor_Values_triggered()
{
    const ProjectPtr project = requireProject();
    if (ui->actionShow_Minor_Values->isChecked())
    {
        project->viewSettings().showMinorGridValues = true;
    }
    else
    {
        project->viewSettings().showMinorGridValues = false;
    }

    UpdateGL();
}


/**
 * @brief MainWindow::on_actionShow_Minor_Scale_Lines_triggered
 */
void MainWindow::on_actionShow_Minor_Scale_Lines_triggered()
{
    const ProjectPtr project = requireProject();
    if (ui->actionShow_Minor_Scale_Lines->isChecked())
    {
        project->viewSettings().showMinorGridLines = true;
    }
    else
    {
        project->viewSettings().showMinorGridLines = false;
    }

    UpdateGL();
}

/**
 * @brief MainWindow::on_actionReset_Scale_Grid_to_Defaults_triggered
 */
void MainWindow::on_actionReset_Scale_Grid_to_Defaults_triggered()
{
    const ProjectPtr project = requireProject();
    // Reset minor gridline values show status
    ui->actionShow_Minor_Values->setChecked(false);
    project->viewSettings().showMinorGridValues = false;

    // Reset minor gridline show status
    ui->actionShow_Minor_Scale_Lines->setChecked(true);
    project->viewSettings().showMinorGridLines = true;

    // Reset gridline colors
    project->viewSettings().colorGridRed = 255;
    project->viewSettings().colorGridGreen = 255;
    project->viewSettings().colorGridBlue = 255;
    project->viewSettings().colorGridMinorRed = 168;
    project->viewSettings().colorGridMinorGreen = 181;
    project->viewSettings().colorGridMinorBlue = 212;

    UpdateGL();
}

/**
 * @brief MainWindow::on_actionQuadric_Fidelity_Reduction_triggered
 * Toggles between fast and quadric decimation algorithms.
 * Marks all objects dirty so next resurface picks up the change.
 */
void MainWindow::on_actionQuadric_Fidelity_Reduction_triggered()
{
    const ProjectPtr project = requireProject();
    for (int i = 0; i < project->objects().count(); i++)
        if (!project->objects()[i]->IsGroup)
            project->objects()[i]->Dirty = true;
    if (project->options().autoResurface && ui->actionResurface_Now->isEnabled())
        on_actionResurface_Now_triggered();
}

void MainWindow::on_actionLighting_Panel_triggered()
{
    ui->dockWidgetLighting->setVisible(ui->actionLighting_Panel->isChecked());
}



void MainWindow::on_mainLightColourButton_clicked()
{
    const ProjectPtr project = requireProject();
    QColor chosen = QColorDialog::getColor(
        project->viewSettings().mainLightColour,          // start from the current colour
        this,                   // parent — keeps it modal to this window
        "Select Colour"
        );

    if (chosen.isValid()) {     // user didn't cancel
        project->viewSettings().mainLightColour = chosen;
        updateLightColourButtons();
        UpdateGL();
    }
}

void MainWindow::updateLightColourButtons()
{
    const ProjectPtr project = requireProject();
    ui->mainLightColourButton->setStyleSheet(
        QString("QPushButton { background-color: %1; border: 1px solid #555; border-radius: 4px; }"
                "QPushButton:hover { border: 2px solid #000; }")
            .arg(project->viewSettings().mainLightColour.name(QColor::HexArgb))
        );

    ui->secondaryLightColourButton->setStyleSheet(
        QString("QPushButton { background-color: %1; border: 1px solid #555; border-radius: 4px; }"
                "QPushButton:hover { border: 2px solid #000; }")
            .arg(project->viewSettings().secondaryLightColour.name(QColor::HexArgb))
        );

    ui->headlightColourButton->setStyleSheet(
        QString("QPushButton { background-color: %1; border: 1px solid #555; border-radius: 4px; }"
                "QPushButton:hover { border: 2px solid #000; }")
            .arg(project->viewSettings().headlightColour.name(QColor::HexArgb))
        );
}

void MainWindow::on_dialMainLightXY_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().mainLightXYAngle = value;
    UpdateGL();
}


void MainWindow::on_mainLightZ_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().mainLightZPos = value;
    UpdateGL();
}


void MainWindow::on_mainLightPower_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().mainLightPower = value;
    UpdateGL();
}


void MainWindow::on_secondaryLightColourButton_clicked()
{
    const ProjectPtr project = requireProject();
    QColor chosen = QColorDialog::getColor(
        project->viewSettings().secondaryLightColour,          // start from the current colour
        this,                   // parent — keeps it modal to this window
        "Select Colour"
        );

    if (chosen.isValid()) {     // user didn't cancel
        project->viewSettings().secondaryLightColour = chosen;
        updateLightColourButtons();
        UpdateGL();
    }
}

void MainWindow::on_headlightColourButton_clicked()
{
    const ProjectPtr project = requireProject();
    QColor chosen = QColorDialog::getColor(
        project->viewSettings().headlightColour,          // start from the current colour
        this,                   // parent — keeps it modal to this window
        "Select Colour"
        );

    if (chosen.isValid()) {     // user didn't cancel
        project->viewSettings().headlightColour = chosen;
        updateLightColourButtons();
        UpdateGL();
    }
}

void MainWindow::on_dialSecondaryLightXY_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().secondaryLightXYAngle = value;
    UpdateGL();
}


void MainWindow::on_secondaryLightZ_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().secondaryLightZPos = value;
    UpdateGL();
}


void MainWindow::on_secondaryLightPower_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().secondaryLightPower = value;
    UpdateGL();
}

void MainWindow::on_headlightPower_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    project->viewSettings().headlightPower = value;
    //qDebug()<<"Headlightpower now "<<headlightPower;
    UpdateGL();
}

void MainWindow::on_chkSecondaryLightActive_stateChanged(int newState)
{
    const ProjectPtr project = requireProject();
    //qDebug()<<"HERE sec"<<newState;
    project->viewSettings().secondaryLightActive = (newState == Qt::Checked);
    UpdateGL();
}


void MainWindow::on_chkHeadlightActive_stateChanged(int newState)
{
    const ProjectPtr project = requireProject();
    //qDebug()<<"HERE headlight"<<newState;;
    project->viewSettings().headlightActive = (newState == Qt::Checked);
    UpdateGL();
}

void MainWindow::on_cmbShadowsMain_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    switch (index)
    {
    case 0:
        project->viewSettings().mainLightShadows = ShadowMode::None;
        break;
    case 1:
        project->viewSettings().mainLightShadows = ShadowMode::Hard;
        break;
    case 2:
        project->viewSettings().mainLightShadows = ShadowMode::Soft;
        break;
    }
    UpdateGL();
}


void MainWindow::on_cmbShadowsSecondary_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    switch (index)
    {
    case 0:
        project->viewSettings().secondaryLightShadows = ShadowMode::None;
        break;
    case 1:
        project->viewSettings().secondaryLightShadows = ShadowMode::Hard;
        break;
    case 2:
        project->viewSettings().secondaryLightShadows = ShadowMode::Soft;
        break;
    }
    //qDebug()<<"Secondary shadow mode = "<<secondaryLightShadows;
    UpdateGL();
}

void MainWindow::on_actionClear_Scale_Markers_triggered()
{
    gridOverlay->clearMarkers();
}

/**
 *
 * Export visible objects to OBJ format with accompanying MTL material file.
 *
 * OBJ is a widely-supported 3D model format that preserves vertex positions,
 * normals, and per-object material assignments. Transform matrices are baked
 * into vertex geometry before export.
 *
 **/
void MainWindow::on_actionExport_as_OBJ_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));
    FilterKeys = false;

    QString objPath = QFileDialog::getSaveFileName(this, tr("Export as OBJ"),
                                                    cpath,
                                                    tr("OBJ files (*.obj)"));
    FilterKeys = true;
    if (objPath.isEmpty())
    {
        return;
    }
    if (!objPath.endsWith(".obj", Qt::CaseInsensitive))
    {
        objPath.append(".obj");
    }

    DisableRenderCommands();

    // Check if any visible objects need surfacing
    bool needsSurfacing = false;
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (!project->objects()[i]->IsGroup && project->objects()[i]->Visible && project->objects()[i]->Dirty)
        {
            needsSurfacing = true;
            break;
        }
    }

    // Run surfacing if needed
    if (needsSurfacing)
    {
        ui->OutputLabelOverall->setText("Surfacing objects...");
        ui->ProgBarOverall->setValue(0);
        qApp->processEvents();

        // Run marching cubes on objects that need surfacing
        int objcount = 0;
        for (int i = 0; i < project->objects().count(); i++)
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup) objcount++;

        int objindex = 0;
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup)
            {
                MarchingCubes surfacer(*project, *this, project->objects()[i]);
                surfacer.surfaceObject();
                project->objects()[i]->MakePolyData();
                project->objects()[i]->ForceUpdates(*this, objindex, objcount);
                objindex++;
                qApp->processEvents();
            }
        }
        UpdateGL();
    }

    ui->OutputLabelOverall->setText("Exporting to OBJ format...");
    ui->ProgBarOverall->setValue(0);
    qApp->processEvents();

    // Collect objects with geometry - must call GetFinalPolyData() first
    const auto freeFinalMeshes = qScopeGuard([project] { for (SVObject *obj : std::as_const(project->objects())) obj->finalMesh = MeshData(); });
    QList<SVObject*> visibleObjects;
    for (SVObject *obj : project->objects())
    {
        if (!obj->IsGroup)
        {
            obj->GetFinalPolyData(*this);
            if (obj->finalMesh.vertexCount() > 0)
            {
                visibleObjects.append(obj);
            }
        }
    }

    if (visibleObjects.empty())
    {
        ui->OutputLabelOverall->setText("No objects with geometry to export");
        EnableRenderCommands();
        return;
    }

    // Export to OBJ
    if (OBJExporter::exportToOBJ(objPath, visibleObjects))
    {
        ui->OutputLabelOverall->setText("OBJ export complete");
        ui->ProgBarOverall->setValue(100);
    }
    else
    {
        ui->OutputLabelOverall->setText("OBJ export failed - check file permissions");
    }

    EnableRenderCommands();
}

/**
 * Export visible objects to FBX format with geometry and materials.
 *
 * This export path uses FBXExporter to create an FBX file.
 *
 */
void MainWindow::on_actionExport_as_FBX_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));
    FilterKeys = false;

    QString fbxPath = QFileDialog::getSaveFileName(this, tr("Export as FBX File"),
                                                     cpath,
                                                     tr("FBX files (*.fbx)"));
    FilterKeys = true;
    if (fbxPath.isEmpty())
    {
        return;
    }

    if (!fbxPath.endsWith(".fbx", Qt::CaseInsensitive))
    {
        fbxPath.append(".fbx");
    }

    DisableRenderCommands();

    // Check if any visible objects need surfacing
    bool needsSurfacing = false;
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (!project->objects()[i]->IsGroup && project->objects()[i]->Visible && project->objects()[i]->Dirty)
        {
            needsSurfacing = true;
            break;
        }
    }

    // Run surfacing if needed
    if (needsSurfacing)
    {
        ui->OutputLabelOverall->setText("Surfacing objects...");
        ui->ProgBarOverall->setValue(0);
        qApp->processEvents();

        // Run marching cubes on objects that need surfacing
        int objcount = 0;
        for (int i = 0; i < project->objects().count(); i++)
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup) objcount++;

        int objindex = 0;
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup)
            {
                MarchingCubes surfacer(*project, *this, project->objects()[i]);
                surfacer.surfaceObject();
                project->objects()[i]->MakePolyData();
                project->objects()[i]->ForceUpdates(*this, objindex, objcount);
                objindex++;
                qApp->processEvents();
            }
        }
        UpdateGL();
    }

    ui->OutputLabelOverall->setText("Exporting to FBX format...");
    ui->ProgBarOverall->setValue(0);
    qApp->processEvents();

    // Collect objects with geometry - must call GetFinalPolyData() first
    const auto freeFinalMeshes = qScopeGuard([project] { for (SVObject *obj : std::as_const(project->objects())) obj->finalMesh = MeshData(); });
    QList<SVObject*> visibleObjects;
    for (SVObject *obj : project->objects())
    {
        if (!obj->IsGroup)
        {
            obj->GetFinalPolyData(*this);
            if (obj->finalMesh.vertexCount() > 0)
            {
                visibleObjects.append(obj);
            }
        }
    }

    if (visibleObjects.empty())
    {
        ui->OutputLabelOverall->setText("No objects with geometry to export");
        EnableRenderCommands();
        return;
    }

    ui->ProgBarOverall->setValue(50);
    qApp->processEvents();

    // Export to FBX
    if (!FBXExporter::exportToFBX(fbxPath, visibleObjects))
    {
        ui->OutputLabelOverall->setText("FBX export failed");
        QMessageBox::critical(this, "Error", QString("FBX export failed."));
        EnableRenderCommands();
        return;
    }

    ui->ProgBarOverall->setValue(100);
    qApp->processEvents();

    EnableRenderCommands();
}

/**
 *
 * Export visible objects to Blender .blend format with geometry and materials.
 *
 * This export path uses FBXExporter to create an intermediate FBX file,
 * then BlenderBridge to convert it to .blend format with materials applied.
 * If Blender is not installed, the FBX file is saved instead.
 *
 **/
void MainWindow::on_actionExport_as_Blend_triggered()
{
    const ProjectPtr project = requireProject();
    QString cpath = project->fileState().fileName;
    cpath = project->fileState().fileName.left(qMax(project->fileState().fileName.lastIndexOf("\\"), project->fileState().fileName.lastIndexOf("/")));
    FilterKeys = false;

    QString blendPath = QFileDialog::getSaveFileName(this, tr("Export as Blender File"),
                                                      cpath,
                                                      tr("Blender files (*.blend);;FBX files (*.fbx)"));
    FilterKeys = true;
    if (blendPath.isEmpty())
    {
        return;
    }

    DisableRenderCommands();

    // Check if any visible objects need surfacing
    bool needsSurfacing = false;
    for (int i = 0; i < project->objects().count(); i++)
    {
        if (!project->objects()[i]->IsGroup && project->objects()[i]->Visible && project->objects()[i]->Dirty)
        {
            needsSurfacing = true;
            break;
        }
    }

    // Run surfacing if needed
    if (needsSurfacing)
    {
        ui->OutputLabelOverall->setText("Surfacing objects...");
        ui->ProgBarOverall->setValue(0);
        qApp->processEvents();

        // Run marching cubes on objects that need surfacing
        int objcount = 0;
        for (int i = 0; i < project->objects().count(); i++)
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup) objcount++;

        int objindex = 0;
        for (int i = 0; i < project->objects().count(); i++)
        {
            if (project->objects()[i]->Dirty && !project->objects()[i]->IsGroup)
            {
                MarchingCubes surfacer(*project, *this, project->objects()[i]);
                surfacer.surfaceObject();
                project->objects()[i]->MakePolyData();
                project->objects()[i]->ForceUpdates(*this, objindex, objcount);
                objindex++;
                qApp->processEvents();
            }
        }
        UpdateGL();
    }

    ui->OutputLabelOverall->setText("Exporting to Blender format...");
    ui->ProgBarOverall->setValue(0);
    qApp->processEvents();

    // Collect objects with geometry - must call GetFinalPolyData() first
    const auto freeFinalMeshes = qScopeGuard([project] { for (SVObject *obj : std::as_const(project->objects())) obj->finalMesh = MeshData(); });
    QList<SVObject*> visibleObjects;
    for (SVObject *obj : project->objects())
    {
        if (!obj->IsGroup)
        {
            obj->GetFinalPolyData(*this);
            if (obj->finalMesh.vertexCount() > 0)
            {
                visibleObjects.append(obj);
            }
        }
    }

    if (visibleObjects.empty())
    {
        ui->OutputLabelOverall->setText("No objects with geometry to export");
        EnableRenderCommands();
        return;
    }

    // Create temporary FBX file for Blender import
    QFileInfo blendInfo(blendPath);
    QString tempDir = blendInfo.dir().absolutePath();
    QString baseName = blendInfo.baseName();
    QString fbxPath = tempDir + "/" + baseName + "_temp.fbx";

    ui->ProgBarOverall->setValue(25);
    qApp->processEvents();

    // Export to FBX
    if (!FBXExporter::exportToFBX(fbxPath, visibleObjects))
    {
        ui->OutputLabelOverall->setText("FBX export failed");
        QMessageBox::critical(this, "Error", QString("FBX export failed."));
        EnableRenderCommands();
        return;
    }

    ui->ProgBarOverall->setValue(50);
    qApp->processEvents();

    // Check if Blender is available
    if (!BlenderBridge::isBlenderAvailable())
    {
        // Blender not available - just return the FBX file path
        if (blendPath.endsWith(".fbx", Qt::CaseInsensitive))
        {
            // User selected .fbx, so just use the temporary file as final output
            QFile::rename(fbxPath, blendPath);
            ui->OutputLabelOverall->setText("FBX export complete (Blender not found)");
            ui->ProgBarOverall->setValue(100);
        }
        else
        {
            // User selected .blend but Blender not available
            QFile::remove(fbxPath);
            ui->OutputLabelOverall->setText("Blender not found.");
            QMessageBox::critical(this, "Error", QString("Blender not found - cannot create .blend file. Please install Blender or export as FBX instead."));
        }
        EnableRenderCommands();
        return;
    }

    ui->ProgBarOverall->setValue(75);
    qApp->processEvents();

    // Convert FBX to .blend using Blender
    QString errorMsg;
    if (BlenderBridge::convertFBXToBlend(fbxPath, blendPath, visibleObjects, errorMsg))
    {
        ui->OutputLabelOverall->setText("Blender export complete");
        ui->ProgBarOverall->setValue(100);
    }
    else
    {
        ui->OutputLabelOverall->setText(QString("Blender conversion failed"));
        QMessageBox::critical(this, "Error", QString("Blender conversion failed: %1").arg(errorMsg));
    }

    // Clean up temporary FBX file
    QFile::remove(fbxPath);

    EnableRenderCommands();
}