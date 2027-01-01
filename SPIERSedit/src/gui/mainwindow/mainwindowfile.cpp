/**
 * @file
 * Source: Main Window: File menu (new, open, import, save), recent files, resampling and slice spacing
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

#include "app/failurereport.h"
#include "gui/mainwindow/livelink.h"
#include "gui/mainwindow/mainwindow.h"
#include "app/appsettings.h"
#include "processing/display.h"
#include "processing/generation.h"
#include "gui/views/sliceimage.h"
#include "io/datasetcheck.h"
#include "io/datasetcopy.h"
#include "io/fileio.h"
#include "io/slices/slicefiles.h"
#include "io/spe/legacysettings.h"
#include "app/guistate.h"
#include "gui/dialogs/datasetcheckdialog.h"
#include "gui/dialogs/moredialog.h"
#include "gui/dialogs/newprojectdialog.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "gui/views/paintbrush.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/views/rangehistogramscene.h"
#include "gui/dialogs/resampledialog.h"
#include "project/segment.h"
#include "gui/dialogs/slicespacingdialog.h"
#include "project/slicewriter.h"
#include "undo/undo.h"
#include "ml/mlinterface.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTextStream>

#include <memory>

static QStringList allDatasetCheckNames();

void MainWindow::saveSettings()
{
    saveProject();
    showMessageBox("Settings saved");
}

void MainWindow::saveProject()
{
    const ProjectPtr project = requireProject();
    saveChangedSliceData(*project, project->currentFile());
    writeProjectFile(*project);
    saveAppSettings();
}

void MainWindow::fileOpen()
{
    if (m_projectReplacementBlocked) return; //work in progress uses the open project


    QString file = QFileDialog::getOpenFileName(
                       this,
                       "Select SPIERSedit settings file",
                       QDir::homePath(),
                       "SPIERSedit files (*.spe)");


    //Now we do a whole load of initialisation!
    if (file.isNull()) return; //if nothing there, cancel
    if (!checkSettingsFile(file)) return; //refused: keep the open project as it is
    DatasetFix datasetFix;
    if (!checkDatasetBeforeOpening(file, datasetFix)) return; //stopped: keep the open project as it is
    if (guiState().active()) writeProjectFile(*requireProject());
    replaceWithFreshProject();
    const ProjectPtr project = requireProject(); //the fresh project: take it only now
    project->setFullSettingsFileName(file);
    readProjectFile(*project);
    applyDatasetFixWhileOpening(datasetFix); //before any slice is loaded

    //Now do set up - same as for
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().brushFlagRestart();
        clearImages();
    }

    setUpGUIFromSettings();
    addRecentFile(*project, file);

    start();
    saveDatasetCheckAfterOpening(datasetFix);

}

void MainWindow::openRecentFile()
{
    if (m_projectReplacementBlocked) return; //work in progress uses the open project
    QAction *action = qobject_cast<QAction *>(sender());

    QString fname = action->statusTip(); //bit of a bodge to extract name!
    //Got filename - go as per file open (code copied!)

    QFileInfo fi (fname);
    if (fi.exists())
    {
        if (!checkSettingsFile(fname)) return; //refused: keep the open project as it is
        DatasetFix datasetFix;
        if (!checkDatasetBeforeOpening(fname, datasetFix)) return; //stopped: keep the open project as it is
        if (guiState().active()) writeProjectFile(*requireProject());
        replaceWithFreshProject();
        const ProjectPtr project = requireProject(); //the fresh project: take it only now
        project->setFullSettingsFileName(fname);
        readProjectFile(*project);
        applyDatasetFixWhileOpening(datasetFix); //before any slice is loaded

        if (guiState().active())
        {
            guiState().setActive(false);
            guiState().brush().brushFlagRestart();
            clearImages();
        }

        setUpGUIFromSettings();
        addRecentFile(*project, fname);

        start();
        saveDatasetCheckAfterOpening(datasetFix);
    }
    else
    {
        showMessageBox("File " + fname + " not found");
        if (appSettings().removeRecentFile(fname)) buildRecentFiles();
    }
}

void MainWindow::openMore()
{
    if (m_projectReplacementBlocked) return; //work in progress uses the open project
    MoreDialog mdialog;
    mdialog.exec();

    //do some error checking and ways out!
    if (mdialog.cancelled == true) return;
    if (!checkSettingsFile(mdialog.fname)) return; //refused: keep the open project as it is
    DatasetFix datasetFix;
    if (!checkDatasetBeforeOpening(mdialog.fname, datasetFix)) return; //stopped: keep the open project as it is

    //Got filename - go as per file open (code copied!)

    replaceWithFreshProject();
    const ProjectPtr project = requireProject(); //the fresh project: take it only now
    project->setFullSettingsFileName(mdialog.fname);
    readProjectFile(*project);
    applyDatasetFixWhileOpening(datasetFix); //before any slice is loaded
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().brushFlagRestart();
        clearImages();
    }

    setUpGUIFromSettings();
    addRecentFile(*project, mdialog.fname);

    start();
    saveDatasetCheckAfterOpening(datasetFix);
}

/**
 *
 * Replaces the open project with a fresh, empty one for File > New, Open or
 * Import to fill, so nothing from the previous project carries over. Call it on
 * the GUI thread once every dialog has returned and the previous project has
 * been saved (a 3D preview build of the old project stops by itself once it
 * sees its project is no longer current). Resample keeps its project and does
 * not call this.
 *
 * The previous project's segments, masks, curves, output objects, grey arrays
 * and slice cache go with it: Project owns them, and a preview build still
 * holding the old project keeps them alive until it lets go.
 *
 **/
