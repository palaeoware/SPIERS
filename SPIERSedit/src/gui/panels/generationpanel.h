/**
 * @file
 * Header: The Generation panel: the generation tabs (linear, machine learning, range, LCE, radial, gradient)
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

#ifndef GENERATIONPANEL_H
#define GENERATIONPANEL_H

#include "ml/mlinterfacelistener.h"
#include "processing/generationmethod.h"
#include "ui_generationpanel.h"

#include <QWidget>

#include <memory>

class MainWindow;
class MLAddFeature;
class MLFeatureUIManager;

/**
 *
 * The Generation panel (the contents of the Generate dock): the tabs of the
 * generation methods (linear, machine learning, range, LCE, radial
 * correction, gradient) with their controls, Generate auto and the Generate
 * button. Its slots write each control's value to the project or the current
 * segment as an undo step (runs of one control merge) and generate when
 * Generate auto is on. MainWindow fills the controls from the project
 * (setUpGenerationToolbox(), showRadialSettings(), the gradient setters) and
 * applies undo steps to them (applyUndoGenerationSettings()), and keeps the
 * LCE boxes' handlers and the menu commands.
 *
 **/
class GenerationPanel : public QWidget, public Ui::GenerationPanel, public MLInterfaceListener
{
    Q_OBJECT

public:
    explicit GenerationPanel(QWidget *parent = nullptr);
    ~GenerationPanel() override;

    // MLInterfaceListener: the feature table, the status line and the slice image
    void featureDataReplaced() override;
    void featureTableNeeded(MLCachedAccess *data) override;
    void featuresChanged() override;
    void importancesChanged() override;
    void statusChanged(const QString &status) override;
    void currentSliceGenerated() override;

    /// The main window, for undo steps, the slice list and generation; set once after its setupUi()
    void setMainWindow(MainWindow *window);

    /// The generation method of the tab shown
    GenerationMethod method() const;

    /**
     *
     * Moves each slider to its spin box's value. The form connects each pair,
     * but a spin box set with its signals blocked (undo, opening a project)
     * leaves its slider behind: call this afterwards.
     *
     **/
    void showSpinBoxValuesOnSliders();

public slots:
    void on_GenerateButton_clicked();

private slots:
    void on_CheckBoxRangeSelectedOnly_toggled(bool checked);
    void on_CheckBoxRangeHardFill_toggled(bool checked);
    void on_tabWidget_currentChanged(int index);
    void on_trainML_clicked();
    void on_btnMLActivateFeature_clicked();
    void on_btnMLDeactivateFeature_clicked();
    void on_btnMLAddFeature_clicked();
    void on_btnMLRemoveFeature_clicked();
    void on_spinBoxMinSampleCount_valueChanged(int arg1);
    void on_spinBoxMLTrees_valueChanged(int arg1);
    void on_spinBoxMLDepth_valueChanged(int arg1);
    void on_spinBoxMLSampling_valueChanged(int arg1);
    void on_GenInvert_toggled(bool checked);
    void on_GenerateAuto_toggled(bool checked);
    void on_LinearRedSpinBox_valueChanged(int value);
    void on_LinearGreenSpinBox_valueChanged(int value);
    void on_LinearGreenSpinBox_editingFinished();
    void on_LinearBlueSpinBox_valueChanged(int value);
    void on_LinearGlobalSpinBox_valueChanged(int value );
    void on_SpinBoxRangeBase_valueChanged(int v );
    void on_SpinBoxRangeTop_valueChanged(int v);
    void on_SetCentre_clicked();
    void on_Measure_clicked();
    void on_ShowCenter_stateChanged(int arg1);
    void on_CentreX_valueChanged(int arg1);
    void on_CentreY_valueChanged(int arg1);
    void on_HardeningRadiusSpinBox_valueChanged(int arg1);
    void on_AdjustRadialSpinBox_valueChanged(int arg1);
    void on_spinGradientsDistMinEffect_valueChanged(int arg1);
    void on_spinGradientsDistMaxEffect_valueChanged(int arg1);
    void on_spinGradientsDistMin_valueChanged(int arg1);
    void on_spinGradientsDistMax_valueChanged(int arg1);
    void on_spinGradientsPointDensity_valueChanged(int arg1);
    void on_chkGradientsPreview_toggled(bool checked);

private:
    MainWindow *m_window = nullptr;            /// The main window (not owned)
    std::unique_ptr<MLFeatureUIManager> m_featureTable; /// Fills the ML feature table from the feature data, once there is some
    MLAddFeature *m_addFeatureDialog = nullptr; /// The Add feature dialog, made when first needed (a child of the window)
};

#endif // GENERATIONPANEL_H
