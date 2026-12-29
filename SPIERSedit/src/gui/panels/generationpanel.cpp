/**
 * @file
 * Source: The Generation panel: the generation tabs (linear, machine learning, range, LCE, radial, gradient)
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

#include "gui/panels/generationpanel.h"
#include "gui/mainwindow/commandstep.h"
#include "processing/beamhardening.h"
#include "gui/views/beamhardeningcentericon.h"
#include "processing/display.h"
#include "processing/generation.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/dialogs/mladdfeature.h"
#include "gui/panels/curvespanel.h"
#include "gui/panels/mlfeatureuimanager.h"
#include "ml/mlinterface.h"
#include "gui/dialogs/progressdialog.h"
#include "project/projectmanager.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "undo/undo.h"

#include <QPair>
#include <QMessageBox>
#include <QSignalBlocker>

#include <optional>

GenerationPanel::GenerationPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);
}

void GenerationPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

GenerationMethod GenerationPanel::method() const
{
    return static_cast<GenerationMethod>(tabWidget->currentIndex());
}

void GenerationPanel::showSpinBoxValuesOnSliders()
{
    const QList<QPair<QSlider *, QSpinBox *>> pairs =
    {
        {LinearGlobalSlider, LinearGlobalSpinBox}, {SliderBoost, BoostSpinBox}, {SliderBoostRadius, BoostRadiusSpinBox},
        {SliderBoostAdjust, BoostAdjustSpinBox}, {SliderHardeningRadius, HardeningRadiusSpinBox}, {SliderBoostAdjust_2, AdjustRadialSpinBox},
        {SliderBoost_4, spinGradientsDistMinEffect}, {SliderBoost_5, spinGradientsDistMaxEffect}, {SliderBoost_6, spinGradientsDistMin},
        {SliderBoost_7, spinGradientsDistMax}, {SliderBoost_8, spinGradientsPointDensity}
    };
    for (const QPair<QSlider *, QSpinBox *> &pair : pairs)
    {
        const QSignalBlocker blocker(pair.first); //the spin box already has the value
        pair.first->setValue(pair.second->value());
    }
}

void GenerationPanel::on_CheckBoxRangeSelectedOnly_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range selected only"));
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = checked;
    });
}

void GenerationPanel::on_CheckBoxRangeHardFill_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range hard fill"));
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = checked;
    });
}

void GenerationPanel::on_tabWidget_currentChanged(int index)
{
    GenInvert->setVisible(true);
    GenerateAuto->setVisible(true);

    if (index == 1 || index == 2 || index == 3 || index == 4 || index == 5) GenInvert->setVisible(false);
    if (index == 1 || index == 3 || index == 4 || index == 5)
    {
        GenerateAuto->setCheckState(Qt::CheckState::Unchecked);
        GenerateAuto->setVisible(false);
    }
    if (index != 5)
    {
        if (chkGradientsPreview->isChecked())
        {
            chkGradientsPreview->setChecked(false);
            m_window->DoGradientsUpdate();
        }
    }
}

void GenerationPanel::on_trainML_clicked()
{
    m_window->mlInterface()->SampleAndTrain(m_window->selectedSlices(), m_window->actionIncremental_sampling->isChecked());
}

void GenerationPanel::on_btnMLActivateFeature_clicked()
{
    m_window->mlInterface()->CreateSingletonsIfNeeded();
    m_featureTable->ActivateSelectedFeatures(true);
    m_window->mlInterface()->ResetRFAndSample();
}

void GenerationPanel::on_btnMLDeactivateFeature_clicked()
{
    m_window->mlInterface()->CreateSingletonsIfNeeded();
    m_featureTable->ActivateSelectedFeatures(false);
    m_window->mlInterface()->ResetRFAndSample();
}

void GenerationPanel::on_btnMLAddFeature_clicked()
{
    m_window->mlInterface()->CreateSingletonsIfNeeded();
    if (m_addFeatureDialog == nullptr)
    {
        m_addFeatureDialog = new MLAddFeature(m_window);
    }

    m_addFeatureDialog->Show();
    MLFeature *feature = m_addFeatureDialog->GetResult();

    if (feature != nullptr)
    {
        m_window->mlInterface()->AddFeatureInUse(feature);
    }
}

void GenerationPanel::on_btnMLRemoveFeature_clicked()
{
    m_window->mlInterface()->CreateSingletonsIfNeeded();
    if (m_featureTable->DeleteSelectedFeatures() > 0)
    {
        m_window->mlInterface()->ResetRFAndSample();
    }
}

GenerationPanel::~GenerationPanel() = default;

void GenerationPanel::featureDataReplaced()
{
    m_featureTable.reset();
}

void GenerationPanel::featureTableNeeded(MLCachedAccess *data)
{
    if (m_featureTable == nullptr)
    {
        m_featureTable = std::make_unique<MLFeatureUIManager>(data, tblMLFeatureList);
        m_featureTable->Rebuild();
    }
}

void GenerationPanel::featuresChanged()
{
    m_featureTable->Rebuild();
}

void GenerationPanel::importancesChanged()
{
    m_featureTable->RefreshImportance();
}

void GenerationPanel::statusChanged(const QString &status)
{
    lblMLStatus->setText(status);
}

void GenerationPanel::currentSliceGenerated()
{
    ShowImage(m_window->graphicsView);
}

void GenerationPanel::on_spinBoxMinSampleCount_valueChanged(int arg1)
{
    m_window->mlInterface()->SetMinSampleCount(arg1);
}

void GenerationPanel::on_spinBoxMLTrees_valueChanged(int arg1)
{
    m_window->mlInterface()->SetTreeCount(arg1);
}

void GenerationPanel::on_spinBoxMLDepth_valueChanged(int arg1)
{
    m_window->mlInterface()->SetTreeDepth(arg1);
}

void GenerationPanel::on_spinBoxMLSampling_valueChanged(int arg1)
{
    m_window->mlInterface()->SetSamplePercent(arg1);
}

void GenerationPanel::on_GenInvert_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Invert linear generation"));
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->LinInvert = checked;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void GenerationPanel::on_GenerateAuto_toggled(bool checked)
{
    Q_UNUSED(checked);
    //don't actually need to do anything here!
}

void GenerationPanel::on_GenerateButton_clicked()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    if (slices.fileCount == 0) return;

    // One undo step with every slice it changes (not machine learning's, whose generation is not undoable yet)
    static const QStringList STEP_LABELS = {QStringLiteral("Generate linear"), QString(), QStringLiteral("Generate range"), QStringLiteral("Generate LCE"),
                                            QStringLiteral("Radial correction"), QStringLiteral("Generate gradient")
                                           };
    std::optional<CommandStep> undoStep;
    const int tab = tabWidget->currentIndex();
    if (tab >= 0 && tab < STEP_LABELS.count() && !STEP_LABELS.at(tab).isEmpty()) undoStep.emplace(m_window, STEP_LABELS.at(tab));

    //save all my data
    ProgressDialog dialog;
    if (method() == GenerationMethod::Linear) generateLinear(*project, dialog, m_window->selectedSlices());
    if (method() == GenerationMethod::MachineLearning) m_window->mlInterface()->Generate(m_window->selectedSlices(), [this](const QStringList &zeroedNames)
    {
        return QMessageBox::question(m_window,
                                     "Hidden segments",
                                     QString("The following hidden segments will be set to 0 in the region being generated: %1. Continue?")
                                     .arg(zeroedNames.join(", ")),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No)
               == QMessageBox::Yes;
    });
    if (method() == GenerationMethod::Range) generateRange(*project, dialog, m_window->selectedSlices());
    if (method() == GenerationMethod::LCE) generateLCE(*project, dialog, m_window->selectedSlices());
    if (method() == GenerationMethod::Radial) generateRadial(*project, dialog, m_window->selectedSlices(), m_window->bh);
    if (method() == GenerationMethod::Gradient)
    {
        if (project->selectedCurve() == -1 || m_window->curvesPanel->selectedCurves().count() != 1)
        {
            QMessageBox::warning(nullptr, "Cannot proceed", "You must have one and only one curve selected to use gradient generation", QMessageBox::Ok);
        }
        else
        {
            generateGradient(*project, dialog, m_window->selectedSlices());
        }
        chkGradientsPreview->setChecked(false); //always turn off preview after a generate
    }
    ShowImage(m_window->graphicsView);
}

void GenerationPanel::on_LinearRedSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear red"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->LinPercent[0] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void GenerationPanel::on_LinearGreenSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear green"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->LinPercent[1] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void GenerationPanel::on_LinearGreenSpinBox_editingFinished()
{
}

void GenerationPanel::on_LinearBlueSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear blue"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->LinPercent[2] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void GenerationPanel::on_LinearGlobalSpinBox_valueChanged(int value )
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear global"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->LinGlobal = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void GenerationPanel::on_SpinBoxRangeBase_valueChanged(int v )
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range base"), true);
    const QList<Segment *> segments = project->segments();
    if (guiState().active())
    {
        segments[project->currentSegment()]->RangeBase = v;
        if (v >= segments[project->currentSegment()]->RangeTop)
            SpinBoxRangeBase->setValue(segments[project->currentSegment()]->RangeTop - 1);
        else
            guiState().rangeScene()->Refresh();
        if (GenerateAuto->checkState()) m_window->GenButton();
    }
}

void GenerationPanel::on_SpinBoxRangeTop_valueChanged(int v)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range top"), true);
    const QList<Segment *> segments = project->segments();
    if (guiState().active())
    {
        segments[project->currentSegment()]->RangeTop = v;
        //SpinBoxRangeBase->setMaximum(v-1);
        //SpinBoxRangeBase->setMaximum(Segments[CurrentSegment]->RangeTop-1);
        if (v <= segments[project->currentSegment()]->RangeBase)
            SpinBoxRangeTop->setValue(segments[project->currentSegment()]->RangeBase + 1);
        else
            guiState().rangeScene()->Refresh();
        if (GenerateAuto->checkState()) m_window->GenButton();
    }
}

void GenerationPanel::on_SetCentre_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre"));
    PixelBuffersLocker pixelsLocker(*project);
    QImage &colourBuffer = project->colourArray();
    const ProjectSlices slices = project->slices();
    if (slices.fileCount == 0) return;
    CentreX->setValue(colourBuffer.width() / 2);
    CentreY->setValue(colourBuffer.height() / 2);
}

void GenerationPanel::on_Measure_clicked()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    if (slices.fileCount == 0) return;
    const ProjectGenerationSettings generation = project->generationSettings();
    m_window->bh->SetParams(generation.radialCentreX, generation.radialCentreY, generation.radialRadius, generation.radialAdjust); //just in case
    QList<int> selectedSlices;
    for (int i = 0; i < slices.files.count(); i++)
    {
        if (m_window->SliceSelectorList->item(i)->isSelected())
        {
            selectedSlices.append(i);
        }
    }
    m_window->bh->Measure(*project, selectedSlices, generation.radialCentreX, generation.radialCentreY, [this](const QString &text)
    {
        labelHardeningData->setText(text);
    }, generation.radialRadius);
}

void GenerationPanel::on_ShowCenter_stateChanged(int arg1)
{
    if (arg1 == 0)
        m_window->centerIcon->ShowCenter(false);
    else
        m_window->centerIcon->ShowCenter(true);

}

void GenerationPanel::on_CentreX_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre X"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialCentreX = arg1;
    });
    m_window->ShowRadialSettings();
}

void GenerationPanel::on_CentreY_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre Y"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialCentreY = arg1;
    });
    m_window->ShowRadialSettings();
}

void GenerationPanel::on_HardeningRadiusSpinBox_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial radius"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialRadius = arg1;
    });
    m_window->ShowRadialSettings();
}

void GenerationPanel::on_AdjustRadialSpinBox_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial adjustment"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialAdjust = arg1;
    });
    m_window->ShowRadialSettings();
}

void GenerationPanel::on_spinGradientsDistMinEffect_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient minimum value"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = arg1;
    });
    m_window->DoGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMaxEffect_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient maximum value"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = arg1;
    });
    m_window->DoGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMin_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient minimum distance"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = arg1;
    });
    m_window->DoGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMax_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient maximum distance"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = arg1;
    });
    m_window->DoGradientsUpdate();
}

void GenerationPanel::on_spinGradientsPointDensity_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient point density"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = arg1;
    });
    m_window->DoGradientsUpdate();
}

void GenerationPanel::on_chkGradientsPreview_toggled(bool checked)
{
    guiState().setGradientPreview(checked);
    m_window->DoGradientsUpdate();
}