void MainWindow::blockProjectReplacement(bool blocked)
{
    if (blocked == m_projectReplacementBlocked) return;
    m_projectReplacementBlocked = blocked;
    if (blocked)
    {
        m_enabledBeforeBlocking.clear();
        for (QAction *action : {actionNew, actionOpen, actionImport, actionMore, menuOpenRecent->menuAction()})
        {
            m_enabledBeforeBlocking.append(qMakePair(action, action->isEnabled()));
            action->setEnabled(false);
        }
    }
    else
    {
        for (const QPair<QAction *, bool> &state : std::as_const(m_enabledBeforeBlocking)) state.first->setEnabled(state.second);
        m_enabledBeforeBlocking.clear();
    }
}

void MainWindow::replaceWithFreshProject()
{
    // The old project's queued writes go to its own files: finish them first (and any that failed, if they can be)
    resolveHeldWrites();
    outputObjectsPanel->endRegroupMode(); //it would move the new project's objects
    m_liveLink->end(); //SPIERSview shows the old project
    m_projectManager->newProject(QStringList());
    if (m_mlInterface) m_mlInterface->setProject(requireProject()); //machine learning works on the fresh project
    masksPanel->forgetRows();
    segmentsPanel->forgetRows();
    curvesPanel->forgetRows();
    outputObjectsPanel->forgetRows();
}

void MainWindow::start()
//runs after new dataset loaded
{
    const ProjectPtr project = requireProject();
    PixelBuffersLocker pixelsLocker(*project);
    outputObjectsPanel->endRegroupMode(); //after a resample too
    QByteArray &dirtyBuffer = project->dirtyPixels();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    const ProjectSlices slices = project->slices();
    //Make sure undo and redo are cleared
    project->undoHistory().clear();
    actionUndo->setEnabled(false);
    actionRedo->setEnabled(false);

    //remove any marker pointers

    guiState().curveMarkers().clear();

    initImage(graphicsView);

    const int sourceWidth = guiState().mainImage()->pixmap().width();
    const int sourceHeight = guiState().mainImage()->pixmap().height();
    project->updateGeometry([sourceWidth, sourceHeight](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.fwidth = sourceWidth / geometry.colMonoScale;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
        geometry.fheight = sourceHeight / geometry.colMonoScale;
    });

    loadSliceData(*project, project->currentFile());
    sliceSelectorList->setCurrentRow(project->currentFile());

    project->updateGeometry([sourceWidth](ProjectGeometry &geometry)
    {
        geometry.cwidth4 = geometry.greyImage ? ProjectGeometry::paddedWidth(sourceWidth) : sourceWidth;
    });

    buildRecentFiles();
    const ProjectGeometry geometry = project->geometry();
    dirtyBuffer.fill(0, geometry.fheight * geometry.fwidth); // resize() leaves new bytes uninitialised; the brush reads this before the first stroke ends

    setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->settingsFileName() + " - " + slices.files[project->currentFile()]);
    guiState().setActive(true); //flag that we are GO
    setWindowMenuState(true);  // Enable window menu items now that a project has been loaded

    // Enable all 3D preview controls now that a project has been loaded.
    preview3DModeCombo->setEnabled(true);
    preview3DZoomInBtn->setEnabled(true);
    preview3DZoomOutBtn->setEnabled(true);
    preview3DResetBtn->setEnabled(true);
    preview3DZMinSpin->setEnabled(true);
    preview3DZMaxSpin->setEnabled(true);
    preview3DXYStepCombo->setEnabled(true);
    preview3DZStepCombo->setEnabled(true);
    preview3DAutoRenderChk->setEnabled(true);
    preview3DRefreshBtn->setEnabled(true);

    showImage(graphicsView);

    // Reset 3D preview ROI controls to full dataset on project open.
    // Block signals while resetting spinboxes so they don't each trigger a
    // partial rebuild; resetPreviewBounds() then fires a single clean rebuild.
    {
        const QSignalBlocker b1(preview3DZMinSpin);
        const QSignalBlocker b2(preview3DZMaxSpin);
        const QSignalBlocker b3(preview3DXYStepCombo);
        const QSignalBlocker b4(preview3DZStepCombo);
        const QSignalBlocker b5(preview3DModeCombo);
        preview3DZMinSpin->setMaximum(slices.fileCount - 1);
        preview3DZMaxSpin->setMaximum(slices.fileCount - 1);
        preview3DZMinSpin->setValue(0);
        preview3DZMaxSpin->setValue(slices.fileCount - 1);
        preview3DXYStepCombo->setCurrentIndex(3);   // "⅛" — fast default
        preview3DZStepCombo->setCurrentIndex(3);    // "⅛" Z default — fast initial load
        preview3DModeCombo->setCurrentIndex(1);     // "Segments" — default render mode
        preview3DAutoRenderChk->setChecked(true);   // auto-render on by default
    }
    // Label combo items with VRAM estimates; disable modes that exceed GPU memory.
    updatePreview3DStepCombos();
    previewWidget3D->resetPreviewBounds();  // sets m_zMin/zMax/xyStep=8, then rebuilds

    //set initial undo point
    project->setMasksUndoDirty(true);
    project->setLocksUndoDirty(true);
    project->setCurvesUndoDirty(true);
    for (int i = 0; i < segmentCount; i++) segments[i]->undoDirty = true;
    UndoEvent *start = new UndoEvent(*project, -1, -1);
    start->description = QStringLiteral("Start");
    storeUndoEvent(*project, start);
    guiState().rangeScene()->refresh();

    project->resetFilesDirty();

    //ML stuff
    if (m_mlInterface)
    {
        m_mlInterface->initialise();
        m_mlInterface->setMinSampleCount(generationPanel->spinBoxMinSampleCount->value());
        m_mlInterface->setSamplePercent(generationPanel->spinBoxMLSampling->value());
        m_mlInterface->setTreeCount(generationPanel->spinBoxMLTrees->value());
        m_mlInterface->setTreeDepth(generationPanel->spinBoxMLDepth->value());
        QByteArray features = project->mlFeatureList();
        m_mlInterface->retrieveFeaturesFromByteArray(features);
    }

    dockWidget_Generate->setEnabled(true);
}

