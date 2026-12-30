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
        {linearGlobalSlider, linearGlobalSpinBox}, {sliderBoost, boostSpinBox}, {sliderBoostRadius, boostRadiusSpinBox},
        {sliderBoostAdjust, boostAdjustSpinBox}, {sliderHardeningRadius, hardeningRadiusSpinBox}, {sliderBoostAdjust2, adjustRadialSpinBox},
        {sliderBoost4, spinGradientsDistMinEffect}, {sliderBoost5, spinGradientsDistMaxEffect}, {sliderBoost6, spinGradientsDistMin},
        {sliderBoost7, spinGradientsDistMax}, {sliderBoost8, spinGradientsPointDensity}
    };
    for (const QPair<QSlider *, QSpinBox *> &pair : pairs)
    {
        const QSignalBlocker blocker(pair.first); //the spin box already has the value
        pair.first->setValue(pair.second->value());
    }
}

void GenerationPanel::on_checkBoxRangeSelectedOnly_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range selected only"));
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = checked;
    });
}

void GenerationPanel::on_checkBoxRangeHardFill_toggled(bool checked)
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
    genInvert->setVisible(true);
    generateAuto->setVisible(true);

    if (index == 1 || index == 2 || index == 3 || index == 4 || index == 5) genInvert->setVisible(false);
    if (index == 1 || index == 3 || index == 4 || index == 5)
    {
        generateAuto->setCheckState(Qt::CheckState::Unchecked);
        generateAuto->setVisible(false);
    }
    if (index != 5)
    {
        if (chkGradientsPreview->isChecked())
        {
            chkGradientsPreview->setChecked(false);
            m_window->doGradientsUpdate();
        }
    }
}

void GenerationPanel::on_trainML_clicked()
{
    m_window->mlInterface()->sampleAndTrain(m_window->selectedSlices(), m_window->actionIncrementalSampling->isChecked());
}

void GenerationPanel::on_btnMLActivateFeature_clicked()
{
    m_window->mlInterface()->createSingletonsIfNeeded();
    m_featureTable->activateSelectedFeatures(true);
    m_window->mlInterface()->resetRFAndSample();
}

void GenerationPanel::on_btnMLDeactivateFeature_clicked()
{
    m_window->mlInterface()->createSingletonsIfNeeded();
    m_featureTable->activateSelectedFeatures(false);
    m_window->mlInterface()->resetRFAndSample();
}

void GenerationPanel::on_btnMLAddFeature_clicked()
{
    m_window->mlInterface()->createSingletonsIfNeeded();
    if (m_addFeatureDialog == nullptr)
    {
        m_addFeatureDialog = new MLAddFeature(m_window);
    }

    m_addFeatureDialog->runDialog();
    MLFeature *feature = m_addFeatureDialog->getResult();

    if (feature != nullptr)
    {
        m_window->mlInterface()->addFeatureInUse(feature);
    }
}

void GenerationPanel::on_btnMLRemoveFeature_clicked()
{
    m_window->mlInterface()->createSingletonsIfNeeded();
    if (m_featureTable->deleteSelectedFeatures() > 0)
    {
        m_window->mlInterface()->resetRFAndSample();
    }
}

GenerationPanel::~GenerationPanel() = default;

void GenerationPanel::featureDataReplaced()
{
    m_featureTable.reset();
}

void GenerationPanel::featureTableNeeded(MLCachedAccess *featureData)
{
    if (m_featureTable == nullptr)
    {
        m_featureTable = std::make_unique<MLFeatureUIManager>(featureData, tblMLFeatureList);
        m_featureTable->rebuild();
    }
}

void GenerationPanel::featuresChanged()
{
    m_featureTable->rebuild();
}

void GenerationPanel::importancesChanged()
{
    m_featureTable->refreshImportance();
}

void GenerationPanel::statusChanged(const QString &status)
{
    lblMLStatus->setText(status);
}

void GenerationPanel::currentSliceGenerated()
{
    showImage(m_window->graphicsView);
}

void GenerationPanel::on_spinBoxMinSampleCount_valueChanged(int arg1)
{
    m_window->mlInterface()->setMinSampleCount(arg1);
}

void GenerationPanel::on_spinBoxMLTrees_valueChanged(int arg1)
{
    m_window->mlInterface()->setTreeCount(arg1);
}

void GenerationPanel::on_spinBoxMLDepth_valueChanged(int arg1)
{
    m_window->mlInterface()->setTreeDepth(arg1);
}

void GenerationPanel::on_spinBoxMLSampling_valueChanged(int arg1)
{
    m_window->mlInterface()->setSamplePercent(arg1);
}

void GenerationPanel::on_genInvert_toggled(bool checked)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Invert linear generation"));
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->linInvert = checked;
    if (generateAuto->checkState()) on_generateButton_clicked();
}

void GenerationPanel::on_generateAuto_toggled(bool checked)
{
    Q_UNUSED(checked);
    //don't actually need to do anything here!
}

