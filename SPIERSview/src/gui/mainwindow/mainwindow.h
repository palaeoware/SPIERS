/**
 * @file
 * Header: Main Window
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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QtWidgets/QMainWindow>
#include <QtWidgets/QLabel>
#include <QTimer>
#include <QtWidgets/QListWidgetItem>
#include <QHBoxLayout>
#include <QShortcut>
#include <QElapsedTimer>

#include "app/workprogress.h"
#include "project/projectlistener.h"
#include "gui/views/gl3widget.h"
#include "gui/views/fullscreenwindow.h"

class LiveLink;
class ProjectManager;
class QTreeWidgetItem;

class SPV;
class ScaleGridOverlay;

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow, public WorkProgress, public ProjectListener
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    void resizeEvent(QResizeEvent *event);
    void moveEvent(QMoveEvent *event);
    void changeEvent( QEvent *event );
    void UpdateGL();
    void RefreshObjects();
    void EnableRenderCommands();
    void DisableRenderCommands();
    void RefreshUIFromData();
    void showProjectSwitchesInMenus();
    void KillSPV(int i);
    /// Whether EnableRenderCommands() is processing events: the command that called it may not have finished
    bool isEnablingRenderCommands() const;
    void setSamples(int i);
    void setSpecificProgress(int p);
    void setSpecificLabel(QString t);

    // WorkProgress: the bars and labels at the foot of the window
    void setOverallLabel(const QString &label) override;
    void setOverallPercent(int percent) override;
    void setStepLabel(const QString &label) override;
    void setStepPercent(int percent) override;
    void keepResponsive() override;
    bool ask(const QString &title, const QString &text, const QString &goOnButton) override;

    // ProjectListener: what the model code tells the window while it works
    void workStarted() override;
    void workFinished() override;
    void objectsChanged() override;
    void settingsChanged() override;
    void redrawNeeded() override;
    void updateScreenRatio();
    void setStartupArguments(const QString &fileName, const QString &linkName);
    QString linkName() const;
    QString openFileName() const;

    Ui::MainWindow *ui;
    GlWidget *gl3widget = nullptr;
    ScaleGridOverlay *gridOverlay;

    QHBoxLayout *gllayout;

    void updateLightColourButtons();
public slots:
    void showSpecificProgress();
    void releaseStartup();
    void onConnectivityChanged(bool online);

protected:
    bool eventFilter(QObject *object, QEvent *event);

private:

    bool mainWindowReady = false;
    bool isGLFullScreen = false;
    bool wasFullScreen = false;
    QRect lastGeometry;

    int specificprogress;
    QString specificlabel;
    bool FilterKeys; //set to false to turn off interception of keys needed for type-in boxes

    QList<int>Framenumbs;
    void StripDownForVoxml();
    void closeEvent(QCloseEvent *event);

    FullScreenWindow *fullScreenDialog;

    QLabel *scalelabel;
    QLabel *ktrlabel;

    bool m_isEnablingRenderCommands = false;
    LiveLink *m_liveLink = nullptr; // set if SPIERSedit started the program
    ProjectManager *m_projectManager = nullptr; // holds the open project (requireProject())
    QString m_startupFileName; // the file to open at start, from the command line (empty: ask)
    QString m_linkName; // the live link's name, if SPIERSedit started the program with "--link NAME"
    double m_screenRatio = 0.0; // the screen's device pixel ratio, passed on to the 3D view
    bool m_isStartTimerFired = false;
    QTimer *StartTimer;
    QTimer *SpinTimer;
    QTimer *PBtimer;

    QElapsedTimer  *time;
    void UnsetAllStereo();
    void DrawChildObjects(QList <bool> selflags, int parent);
    void RefreshOneItem(QTreeWidgetItem *item, int i);
    void ActionKey(QChar C);
    void SetResample();
    void SetIslands(int i);
    void SetSmoothing(int i);
    void SetTrans(int v);
    void RefreshPieces();
    void wheelEvent(QWheelEvent *event);
    void animationApplyStep();
    void animationSaveImage();
    QString AnimOutputDir;
    QString DegConvert(float angle);
    QString TransConvert(float trans);

    void SetShininess(int s);

private slots:
    void on_actionSet_Resampling_triggered();
    void on_actionZoom_In_triggered();
    void on_actionZoom_Out_triggered();
    void on_actionAnaglyph_Stereo_triggered();
    void on_actionSplit_Stereo_triggered();
    void on_actionNo_Stereo_triggered();
    void on_actionMute_Colours_triggered();
    void on_actionRotate_Clockwise_triggered();
    void on_actionRotate_Anticlockwise_triggered();
    void on_actionLarge_Rotate_Clockwise_triggered();
    void on_actionLarge_Rotate_Anticlockwise_triggered();
    void on_actionMove_away_from_viewer_triggered();
    void on_actionMove_towards_viewer_triggered();
    void on_actionLarge_Move_Closer_triggered();
    void on_actionLarge_Move_Away_triggered();
    void on_actionScreen_Capture_triggered();
    void on_treeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void on_actionBugIssueFeatureRequest_triggered();
    void on_actionCode_on_GitHub_triggered();
    void on_actionVery_Low_triggered();
    void on_actionLow_triggered();
    void on_actionMedium_triggered();
    void on_actionHigh_triggered();
    void on_actionVery_High_triggered();
    void on_actionOff_triggered();
    void on_actionVery_Weak_triggered();
    void on_actionWeak_triggered();
    void on_actionMedium_2_triggered();
    void on_actionStrongish_triggered();
    void on_actionStrong_triggered();
    void on_actionStrongest_triggered();
    void on_actionOff_2_triggered();
    void on_actionRemove_Tiny_triggered();
    void on_actionRemove_Small_triggered();
    void on_actionRemove_Medium_triggered();
    void on_actionRemove_Large_triggered();
    void on_actionRemove_All_triggered();
    void on_actionOpaque_2_triggered();
    void on_action75_Opaque_2_triggered();
    void on_action50_Opaque_triggered();
    void on_action25_Opaque_triggered();
    void on_action62_Opaque_triggered();
    void on_actionObject_Panel_triggered();
    void on_actionProgress_Bars_triggered();
    void on_actionAbout_triggered();
    void on_actionCheck_for_Updates_triggered();
    void on_actionTestCrashHandler_triggered();
    void on_actionQuick_Guide_triggered();
    void on_actionSave_Changes_triggered();
    void on_actionSave_As_triggered();
    void on_actionSave_Presurfaced_triggered();
    void on_actionResurface_Now_triggered();
    void on_actionAuto_Resurface_triggered();
    void on_actionDXF_triggered();
    void on_actionSTL_triggered();
    void on_actionShow_All_triggered();
    void on_actionHide_All_triggered();
    void on_actionInvert_Show_triggered();
    void on_actionSave_Memory_triggered();
    void on_actionImport_SPV_triggered();
    void on_actionImport_Replacement_triggered();
    void on_actionPieces_Panel_triggered();
    void on_actionOrthographic_View_triggered();
    void on_actionGroup_triggered();
    void on_actionUngroup_triggered();
    void on_actionMove_to_group_triggered();
    void on_action_Move_Up_triggered();
    void on_actionMove_Down_triggered();
    void on_PiecesList_itemSelectionChanged();
    void on_actionSelect_All_triggered();
    void on_actionSelect_None_triggered();
    void on_actionIncrease_Size_triggered();
    void on_actionDecrease_Size_triggered();
    void on_actionReset_Size_triggered();
    void on_PiecesList_itemDoubleClicked(QListWidgetItem *);
    void on_actionAANone_triggered();
    void on_action2x_triggered();
    void on_action4x_triggered();
    void on_action8x_triggered();
    void on_action16x_triggered();
    void UnsetAllAA();
    void StartTimer_fired();
    void SpinTimer_fired();
    void on_ClipStart_valueChanged(int clip);
    void on_ClipDepth_valueChanged(int clip);
    void on_ClipAngle_valueChanged(int clip);
    void on_actionAnimation_Panel_triggered();
    void on_actionClip_Controls_triggered();
    void on_actionRemove_Piece_triggered();
    void on_actionRescale_by_triggered();
    void on_actionInfo_triggered();
    void RedoInfoText();
    void on_infoTreeWidget_itemSelectionChanged();
    void on_infoTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);
    void deleteinfo();
    void on_actionShow_Scale_Grid_triggered();
    void on_actionSave_Finalised_As_triggered();
    void on_actionBackground_Colour_triggered();
    void on_actionManual_triggered();
    void on_actionScale_Grid_Colour_triggered();
    void on_actionMinor_Grid_Colour_triggered();
    void on_actionShow_Minor_Values_triggered();
    void on_actionSet_Image_Folder_triggered();
    void on_actionSave_Image_and_Apply_Step_triggered();
    void on_actionApply_Step_triggered();
    void on_actionApply_Steps_triggered();
    void on_actionApply_Multiple_Steps_Saving_Images_triggered();
    void on_SingleStepButton_pressed();
    void on_actionReset_to_default_position_triggered();
    void on_actionSet_new_default_position_triggered();
    void on_actionMatte_triggered();
    void on_actionSlightly_Shiny_triggered();
    void on_actionFairly_Shiny_triggered();
    void on_actionShiny_triggered();
    void on_actionShininessCustom_triggered();
    void on_actionTransparency_Custom_triggered();
    void on_actionSmoothing_Custom_triggered();
    void on_actionIsland_Removal_Custom_triggered();
    void on_actionBounding_Box_triggered();
    void on_MultipleStepButton_pressed();
    void on_actionFull_Screen_triggered();
    void on_actionReset_Scale_Grid_to_Defaults_triggered();
    void on_actionShow_Minor_Scale_Lines_triggered();
    void on_actionQuadric_Fidelity_Reduction_triggered();
    void on_actionLighting_Panel_triggered();
    void on_mainLightColourButton_clicked();
    void on_dialMainLightXY_valueChanged(int value);
    void on_mainLightZ_valueChanged(int value);
    void on_mainLightPower_valueChanged(int value);
    void on_secondaryLightColourButton_clicked();
    void on_headlightColourButton_clicked();
    void on_dialSecondaryLightXY_valueChanged(int value);
    void on_secondaryLightZ_valueChanged(int value);
    void on_secondaryLightPower_valueChanged(int value);
    void on_headlightPower_valueChanged(int value);
    void on_chkSecondaryLightActive_stateChanged(int newState);
    void on_chkHeadlightActive_stateChanged(int newState);
    void on_cmbShadowsMain_currentIndexChanged(int index);
    void on_cmbShadowsSecondary_currentIndexChanged(int index);
    void on_actionClear_Scale_Markers_triggered();
    void on_actionAdvancedPrefs_triggered();
    void on_actionExport_as_OBJ_triggered();
    void on_actionExport_as_FBX_triggered();
    void on_actionExport_as_Blend_triggered();
};


extern MainWindow *mainWindow;

#endif // MAINWINDOW_H