void MainWindow::buildRecentFiles()
{
    int lastsep;
    QString name;
    int count = 0;
    //first delete any current menu items under recent

    QList <QAction *> currentactions = menuOpenRecent->actions();

    menuOpenRecent->actions();

    foreach (QAction *thisact, currentactions)
    {
        //remove from menu
        menuOpenRecent->removeAction(thisact);
        if (thisact->text() != "More...")
        {
            //disconnect
            thisact->disconnect();
            //delete object
            delete thisact;
        }
    }


    //now add all
    const QList<RecentFiles> recentFiles = appSettings().recentFiles();
    for (const RecentFiles &rf : recentFiles)
    {
        count++;
        if (count > 9)
        {
            menuOpenRecent->addAction(actionMore);
            break;
        }

        lastsep = qMax(rf.file.lastIndexOf("\\"), rf.file.lastIndexOf("/")); //this is last separator in path
        name = rf.file.mid(lastsep + 1);
        name = name.left(name.length() - 4);
        QAction *recentFileAction = new QAction(name, this);
        recentFileAction->setStatusTip(rf.file);
        connect(recentFileAction, &QAction::triggered, this, &MainWindow::openRecentFile);
        menuOpenRecent->addAction(recentFileAction);
    }


}

void MainWindow::saveAs()
//Makes a copy
{
    const ProjectPtr project = requireProject();
    // Copies the working folder: queued writes first
    project->sliceWriter().flush();

    const ProjectSlices slices = project->slices();
    bool ok;
    QString file = QInputDialog::getText(this, tr("Save As"),
                                         tr("Enter new filename:"), QLineEdit::Normal,
                                         "", &ok);
    if (!ok || file.isEmpty()) return;

    if (QString::compare(".spe", file.right(4), Qt::CaseInsensitive) == 0) file = file.left(file.length() - 4);


    const QString oldFullSettingsFileName = project->fullSettingsFileName();
    int lastsep = qMax(oldFullSettingsFileName.lastIndexOf("\\"), oldFullSettingsFileName.lastIndexOf("/"));
    QString newdirname = oldFullSettingsFileName.left(lastsep + 1) + file;
    QString newfilename = oldFullSettingsFileName.left(lastsep + 1) + file + ".spe";
    QString olddirname = oldFullSettingsFileName.left(oldFullSettingsFileName.length() - 4);
    QString rootdirname = oldFullSettingsFileName.left(lastsep);

    //watch for sneaky stuff
    if (file.contains(".") || file.contains("/") || file.contains("\\"))
    {
        showMessageBox("Illegal Filename - try again");
        return;
    }

    //now see if it exists -  just test the file, not the directory
    QFile testfile(newfilename);
    if (testfile.exists())
    {
        //no overwrite facility
        showMessageBox("SPIERSedit file " + file + ".spe already exists. SPIERSedit will not overwrite existing files - delete the old one manually before proceeding if you really want to do this.");
        return;
    }

    //now check we can create it OK
    if (!testfile.open(QIODevice::WriteOnly))
    {
        showMessageBox("ERROR - can't create SPIERSedit settings file " + file + ".spe - filename probably invalid");
        return;
    }

    testfile.close();
    testfile.remove(); //delete test version

    //OK, now we are go! Just copy the files, set the settings, call writesettings. Done!
    writeProjectFile(*project); //have to save current one first...
    QDir fromdir(olddirname);
    QDir todir(newdirname);
    QDir rootdir(rootdirname);

    QDir newdir(rootdirname);
    if (newdir.mkdir(file) == false)
    {
        QString outstring = "ERROR - can't create SPIERSedit subdirectory ";
        outstring.append(todir.canonicalPath());
        outstring.append(" - please check directory permiossions");
        showMessageBox(outstring);
        return;
    }

    ProgressDialog cop;
    const bool copied = copyDataset(*project, cop, fromdir, todir, true);
    curvesPanel->refresh(); //Copy may have reset the curves
    if (!copied)
    {
        // Escape: the half copy goes, and the project keeps its name and folder
        QDir(newdirname).removeRecursively();
        return;
    }

    project->setSettingsFileName(file);
    project->setFullSettingsFileName(newfilename);

    writeProjectFile(*project);
    addRecentFile(*project, project->fullSettingsFileName());
    buildRecentFiles();
    saveAppSettings();
    setWindowTitle(QString(PRODUCTNAME) + " - Version " + QString(SOFTWARE_VERSION) + " - " + project->settingsFileName() + " - " + slices.files[project->currentFile()]);
}