void GenerationPanel::on_generateButton_clicked()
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
    if (method() == GenerationMethod::MachineLearning) m_window->mlInterface()->generate(m_window->selectedSlices(), [this](const QStringList &zeroedNames)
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
    showImage(m_window->graphicsView);
}

void GenerationPanel::on_linearRedSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear red"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->linPercent[0] = value;
    if (generateAuto->checkState()) on_generateButton_clicked();
}

void GenerationPanel::on_linearGreenSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear green"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->linPercent[1] = value;
    if (generateAuto->checkState()) on_generateButton_clicked();
}

void GenerationPanel::on_linearGreenSpinBox_editingFinished()
{
}

void GenerationPanel::on_linearBlueSpinBox_valueChanged(int value)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear blue"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->linPercent[2] = value;
    if (generateAuto->checkState()) on_generateButton_clicked();
}

void GenerationPanel::on_linearGlobalSpinBox_valueChanged(int value )
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set linear global"), true);
    const QList<Segment *> segments = project->segments();
    segments[project->currentSegment()]->linGlobal = value;
    if (generateAuto->checkState()) on_generateButton_clicked();
}

void GenerationPanel::on_spinBoxRangeBase_valueChanged(int v )
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range base"), true);
    const QList<Segment *> segments = project->segments();
    if (guiState().active())
    {
        segments[project->currentSegment()]->rangeBase = v;
        if (v >= segments[project->currentSegment()]->rangeTop)
            spinBoxRangeBase->setValue(segments[project->currentSegment()]->rangeTop - 1);
        else
            guiState().rangeScene()->refresh();
        if (generateAuto->checkState()) m_window->genButton();
    }
}

void GenerationPanel::on_spinBoxRangeTop_valueChanged(int v)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set range top"), true);
    const QList<Segment *> segments = project->segments();
    if (guiState().active())
    {
        segments[project->currentSegment()]->rangeTop = v;
        if (v <= segments[project->currentSegment()]->rangeBase)
            spinBoxRangeTop->setValue(segments[project->currentSegment()]->rangeBase + 1);
        else
            guiState().rangeScene()->refresh();
        if (generateAuto->checkState()) m_window->genButton();
    }
}

void GenerationPanel::on_setCentre_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre"));
    PixelBuffersLocker pixelsLocker(*project);
    QImage &colourBuffer = project->colourArray();
    const ProjectSlices slices = project->slices();
    if (slices.fileCount == 0) return;
    centreX->setValue(colourBuffer.width() / 2);
    centreY->setValue(colourBuffer.height() / 2);
}

void GenerationPanel::on_measure_clicked()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    if (slices.fileCount == 0) return;
    const ProjectGenerationSettings generation = project->generationSettings();
    m_window->bh->setParams(generation.radialCentreX, generation.radialCentreY, generation.radialRadius, generation.radialAdjust); //just in case
    QList<int> selectedSlices;
    for (int i = 0; i < slices.files.count(); i++)
    {
        if (m_window->sliceSelectorList->item(i)->isSelected())
        {
            selectedSlices.append(i);
        }
    }
    m_window->bh->measure(*project, selectedSlices, generation.radialCentreX, generation.radialCentreY, [this](const QString &text)
    {
        labelHardeningData->setText(text);
    }, generation.radialRadius);
}

void GenerationPanel::on_showCenter_stateChanged(int arg1)
{
    if (arg1 == 0)
        m_window->centerIcon->showCenter(false);
    else
        m_window->centerIcon->showCenter(true);

}

void GenerationPanel::on_centreX_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre X"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialCentreX = arg1;
    });
    m_window->showRadialSettings();
}

void GenerationPanel::on_centreY_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial centre Y"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialCentreY = arg1;
    });
    m_window->showRadialSettings();
}

void GenerationPanel::on_hardeningRadiusSpinBox_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial radius"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialRadius = arg1;
    });
    m_window->showRadialSettings();
}

void GenerationPanel::on_adjustRadialSpinBox_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set radial adjustment"), true);
    project->updateGenerationSettings([arg1](ProjectGenerationSettings &generation)
    {
        generation.radialAdjust = arg1;
    });
    m_window->showRadialSettings();
}

void GenerationPanel::on_spinGradientsDistMinEffect_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient minimum value"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = arg1;
    });
    m_window->doGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMaxEffect_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient maximum value"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = arg1;
    });
    m_window->doGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMin_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient minimum distance"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = arg1;
    });
    m_window->doGradientsUpdate();
}

void GenerationPanel::on_spinGradientsDistMax_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient maximum distance"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = arg1;
    });
    m_window->doGradientsUpdate();
}

void GenerationPanel::on_spinGradientsPointDensity_valueChanged(int arg1)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Set gradient point density"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = arg1;
    });
    m_window->doGradientsUpdate();
}

void GenerationPanel::on_chkGradientsPreview_toggled(bool checked)
{
    guiState().setGradientPreview(checked);
    m_window->doGradientsUpdate();
}
