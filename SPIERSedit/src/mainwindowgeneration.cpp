/**
 * @file
 * Source: Main Window: generation toolbox (linear, ML, range, LCE, radial, gradient)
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

#include "mainwindow.h"
#include "display.h"
#include "distributesegmentsdialog.h"
#include "guistate.h"
#include "mlfeaturepresets.h"
#include "progressdialog.h"
#include "rangehistogramscene.h"
#include "segment.h"
#include "undo.h"

#include <optional>

void MainWindow::BoostSpinBoxChanged(int v)
{
    CommandStep undoStep(this, QStringLiteral("Set LCE boost"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = v;
    });
}

void MainWindow::BoostRadiusSpinBoxChanged(int v)
{
    CommandStep undoStep(this, QStringLiteral("Set LCE radius"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = v;
    });
}

void MainWindow::BoostAdjustSpinBoxChanged(int v)
{
    CommandStep undoStep(this, QStringLiteral("Set LCE adjustment"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = v;
    });
}

void MainWindow::on_actionHidden_masks_locked_for_generation_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Lock hidden masks for generation"));
    const bool locked = actionHidden_masks_locked_for_generation->isChecked();
    requireProject()->updateGenerationSettings([locked](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = locked;
    });
}

void MainWindow::on_CheckBoxRangeSelectedOnly_toggled(bool checked)
{
    CommandStep undoStep(this, QStringLiteral("Set range selected only"));
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = checked;
    });
}

void MainWindow::on_CheckBoxRangeHardFill_toggled(bool checked)
{
    CommandStep undoStep(this, QStringLiteral("Set range hard fill"));
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = checked;
    });
}

void MainWindow::ApplyUndoGenerationSettings(const UndoEvent &event, bool after)
{
    if (!event.StoredGenerationSettings) return;
    const UndoGenerationSettings &settings = after ? event.GenerationSettingsAfter : event.GenerationSettingsBefore;
    const UndoGenerationSettings current = CurrentGenerationSettings();
    if (settings == current) return;
    const QList<Segment *> segments = requireProject()->segments();
    for (const UndoSegmentGeneration &generation : settings.Segments)
    {
        for (Segment *segment : segments)
        {
            if (segment->Id != generation.Id) continue; //by Id: one no longer there is left out
            for (int c = 0; c < 3; c++) segment->LinPercent[c] = generation.LinPercent[c];
            segment->LinGlobal = generation.LinGlobal;
            segment->LinInvert = generation.LinInvert;
            segment->RangeBase = generation.RangeBase;
            segment->RangeTop = generation.RangeTop;
        }
    }
    requireProject()->updateGenerationSettings([&settings](ProjectGenerationSettings &generation)
    {
        generation = settings.Project;
    });
    {
        // The controls show the values; blocked, so they make no step and generate nothing
        const QSignalBlocker redBlocker(LinearRedSpinBox);
        const QSignalBlocker greenBlocker(LinearGreenSpinBox);
        const QSignalBlocker blueBlocker(LinearBlueSpinBox);
        const QSignalBlocker globalBlocker(LinearGlobalSpinBox);
        const QSignalBlocker invertBlocker(GenInvert);
        const QSignalBlocker baseBlocker(SpinBoxRangeBase);
        const QSignalBlocker topBlocker(SpinBoxRangeTop);
        const QSignalBlocker boostBlocker(BoostSpinBox);
        const QSignalBlocker boostRadiusBlocker(BoostRadiusSpinBox);
        const QSignalBlocker boostAdjustBlocker(BoostAdjustSpinBox);
        const QSignalBlocker selectedOnlyBlocker(CheckBoxRangeSelectedOnly);
        const QSignalBlocker hardFillBlocker(CheckBoxRangeHardFill);
        const QSignalBlocker hiddenMasksBlocker(actionHidden_masks_locked_for_generation);
        const QSignalBlocker densityBlocker(spinGradientsPointDensity);
        const QSignalBlocker minDistBlocker(spinGradientsDistMin);
        const QSignalBlocker maxDistBlocker(spinGradientsDistMax);
        const QSignalBlocker minValueBlocker(spinGradientsDistMinEffect);
        const QSignalBlocker maxValueBlocker(spinGradientsDistMaxEffect);
        const QSignalBlocker centreXBlocker(CentreX);
        const QSignalBlocker centreYBlocker(CentreY);
        const QSignalBlocker radiusBlocker(HardeningRadiusSpinBox);
        const QSignalBlocker adjustBlocker(AdjustRadialSpinBox);
        if (requireProject()->currentSegment() >= 0 && requireProject()->currentSegment() < segments.count())
        {
            SetUpGenerationToolbox(requireProject()->currentSegment());
        }
        BoostSpinBox->setValue(settings.Project.lceBoost);
        BoostRadiusSpinBox->setValue(settings.Project.lceRadius);
        BoostAdjustSpinBox->setValue(settings.Project.lceAdjust);
        CheckBoxRangeSelectedOnly->setChecked(settings.Project.rangeSelectedOnly);
        CheckBoxRangeHardFill->setChecked(settings.Project.rangeHardFill);
        actionHidden_masks_locked_for_generation->setChecked(settings.Project.hiddenMasksLocked);
        SetGradientDensity(settings.Project.gradientDensity);
        SetGradientMinDist(settings.Project.gradientMinDist);
        SetGradientMaxDist(settings.Project.gradientMaxDist);
        SetGradientMinDistValue(settings.Project.gradientMinDistValue);
        SetGradientMaxDistValue(settings.Project.gradientMaxDistValue);
        SetRadialCentreX(settings.RadialCentreX);
        SetRadialCentreY(settings.RadialCentreY);
        SetRadialRadius(settings.RadialRadius);
        SetRadialAdjust(settings.RadialAdjust);
        guiState().rangeScene()->Refresh(); //sets the range boxes too
    }
    // What the controls' own handlers do
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
    DoGradientsUpdate();
}

void MainWindow::on_tabWidget_currentChanged(int index)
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
            DoGradientsUpdate();
        }
    }
}

void MainWindow::on_trainML_clicked()
{
    m_mlInterface->SampleAndTrain();
}

void MainWindow::on_btnMLActivateFeature_clicked()
{
    m_mlInterface->UIActivateSelectedFeatures(true);
}

void MainWindow::on_btnMLDeactivateFeature_clicked()
{
    m_mlInterface->UIActivateSelectedFeatures(false);
}

void MainWindow::on_btnMLAddFeature_clicked()
{
    m_mlInterface->UIAddFeature();
}

void MainWindow::on_btnMLRemoveFeature_clicked()
{
    m_mlInterface->UIDeleteSelectedFeatures();
}

void MainWindow::on_spinBoxMinSampleCount_valueChanged(int arg1)
{
    m_mlInterface->SetMinSampleCount(arg1);
}

void MainWindow::on_spinBoxMLTrees_valueChanged(int arg1)
{
    m_mlInterface->SetTreeCount(arg1);
}

void MainWindow::on_spinBoxMLDepth_valueChanged(int arg1)
{
    m_mlInterface->SetTreeDepth(arg1);
}

void MainWindow::on_spinBoxMLSampling_valueChanged(int arg1)
{
    m_mlInterface->SetSamplePercent(arg1);
}

void MainWindow::on_actionCalculate_Features_triggered()
{
    m_mlInterface->CalculateFeatureData();
}

void MainWindow::on_actionSave_feature_set_triggered()
{
    m_mlInterface->SaveFeaturesToFile();
}

void MainWindow::on_actionLoad_feature_set_triggered()
{
    m_mlInterface->LoadFeaturesFromFile();
}

void MainWindow::on_actionRemove_feature_files_triggered()
{
    m_mlInterface->RemoveAllCacheFiles(false);
}

void MainWindow::on_actionClear_sample_triggered()
{
    m_mlInterface->ResetRFAndSample();
}

void MainWindow::on_actionCT_simpl_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::CT_Simple);
}

void MainWindow::on_actionCT_complex_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::CT_Complex);
}

void MainWindow::on_actionColour_simple_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::Colour_Simple);
}

void MainWindow::on_actionColour_complex_triggered()
{
    m_mlInterface->DoPreset((int)MLFeaturePresets::Preset::Colour_Complex);
}

void MainWindow::on_actionMLAuto_Update_triggered()
{
    m_mlInterface->SampleAndTrain(true);
}

void MainWindow::SetUpGenerationToolbox(int s)
//takes segment and puts all values in
{
    const QList<Segment *> segments = requireProject()->segments();
    LinearRedSpinBox->setValue(segments[s]->LinPercent[0]);
    LinearGreenSpinBox->setValue(segments[s]->LinPercent[1]);
    LinearBlueSpinBox->setValue(segments[s]->LinPercent[2]);
    LinearGlobalSpinBox->setValue(segments[s]->LinGlobal);
    GenInvert->setChecked(segments[s]->LinInvert);

    //SpinBoxSparsity->setValue(Segments[s]->PolySparse);
    //SpinBoxOrder->setValue(static_cast<int>(Segments[s]->PolyOrder));
    //SpinBoxRetries->setValue(Segments[s]->PolyRetries);
    //SpinBoxConverge->setValue(Segments[s]->PolyConverge);
    //SpinBoxContrast->setValue(Segments[s]->PolyContrast);
}

void MainWindow::on_GenInvert_toggled(bool checked)
{
    CommandStep undoStep(this, QStringLiteral("Invert linear generation"));
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinInvert = checked;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_GenerateAuto_toggled(bool checked)
{
    Q_UNUSED(checked);
    //don't actually need to do anything here!
}

void MainWindow::on_GenerateButton_clicked()
{
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;

    // One undo step with every slice it changes (not machine learning's, whose generation is not undoable yet)
    static const QStringList STEP_LABELS = {QStringLiteral("Generate linear"), QString(), QStringLiteral("Generate range"), QStringLiteral("Generate LCE"),
                                            QStringLiteral("Radial correction"), QStringLiteral("Generate gradient")
                                           };
    std::optional<CommandStep> undoStep;
    const int tab = tabWidget->currentIndex();
    if (tab >= 0 && tab < STEP_LABELS.count() && !STEP_LABELS.at(tab).isEmpty()) undoStep.emplace(this, STEP_LABELS.at(tab));

    //save all my data
    ProgressDialog dialog;
    if (tabWidget->currentIndex() == 0) dialog.GenerateLinear(SliceSelectorList);
    if (tabWidget->currentIndex() == 1) m_mlInterface->Generate(SliceSelectorList);
    if (tabWidget->currentIndex() == 2) dialog.GenerateRange(SliceSelectorList);
    if (tabWidget->currentIndex() == 3) dialog.GenerateLCE(SliceSelectorList);
    if (tabWidget->currentIndex() == 4) dialog.GenerateRadial(SliceSelectorList, bh);
    if (tabWidget->currentIndex() == 5)
    {
        dialog.GenerateGradient(SliceSelectorList);
        chkGradientsPreview->setChecked(false); //always turn off preview after a generate
    }
    ShowImage(graphicsView);
}

void MainWindow::on_LinearRedSpinBox_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set linear red"), true);
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[0] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::GenButton()
{
    //public interface to private slot
    on_GenerateButton_clicked();
}

void MainWindow::on_LinearGreenSpinBox_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set linear green"), true);
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[1] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_LinearGreenSpinBox_editingFinished()
{
}

void MainWindow::on_LinearBlueSpinBox_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set linear blue"), true);
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[2] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_LinearGlobalSpinBox_valueChanged(int value )
{
    CommandStep undoStep(this, QStringLiteral("Set linear global"), true);
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinGlobal = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_SpinBoxRangeBase_valueChanged(int v )
{
    CommandStep undoStep(this, QStringLiteral("Set range base"), true);
    const QList<Segment *> segments = requireProject()->segments();
    if (guiState().active())
    {
        segments[requireProject()->currentSegment()]->RangeBase = v;
        if (v >= segments[requireProject()->currentSegment()]->RangeTop)
            SpinBoxRangeBase->setValue(segments[requireProject()->currentSegment()]->RangeTop - 1);
        else
            guiState().rangeScene()->Refresh();
        if (GenerateAuto->checkState()) GenButton();
    }
}

void MainWindow::on_SpinBoxRangeTop_valueChanged(int v)
{
    CommandStep undoStep(this, QStringLiteral("Set range top"), true);
    const QList<Segment *> segments = requireProject()->segments();
    if (guiState().active())
    {
        segments[requireProject()->currentSegment()]->RangeTop = v;
        //SpinBoxRangeBase->setMaximum(v-1);
        //SpinBoxRangeBase->setMaximum(Segments[CurrentSegment]->RangeTop-1);
        if (v <= segments[requireProject()->currentSegment()]->RangeBase)
            SpinBoxRangeTop->setValue(segments[requireProject()->currentSegment()]->RangeBase + 1);
        else
            guiState().rangeScene()->Refresh();
        if (GenerateAuto->checkState()) GenButton();
    }
}

void MainWindow::on_actionDistribute_over_range_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Distribute segments over range"));
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    int count = 0;
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->Activated && segments[i]->widgetitem != nullptr)
            if (segments[i]->widgetitem->isSelected()) count++;
    }
    if (count < 2) Message("Select as least two segments to distribute");
    else
    {
        DistributeSegmentsDialog dialog;
        dialog.exec();
        guiState().rangeScene()->Refresh();
    }
}

void MainWindow::on_SetCentre_clicked()
{
    CommandStep undoStep(this, QStringLiteral("Set radial centre"));
    PixelBuffersLocker pixelsLocker;
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;
    CentreX->setValue(colourBuffer.width() / 2);
    CentreY->setValue(colourBuffer.height() / 2);
}

void MainWindow::on_Measure_clicked()
{
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value()); //just in case
    bh->Measure(SliceSelectorList, CentreX->value(), CentreY->value(), labelHardeningData, HardeningRadiusSpinBox->value());
}

void MainWindow::on_ShowCenter_stateChanged(int arg1)
{
    if (arg1 == 0)
        centerIcon->ShowCenter(false);
    else
        centerIcon->ShowCenter(true);

}

void MainWindow::on_CentreX_valueChanged(int)
{
    CommandStep undoStep(this, QStringLiteral("Set radial centre X"), true);
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_CentreY_valueChanged(int)
{
    CommandStep undoStep(this, QStringLiteral("Set radial centre Y"), true);
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_HardeningRadiusSpinBox_valueChanged(int)
{
    CommandStep undoStep(this, QStringLiteral("Set radial radius"), true);
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_AdjustRadialSpinBox_valueChanged(int)
{
    CommandStep undoStep(this, QStringLiteral("Set radial adjustment"), true);
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_spinGradientsDistMinEffect_valueChanged(int arg1)
{
    CommandStep undoStep(this, QStringLiteral("Set gradient minimum value"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_spinGradientsDistMaxEffect_valueChanged(int arg1)
{
    CommandStep undoStep(this, QStringLiteral("Set gradient maximum value"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_spinGradientsDistMin_valueChanged(int arg1)
{
    CommandStep undoStep(this, QStringLiteral("Set gradient minimum distance"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_spinGradientsDistMax_valueChanged(int arg1)
{
    CommandStep undoStep(this, QStringLiteral("Set gradient maximum distance"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_spinGradientsPointDensity_valueChanged(int arg1)
{
    CommandStep undoStep(this, QStringLiteral("Set gradient point density"), true);
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_chkGradientsPreview_toggled(bool checked)
{
    guiState().setGradientPreview(checked);
    DoGradientsUpdate();
}

void MainWindow::SetRadialCentreX(int v)
{
    CentreX->setValue(v);
}

void MainWindow::SetRadialCentreY(int v)
{
    CentreY->setValue(v);
}

void MainWindow::SetRadialRadius(int v)
{
    HardeningRadiusSpinBox->setValue(v);
}

void MainWindow::SetRadialAdjust(int v)
{
    AdjustRadialSpinBox->setValue(v);
}

int MainWindow::GetRadialCentreX()
{
    return CentreX->value();
}

int MainWindow::GetRadialCentreY()
{
    return CentreY->value();
}

int MainWindow::GetRadialRadius()
{
    return HardeningRadiusSpinBox->value();
}

int MainWindow::GetRadialAdjust()
{
    return AdjustRadialSpinBox->value();
}

void MainWindow::SetGradientDensity(int v)
{
    spinGradientsPointDensity->setValue(v);
}

void MainWindow::SetGradientMinDist(int v)
{
    spinGradientsDistMin->setValue(v);
}

void MainWindow::SetGradientMaxDist(int v)
{
    spinGradientsDistMax->setValue(v);
}

void MainWindow::SetGradientMinDistValue(int v)
{
    spinGradientsDistMinEffect->setValue(v);
}

void MainWindow::SetGradientMaxDistValue(int v)
{
    spinGradientsDistMaxEffect->setValue(v);
}

/**
 * @brief MainWindow::DoGradientsUpdate
 * Called when gradient settings change in the UI to trigger a preview update.
 * Refreshes the image view to reflect the new gradient values.
 */
void MainWindow::DoGradientsUpdate()
{
    /// Redo preview with updated gradient values
    ShowImage(graphicsView);
}