void MainWindow::fileImport()
{
    if (m_projectReplacementBlocked) return; //work in progress uses the open project

    //Select files
    if (guiState().active())
        writeProjectFile(*requireProject());

    QStringList files = QFileDialog::getOpenFileNames(
                            this,
                            "Select source images for SPIERS 1.1 dataset",
                            "D:/Research/3dFiles/Grinding/Acaen/5-2/Cut",
                            "Images (*.bmp)");

    // If nothing there, cancel
    if (files.isEmpty() || files.count() == 0)
        return;

    // Now we do a whole load of initialisation!
    std::sort(files.begin(), files.end());

    // Show the 2nd stage dialog
    NewProjectDialog impdialog;
    impdialog.exec();

    // Do some error checking and ways out!
    if (impdialog.cancelled == true)
        return;

    //check to see if dataset actually exists - look for settings.dat
    QString fname = files.at(0);
    int lastsep = qMax(fname.lastIndexOf("\\"), fname.lastIndexOf("/")); //this is last separator in path
    QString setname = fname.left(lastsep);
    setname.append("/imed/settings.dat");
    QFile settings(setname);
    if (!(settings.exists()))
    {
        showMessageBox("ERROR - couldn't find a SPIERS 1.1 dataset here (imed/settings.dat missing)");
        return;
    }

    setname = fname.left(lastsep);
    setname.append("/");
    setname.append(impdialog.fname);
    setname.append(".spe");

    QFile settings2(setname);
    if (settings2.exists())
    {
        QString outstring = "";
        outstring.append("ERROR - SPIERS edit file ");
        outstring.append(setname);
        outstring.append(" already exists!");
        showMessageBox(outstring);
        return;
    }

    //Finally check the filename is legal
    //How? Just check

    if (!settings2.open(QIODevice::WriteOnly))
    {
        QString outstring = "ERROR - can't create SPIERS edit settings file ";
        outstring.append(setname);
        outstring.append(" - filename probably invalid");
        showMessageBox(outstring);
        return;
    }

    //looks OK
    settings2.close();
    settings2.remove(); //delete test version

    // A settings file of a version that cannot be imported: say so before changing anything
    const QString unsupported = legacySettingsUnsupported(fname.left(lastsep) + "/imed/settings.dat");
    if (!unsupported.isEmpty())
    {
        showMessageBox(unsupported);
        return;
    }

    // A damaged settings file (it ends early): stop, or import with defaults for what it does not reach
    if (legacySettingsEndEarly(fname.left(lastsep) + "/imed/settings.dat"))
    {
        QMessageBox question(QMessageBox::Warning, QStringLiteral("Damaged SPIERS 1.1 dataset"),
                             QStringLiteral("imed/settings.dat ends early: the file is damaged. The settings it does not reach "
                                            "can be given their default values, or the import stopped."),
                             QMessageBox::NoButton, this);
        QPushButton *stopButton = question.addButton(QStringLiteral("Stop the import"), QMessageBox::RejectRole);
        question.addButton(QStringLiteral("Import with defaults"), QMessageBox::AcceptRole);
        question.setDefaultButton(stopButton);
        question.exec();
        if (question.clickedButton() == stopButton) return;
    }

    // The names are the open project's until the new project's folder exists
    const QString newFullSettingsFileName = fname.left(lastsep) + "/" + impdialog.fname + ".spe";
    const QString newSettingsFileName = impdialog.fname;

    setname = fname.left(lastsep) + "/imed";
    QDir fromdir(setname);
    setname = fname.left(lastsep) + "/" + impdialog.fname;
    QDir todir(setname);
    QDir newdir(fname.left(lastsep));
    if (newdir.mkdir(impdialog.fname) == false)
    {
        QString outstring = "ERROR - can't create SPIERS edit subdirectory ";
        outstring.append(todir.canonicalPath());
        outstring.append(" - please check directory permiossions");
        showMessageBox(outstring);
        return;
    }

    // Copy the files first, while the open project (if any) is still open: Escape
    // stops the copy, and the half copy goes, leaving that project as it was
    {
        ProgressDialog copier;
        if (!copyDatasetFiles(copier, fromdir, todir, true))
        {
            QDir(todir.absolutePath()).removeRecursively();
            return;
        }
    }

    // The copy is checked while the open project is still open too: Stop removes the copy and keeps that project
    DatasetFix datasetFix;
    {
        const std::unique_ptr<Project> scratch(new Project());
        scratch->setFullSettingsFileName(newFullSettingsFileName);
        scratch->setSettingsFileName(newSettingsFileName);
        scratch->updateSlices([&files](ProjectSlices &slices)
        {
            slices.files = files;
            slices.fullFiles = files;
            slices.fileCount = static_cast<int>(files.count());
        });
        getSettingsQuietly(*scratch, fromdir);
        if (!checkDatasetOf(*scratch, datasetFix))
        {
            QDir(todir.absolutePath()).removeRecursively();
            return;
        }
    }

    //Now do set up
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().brushFlagRestart();
        clearImages();
    }
    replaceWithFreshProject();
    const ProjectPtr project = requireProject(); //the fresh project: take it only now
    project->setFullSettingsFileName(newFullSettingsFileName);
    project->setSettingsFileName(newSettingsFileName);
    project->setFileNotes(impdialog.notes);
    project->updateSlices([&files](ProjectSlices &slices)
    {
        slices.files = files; //best make a copy I think
        slices.fileCount = slices.files.count();
    });

    getSettings(*project, fromdir); //applies defaults, tries to load. Need to do this here to get curves ready to read in!


    ProgressDialog cop;
    importLegacyCurves(*project, cop, fromdir); //the curves getSettings(*project) made, from the old curve files
    applyDatasetFixWhileOpening(datasetFix); //before any slice is loaded


    setUpGUIFromSettings();


    addRecentFile(*project, project->fullSettingsFileName());
    project->updateSlices([](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files;
    });

    // Almostly certainly could be cleaned up here!
    guiState().setCurrentOpenFileName(project->fullSettingsFileName());

    start();
    saveDatasetCheckAfterOpening(datasetFix);


    saveAppSettings();
    showMessageBox("SPIERS 1.1 dataset successfully converted to new format!");
}

void MainWindow::fileNew()  //create from scratch

{
    if (m_projectReplacementBlocked) return; //work in progress uses the open project
    if (guiState().active())
        writeProjectFile(*requireProject());

    // Show the dialog - file selection is now done within it
    NewProjectDialog impdialog;
    impdialog.hideCopy();
    impdialog.exec();

    // Do some error checking and ways out!
    if (impdialog.cancelled == true)
        return;

    QStringList files = impdialog.getFiles();

    // Should not happen (dialog validates), but guard anyway
    if (files.isEmpty())
        return;

    // Warn about tiff files
    for (const QString &f : files)
    {
        if (f.endsWith(".tif", Qt::CaseInsensitive) || f.endsWith(".tiff", Qt::CaseInsensitive))
        {
            showMessageBox("Tiff support is a relatively recent addition to SPIERSedit, and has not been extensively tested. Please can you submit an issue on the Palaeoware SPIERS GitHub repository should you encounter any issues.");
            break;
        }
    }

    QString fname = files.at(0);
    int lastsep = qMax(fname.lastIndexOf("\\"), fname.lastIndexOf("/")); //this is last separator in path
    QString setname = fname.left(lastsep);
    setname.append("\\");
    setname.append(impdialog.fname);
    setname.append(".spe");

    QFile settings2(setname);
    if (settings2.exists())
    {
        QString outstring = "";
        outstring.append("ERROR - SPIERS edit file ");
        outstring.append(setname);
        outstring.append(" already exists!");
        showMessageBox(outstring);
        return;
    }

    //Finally check the filename is legal
    //How? Just try creating

    if (!settings2.open(QIODevice::WriteOnly))
    {
        QString outstring = "ERROR - can't create SPIERS edit settings file ";
        outstring.append(setname);
        outstring.append(" - filename probably invalid");
        showMessageBox(outstring);
        return;
    }

    //looks OK
    settings2.close();
    settings2.remove(); //delete test version

    // The names are the open project's until the new project's folder exists
    const QString newFullSettingsFileName = fname.left(lastsep) + "/" + impdialog.fname + ".spe";
    const QString newSettingsFileName = impdialog.fname;

    QDir temp(fname.left(lastsep)); //root directory
    if (temp.mkdir(newSettingsFileName) == false)   //make my new subdirectory, check worked OK
    {
        QString outstring = "ERROR - can't create SPIERS edit data subdirectory ";
        outstring.append(fname.left(lastsep) + "/" + newSettingsFileName);
        outstring.append(" - filename probably invalid");
        showMessageBox(outstring);
        return;
    };

    //Now do set up
    if (guiState().active())
    {
        guiState().setActive(false);
        guiState().brush().brushFlagRestart();
        clearImages();
    }
    replaceWithFreshProject();
    const ProjectPtr project = requireProject(); //the fresh project: take it only now
    project->setFullSettingsFileName(newFullSettingsFileName);
    project->setSettingsFileName(newSettingsFileName);
    project->setFileNotes(impdialog.notes);
    project->updateSlices([&files](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files = files; //best make a copy I think
        slices.fileCount = slices.files.count();
    });
    project->resetFilesDirty();


    applyDefaultSettings(*project); //applies defaults, tries to load
    {
        // A new project's working files are all made by this build: nothing for a check to find
        QMap<QString, bool> passed;
        for (const QString &check : allDatasetCheckNames())
        {
            passed.insert(check, true);
        }
        project->setHealthChecks(withChecksRecorded(QList<ProjectHealthCheck>(), passed));
    }

    // Apply user-specified pixel spacing
    project->setPixPerMM(impdialog.pixPerMM());
    project->setSlicePerMM(impdialog.slicePerMM());

    const int colMonoScale = impdialog.spinBox->value();
    project->updateGeometry([colMonoScale](ProjectGeometry &geometry)
    {
        geometry.colMonoScale = colMonoScale;
    });
    const int zsparsity = impdialog.spinBoxZ->value();
    const bool mirrored = impdialog.checkMirrored->isChecked();
    project->updateOutputSettings([mirrored](ProjectOutputSettings &output)
    {
        output.mirroring = mirrored;
    });
    project->updateSlices([zsparsity](ProjectSlices &slices)
    {
        slices.zsparsity = zsparsity;
        if (slices.zsparsity > 1)
        {
            slices.files.clear();
            for (int i = 0; i < slices.fullFiles.count(); i += slices.zsparsity)
            {
                slices.files.append(slices.fullFiles[i]);
            }
            slices.fileCount = slices.files.count();
        }
    });
    //applyDefaultSettings ran before the sampling, so it set the last output file from the full stack
    const int lastOutputFile = project->slices().fileCount - 1;
    project->updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
    {
        output.lastOutputFile = lastOutputFile;
    });

    setUpGUIFromSettings();
    //Raise the slice selector so it is clear this is tabbed but present
    g_mainWindow->SliceSelector->raise();
    DockOutputSettings->setVisible(true);

    //Set up a single output object
    OutputObject *o = new OutputObject(*project, "");

    QString sname = "Object";
    o->componentSegments.append(0);
    o->componentMasks.append(0);
    o->name = "Object";
    o->key = OutputObject::NO_KEY;
    o->parent = -1;
    project->addOutputObject(o);
    project->adjustOutputObjectsCount(1);

    outputObjectsPanel->refresh();

    //set up greyscale files - use progress bar window
    ProgressDialog cop;
    generateAllBlank(*project, cop);

    addRecentFile(*project, project->fullSettingsFileName());

    start();
}

void MainWindow::on_actionChangeDownsampling_triggered()
{
    if (!guiState().active()) return;
    ResampleDialog dialog;
    dialog.exec();
}

void MainWindow::fixUpStretches()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    //check there IS an increasing sequence!
    int affectedslice = -1;
    project->updateSlices([&affectedslice](ProjectSlices &slices)
    {
        for (int i = 1; i < slices.fullFiles.count(); i++)
        {
            if (slices.fullStretches[i] <= slices.fullStretches[i - 1])
            {
                if (affectedslice == -1) affectedslice = i;
                do slices.fullStretches[i]++;
                while (slices.fullStretches[i] <= slices.fullStretches[i - 1]);
            }
        }
    });

    if (affectedslice != -1)
    {
        QString mess;
        QTextStream st(&mess);
        st << "This change will violate slice order (i.e. later slices will have a position value LOWER than earlier ones). To proceed SPIERS will have to modify position values for affected slices - is this OK?";
        if (QMessageBox::warning(this, "Change Slice Spacing", mess, QMessageBox::Ok | QMessageBox::Cancel)
                != QMessageBox::Ok)
        {
            project->updateSlices([this](ProjectSlices &slices)
            {
                slices.fullStretches = oldStretches;
            });
            return;
        }
    }

    //Redo Stretches from FullStretches
    project->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else slices.stretches = slices.fullStretches;
    });


    //It's OK - modify the box
    for (int i = 0; i < slices.fileCount; i++)
    {
        sliceSelectorList->item(i)->setText(textForSliceSelectorBox(i));
    }

}

void MainWindow::on_actionChangeSliceSpacing_triggered()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    // This is relative slice spacing
    if (sliceSelectorList->selectedItems().count() == 0)
    {
        showMessageBox("No slices selected!");
        return;
    }

    oldStretches = project->slices().fullStretches; // backup copy
    //TO DO - a warning if slice 0 is selected
    SliceSpacingDialog dialog;
    dialog.exec();
    if (dialog.relative < 0) return;

    //OK, we have something to do!
    QList<bool> selected;
    for (int i = 0; i < slices.fileCount; i++)
    {
        selected.append(sliceSelectorList->item(i)->isSelected());
    }
    const double relative = dialog.relative;
    project->updateSlices([&selected, relative](ProjectSlices &slices)
    {
        if (selected[0]) slices.fullStretches[0] = relative;
        for (int i = 1; i < slices.fileCount; i++)
        {
            if (selected[i]) slices.fullStretches[i * slices.zsparsity] = slices.fullStretches[(i - 1) * slices.zsparsity] + relative;
        }
    });

    fixUpStretches();
}

void MainWindow::on_actionSetSlicePosition_triggered()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    double lowvalue, currentvalue;
    if (sliceSelectorList->selectedItems().count() == 0)
    {
        showMessageBox("No slices selected!");
        return;
    }

    oldStretches = project->slices().fullStretches; // backup copy

    int firstsel = -1;
    for (int i = 0; i < slices.fileCount; i++)
        if (sliceSelectorList->item(i)->isSelected())
        {
            firstsel = i;
            break;
        }

    if (firstsel == -1)
    {
        reportProgramError(QStringLiteral("Change slice position: no selected slice was found. No slice was moved."));
        return;
    }
    if (firstsel == 0) lowvalue = 0;
    else lowvalue = project->slices().fullStretches[(firstsel - 1) * slices.zsparsity] * (1.0 / project->slicePerMM());

    currentvalue = project->slices().fullStretches[firstsel * slices.zsparsity] * (1.0 / project->slicePerMM());

    bool ok;
    double newPos = QInputDialog::getDouble(this, tr("New position"),
                                            tr("New position for first selected slice (others selected will be moved relative to the first slice):"),
                                            currentvalue, lowvalue + .001, 1000000, 3, &ok);
    if (ok)
    {
        double offset = (newPos - currentvalue) * project->slicePerMM();
        QList<bool> selected;
        for (int i = 0; i < slices.fileCount; i++)
        {
            selected.append(sliceSelectorList->item(i)->isSelected());
        }
        project->updateSlices([&selected, offset](ProjectSlices &slices)
        {
            for (int i = 0; i < slices.fileCount; i++)
                if (selected[i]) slices.fullStretches[i * slices.zsparsity] += offset;
        });
    }
    fixUpStretches();
}

/**
 *
 * The names of every check this build runs.
 *
 **/
static QStringList allDatasetCheckNames()
{
    QStringList names;
    for (const DatasetCheckInfo &check : datasetChecks())
    {
        names.append(check.name);
    }
    return names;
}

/**
 *
 * Tells the user the working folder of @p files is missing. Returns whether
 * to go on (open anyway); @p opening says whether a project is being opened.
 *
 **/
static bool goOnWithoutWorkingFolder(QWidget *parent, const DatasetFiles &files, bool opening)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Working folder missing"),
                    QStringLiteral("The working folder of this project is missing:\n\n%1\n\nIt holds every mask, lock and segment. Without it "
                                   "every slice shows blank masks, locks and segments, and editing starts a new working folder. If it "
                                   "was moved or renamed, put it back beside the .spe file first.")
                    .arg(QDir::toNativeSeparators(datasetWorkingFolderPath(files))),
                    QMessageBox::NoButton, parent);
    if (!opening)
    {
        box.addButton(QMessageBox::Ok);
        box.exec();
        return false;
    }
    QPushButton *open = box.addButton(QStringLiteral("Open anyway"), QMessageBox::AcceptRole);
    QPushButton *stop = box.addButton(QStringLiteral("Stop"), QMessageBox::RejectRole);
    box.setDefaultButton(open);
    box.setEscapeButton(stop);
    box.exec();
    return box.clickedButton() == open;
}

/**
 *
 * Runs before a project opens (Open, Open Recent, More, a launch file): reads
 * @p speFile on its own and, if a check of its files is due, asks whether to
 * check it now. Check now scans every file and shows what it found; the
 * user's choices come back in @p fix, to apply once the project is open
 * (applyDatasetFixWhileOpening()). Returns false to stop opening: the open
 * project stays open and nothing has changed. Open without checking (the
 * default) returns true with @p fix empty: nothing is recorded, and the
 * question comes again at the next opening.
 *
 **/
bool MainWindow::checkDatasetBeforeOpening(const QString &speFile, DatasetFix &fix)
{
    fix = DatasetFix();
    const std::unique_ptr<Project> scratch(new Project()); // read on its own: the open project stays as it is (too big for the stack)
    if (!readProjectFileQuietly(*scratch, speFile))
    {
        return true; // readProjectFile() says what is wrong
    }
    return checkDatasetOf(*scratch, fix);
}

/**
 *
 * checkDatasetBeforeOpening() once the project to open is read into
 * @p scratch (Import reads the legacy settings into one itself).
 *
 **/
bool MainWindow::checkDatasetOf(const Project &scratch, DatasetFix &fix)
{
    fix = DatasetFix();
    const DatasetFiles files = datasetFilesOf(scratch);
    if (files.sourceFiles.isEmpty())
    {
        return true;
    }
    if (!QDir(datasetWorkingFolderPath(files)).exists())
    {
        return goOnWithoutWorkingFolder(this, files, true);
    }
    const QStringList due = dueDatasetChecks(scratch.healthChecks());
    if (due.isEmpty())
    {
        return true;
    }

    QMessageBox box(QMessageBox::Question, QStringLiteral("Check this dataset?"),
                    QStringLiteral("This project's files have not had every check yet:\n\n%1\n\n"
                                   "A one-off check looks through every masks, locks and segment file and every source image for problems "
                                   "SPIERSedit otherwise meets only a slice at a time, or does not see at all: mask numbers the project "
                                   "does not have (shown and saved as mask 0), files of the wrong size or damaged, source images missing. "
                                   "It reads %2 slices of %3 x %4 pixels, which should take %5. You decide what to do about anything it "
                                   "finds; nothing changes without your say. The result is saved in the project, so this is asked once.")
                    .arg(dueDatasetCheckReasons(scratch.healthChecks(), due).join(QLatin1Char('\n')))
                    .arg(files.sourceFiles.size()).arg(files.sliceSize.width()).arg(files.sliceSize.height())
                    .arg(datasetCheckTimeEstimate(files, due)),
                    QMessageBox::NoButton, this);
    QPushButton *checkNow = box.addButton(QStringLiteral("Check now"), QMessageBox::AcceptRole);
    QPushButton *openWithout = box.addButton(QStringLiteral("Open without checking"), QMessageBox::RejectRole);
    QPushButton *stop = box.addButton(QStringLiteral("Stop"), QMessageBox::DestructiveRole);
    box.setDefaultButton(openWithout);
    box.setEscapeButton(stop);
    box.exec();
    if (box.clickedButton() == openWithout)
    {
        return true;
    }
    if (box.clickedButton() != checkNow)
    {
        return false;
    }

    // Reopening the project that is open: its queued writes must be in the files first
    if (guiState().active())
    {
        requireProject()->sliceWriter().flush();
    }
    ProgressDialog progress;
    DatasetCheckResult result;
    if (!checkDatasetFiles(files, due, progress, result))
    {
        return false; // Escape: as Stop
    }
    if (!result.anyProblem())
    {
        for (const QString &check : due)
        {
            fix.passed.insert(check, true);
        }
        return true;
    }
    QStringList maskNames;
    for (const Mask *mask : scratch.maskSettings())
    {
        maskNames.append(mask->name);
    }
    DatasetCheckDialog dialog(result, maskNames, DatasetCheckDialog::Purpose::Opening, this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return false;
    }
    fix = dialog.chosenFix(static_cast<qsizetype>(files.sliceSize.width()) * files.sliceSize.height());
    return true;
}

/**
 *
 * Applies @p fix (from checkDatasetBeforeOpening()) to the project just
 * read, before any slice of it is loaded (setUpGUIFromSettings(), start()).
 * The project is saved afterwards by saveDatasetCheckAfterOpening().
 *
 **/
void MainWindow::applyDatasetFixWhileOpening(const DatasetFix &fix)
{
    const ProjectPtr project = requireProject();
    if (fix.passed.isEmpty() || project->slices().files.isEmpty())
    {
        return; // nothing to apply, or the .spe could not be read (readProjectFile() said so; the project has no slices)
    }
    ProgressDialog progress;
    QStringList failed;
    applyDatasetFix(*project, fix, progress, &failed);
    reportDatasetFixFailures(failed);
}

/**
 *
 * Saves the project once it is open if a check ran while opening it, so the
 * checks (and a fix's new masks) are in the .spe. readProjectFile() made a
 * backup of the .spe as it was.
 *
 **/
void MainWindow::saveDatasetCheckAfterOpening(const DatasetFix &fix)
{
    if (fix.passed.isEmpty() || !guiState().active())
    {
        return;
    }
    writeProjectFile(*requireProject());
}

/// Tells the user which files a fix could not change (empty: nothing)
void MainWindow::reportDatasetFixFailures(const QStringList &failed)
{
    if (failed.isEmpty())
    {
        return;
    }
    QStringList shown = failed.mid(0, 20);
    for (QString &file : shown)
    {
        file = QDir::toNativeSeparators(file);
    }
    if (failed.size() > shown.size())
    {
        shown.append(QStringLiteral("... and %1 more").arg(failed.size() - shown.size()));
    }
    showMessageBox(QStringLiteral("These files could not be changed, so they are as they were and the check runs again next time the project opens:\n\n%1")
                   .arg(shown.join(QLatin1Char('\n'))));
}

/**
 *
 * File > Check dataset files: runs every check on the open project and
 * applies what the user chooses (Cancel changes nothing). The current
 * slice is saved first and read again afterwards, and a fix that changes
 * files clears the undo history: its steps hold the files as they were.
 *
 **/
void MainWindow::on_actionCheckDatasetFiles_triggered()
{
    if (m_projectReplacementBlocked || !guiState().active()) return;
    const ProjectPtr project = requireProject();
    saveChangedSliceData(*project, project->currentFile());
    project->sliceWriter().flush();
    const DatasetFiles files = datasetFilesOf(*project);
    if (!QDir(datasetWorkingFolderPath(files)).exists())
    {
        goOnWithoutWorkingFolder(this, files, false);
        return;
    }
    const QStringList checks = allDatasetCheckNames();
    ProgressDialog progress;
    DatasetCheckResult result;
    if (!checkDatasetFiles(files, checks, progress, result))
    {
        return;
    }
    DatasetFix fix;
    if (!result.anyProblem())
    {
        for (const QString &check : checks)
        {
            fix.passed.insert(check, true);
        }
        showMessageBox(QStringLiteral("The check found no problems in this project's %1 slices.").arg(files.sourceFiles.size()));
    }
    else
    {
        QStringList maskNames;
        for (const Mask *mask : project->maskSettings())
        {
            maskNames.append(mask->name);
        }
        DatasetCheckDialog dialog(result, maskNames, DatasetCheckDialog::Purpose::Checking, this);
        if (dialog.exec() != QDialog::Accepted)
        {
            return;
        }
        fix = dialog.chosenFix(static_cast<qsizetype>(files.sliceSize.width()) * files.sliceSize.height());
    }

    const bool changesFiles = fix.changesFiles();
    const bool addsMasks = !fix.newMaskNames.isEmpty();
    const auto timersPaused = pauseTimersForWork();
    QStringList failed;
    applyDatasetFix(*project, fix, progress, &failed);
    if (changesFiles)
    {
        loadSliceData(*project, project->currentFile()); // the fixed files, not the buffers read before
        clearUndoHistory(QStringLiteral("dataset files fixed"));
        project->resetFilesDirty();
        if (addsMasks)
        {
            masksPanel->refresh();
            mainToolboxPanel->refreshMaskBoxes();
        }
        outputObjectsPanel->refresh();
        showImage(graphicsView);
        previewWidget3D->rebuildAll();
    }
    writeProjectFile(*project);
    showHealthChecks();
    reportDatasetFixFailures(failed);
}

/**
 *
 * Shows in the Info panel which checks of the project's files have run:
 * each with whether it passed, its version and when it ran.
 *
 **/
void MainWindow::showHealthChecks()
{
    const ProjectPtr project = currentProject();
    if (!project || m_healthChecksLabel == nullptr)
    {
        return;
    }
    const QList<ProjectHealthCheck> done = project->healthChecks();
    QStringList lines;
    lines.append(QStringLiteral("Dataset checks (File > Check dataset files):"));
    for (const DatasetCheckInfo &check : datasetChecks())
    {
        QString state = QStringLiteral("not run");
        for (const ProjectHealthCheck &ran : done)
        {
            if (ran.name != check.name)
            {
                continue;
            }
            state = QStringLiteral("%1, version %2%3, %4")
                    .arg(ran.passed ? QStringLiteral("passed") : QStringLiteral("problems left"))
                    .arg(ran.version)
                    .arg(ran.version < check.version ? QStringLiteral(" (now %1)").arg(check.version) : QString())
                    .arg(ran.when.isValid() ? QLocale().toString(ran.when.toLocalTime(), QLocale::ShortFormat) : QStringLiteral("date not known"));
        }
        lines.append(QStringLiteral("  %1: %2").arg(check.title, state));
    }
    m_healthChecksLabel->setText(lines.join(QLatin1Char('\n')));
}
