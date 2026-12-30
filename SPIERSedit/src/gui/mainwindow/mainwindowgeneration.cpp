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

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/commandstep.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "gui/dialogs/distributesegmentsdialog.h"
#include "app/guistate.h"
#include "ml/mlfeaturepresets.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/views/rangehistogramscene.h"
#include "project/segment.h"
#include "undo/undo.h"
#include "ml/mlinterface.h"
#include "ml/mlfileio.h"

#include <QFileDialog>
#include <QMessageBox>

#include <optional>

/**
 *
 * Replaces the ML features with @p preset's, asking first if there are
 * features already.
 *
 **/
void MainWindow::applyMLPreset(MLFeaturePresets::Preset preset)
{
    m_mlInterface->doPreset(static_cast<int>(preset), [this]()
    {
        return QMessageBox::question(this, "Confirm", "This will remove all features and replace them with a predefined set. Are you sure?",
                                     QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
    });
}

void MainWindow::boostSpinBoxChanged(int v)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Set LCE boost"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceBoost = v;
    });
}

void MainWindow::boostRadiusSpinBoxChanged(int v)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Set LCE radius"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceRadius = v;
    });
}

void MainWindow::boostAdjustSpinBoxChanged(int v)
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Set LCE adjustment"), true);
    project->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.lceAdjust = v;
    });
}

void MainWindow::on_actionHidden_masks_locked_for_generation_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Lock hidden masks for generation"));
    const bool locked = actionHidden_masks_locked_for_generation->isChecked();
    project->updateGenerationSettings([locked](ProjectGenerationSettings &generation)
    {
        generation.hiddenMasksLocked = locked;
    });
}

void MainWindow::applyUndoGenerationSettings(const UndoEvent &event, bool after)
{
    const ProjectPtr project = requireProject();
    if (!event.storedGenerationSettings) return;
    const UndoGenerationSettings &settings = after ? event.generationSettingsAfter : event.generationSettingsBefore;
    const UndoGenerationSettings current = currentGenerationSettings(*project);
    if (settings == current) return;
    const QList<Segment *> segments = project->segments();
    for (const UndoSegmentGeneration &generation : settings.segments)
    {
        for (Segment *segment : segments)
        {
            if (segment->id != generation.id) continue; //by Id: one no longer there is left out
            for (int c = 0; c < 3; c++) segment->linPercent[c] = generation.linPercent[c];
            segment->linGlobal = generation.linGlobal;
            segment->linInvert = generation.linInvert;
            segment->rangeBase = generation.rangeBase;
            segment->rangeTop = generation.rangeTop;
        }
    }
    project->updateGenerationSettings([&settings](ProjectGenerationSettings &generation)
    {
        generation = settings.project;
    });
    {
        // The controls show the values; blocked, so they make no step and generate nothing
        const QSignalBlocker redBlocker(generationPanel->LinearRedSpinBox);
        const QSignalBlocker greenBlocker(generationPanel->LinearGreenSpinBox);
        const QSignalBlocker blueBlocker(generationPanel->LinearBlueSpinBox);
        const QSignalBlocker globalBlocker(generationPanel->LinearGlobalSpinBox);
        const QSignalBlocker invertBlocker(generationPanel->GenInvert);
        const QSignalBlocker baseBlocker(generationPanel->SpinBoxRangeBase);
        const QSignalBlocker topBlocker(generationPanel->SpinBoxRangeTop);
        const QSignalBlocker boostBlocker(generationPanel->BoostSpinBox);
        const QSignalBlocker boostRadiusBlocker(generationPanel->BoostRadiusSpinBox);
        const QSignalBlocker boostAdjustBlocker(generationPanel->BoostAdjustSpinBox);
        const QSignalBlocker selectedOnlyBlocker(generationPanel->CheckBoxRangeSelectedOnly);
        const QSignalBlocker hardFillBlocker(generationPanel->CheckBoxRangeHardFill);
        const QSignalBlocker hiddenMasksBlocker(actionHidden_masks_locked_for_generation);
        const QSignalBlocker densityBlocker(generationPanel->spinGradientsPointDensity);
        const QSignalBlocker minDistBlocker(generationPanel->spinGradientsDistMin);
        const QSignalBlocker maxDistBlocker(generationPanel->spinGradientsDistMax);
        const QSignalBlocker minValueBlocker(generationPanel->spinGradientsDistMinEffect);
        const QSignalBlocker maxValueBlocker(generationPanel->spinGradientsDistMaxEffect);
        if (project->currentSegment() >= 0 && project->currentSegment() < segments.count())
        {
            setUpGenerationToolbox(project->currentSegment());
        }
        generationPanel->BoostSpinBox->setValue(settings.project.lceBoost);
        generationPanel->BoostRadiusSpinBox->setValue(settings.project.lceRadius);
        generationPanel->BoostAdjustSpinBox->setValue(settings.project.lceAdjust);
        generationPanel->CheckBoxRangeSelectedOnly->setChecked(settings.project.rangeSelectedOnly);
        generationPanel->CheckBoxRangeHardFill->setChecked(settings.project.rangeHardFill);
        actionHidden_masks_locked_for_generation->setChecked(settings.project.hiddenMasksLocked);
        setGradientDensity(settings.project.gradientDensity);
        setGradientMinDist(settings.project.gradientMinDist);
        setGradientMaxDist(settings.project.gradientMaxDist);
        setGradientMinDistValue(settings.project.gradientMinDistValue);
        setGradientMaxDistValue(settings.project.gradientMaxDistValue);
        guiState().rangeScene()->refresh(); //sets the range boxes too
    }
    showRadialSettings(); //the radial values came back with the project's generation settings; moves the sliders too
    doGradientsUpdate();
}

void MainWindow::on_actionCalculate_Features_triggered()
{
    m_mlInterface->calculateFeatureData(selectedSlices());
}

void MainWindow::on_actionSave_feature_set_triggered()
{
    const ProjectPtr project = requireProject();
    const QString filename = QFileDialog::getSaveFileName(this, "Save feature-set", MLFileIO::getWorkingPath(*project), "FEAT files (*.feat)");
    if (filename.isEmpty())
    {
        return;
    }
    m_mlInterface->saveFeaturesToFile(filename);
}

void MainWindow::on_actionLoad_feature_set_triggered()
{
    const ProjectPtr project = requireProject();
    const QString filename = QFileDialog::getOpenFileName(this, "Load feature-set", MLFileIO::getWorkingPath(*project), "FEAT files (*.feat)");
    if (filename.isEmpty())
    {
        return;
    }
    m_mlInterface->loadFeaturesFromFile(filename);
}

void MainWindow::on_actionRemove_feature_files_triggered()
{
    m_mlInterface->removeAllCacheFiles(false, [this](int fileCount)
    {
        return QMessageBox::question(this,
                                     "Confirm",
                                     QString("This will remove %1 feature cache files - proceed?")
                                     .arg(fileCount),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No)
               == QMessageBox::Yes;
    });
}

void MainWindow::on_actionClear_sample_triggered()
{
    m_mlInterface->resetRFAndSample();
}

void MainWindow::on_actionCT_simpl_triggered()
{
    applyMLPreset(MLFeaturePresets::Preset::CT_Simple);
}

void MainWindow::on_actionCT_complex_triggered()
{
    applyMLPreset(MLFeaturePresets::Preset::CT_Complex);
}

void MainWindow::on_actionColour_simple_triggered()
{
    applyMLPreset(MLFeaturePresets::Preset::Colour_Simple);
}

void MainWindow::on_actionColour_complex_triggered()
{
    applyMLPreset(MLFeaturePresets::Preset::Colour_Complex);
}

void MainWindow::on_actionMLAuto_Update_triggered()
{
    m_mlInterface->sampleAndTrain(selectedSlices(), actionIncremental_sampling->isChecked(), true);
}

void MainWindow::setUpGenerationToolbox(int s)
//takes segment and puts all values in
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    generationPanel->LinearRedSpinBox->setValue(segments[s]->linPercent[0]);
    generationPanel->LinearGreenSpinBox->setValue(segments[s]->linPercent[1]);
    generationPanel->LinearBlueSpinBox->setValue(segments[s]->linPercent[2]);
    generationPanel->LinearGlobalSpinBox->setValue(segments[s]->linGlobal);
    generationPanel->GenInvert->setChecked(segments[s]->linInvert);

}

void MainWindow::genButton()
{
    //public interface to the panel's slot
    generationPanel->on_GenerateButton_clicked();
}

void MainWindow::on_actionDistribute_over_range_triggered()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(this, QStringLiteral("Distribute segments over range"));
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();
    int count = 0;
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->activated && segmentsPanel->item(i) != nullptr)
            if (segmentsPanel->item(i)->isSelected()) count++;
    }
    if (count < 2) showMessageBox("Select as least two segments to distribute");
    else
    {
        DistributeSegmentsDialog dialog;
        dialog.exec();
        guiState().rangeScene()->refresh();
    }
}

void MainWindow::showRadialSettings()
{
    const ProjectPtr project = requireProject();
    const ProjectGenerationSettings generation = project->generationSettings();
    {
        const QSignalBlocker centreXBlocker(generationPanel->CentreX);
        const QSignalBlocker centreYBlocker(generationPanel->CentreY);
        const QSignalBlocker radiusBlocker(generationPanel->HardeningRadiusSpinBox);
        const QSignalBlocker adjustBlocker(generationPanel->AdjustRadialSpinBox);
        generationPanel->CentreX->setValue(generation.radialCentreX);
        generationPanel->CentreY->setValue(generation.radialCentreY);
        generationPanel->HardeningRadiusSpinBox->setValue(generation.radialRadius);
        generationPanel->AdjustRadialSpinBox->setValue(generation.radialAdjust);
    }
    generationPanel->showSpinBoxValuesOnSliders(); //blocked, the spin boxes did not move them
    centerIcon->placeCenter(generation.radialCentreX, generation.radialCentreY, generation.radialRadius);
    bh->setParams(generation.radialCentreX, generation.radialCentreY, generation.radialRadius, generation.radialAdjust);
}

void MainWindow::setGradientDensity(int v)
{
    generationPanel->spinGradientsPointDensity->setValue(v);
}

void MainWindow::setGradientMinDist(int v)
{
    generationPanel->spinGradientsDistMin->setValue(v);
}

void MainWindow::setGradientMaxDist(int v)
{
    generationPanel->spinGradientsDistMax->setValue(v);
}

void MainWindow::setGradientMinDistValue(int v)
{
    generationPanel->spinGradientsDistMinEffect->setValue(v);
}

void MainWindow::setGradientMaxDistValue(int v)
{
    generationPanel->spinGradientsDistMaxEffect->setValue(v);
}

/**
 * @brief MainWindow::doGradientsUpdate
 * Called when gradient settings change in the UI to trigger a preview update.
 * Refreshes the image view to reflect the new gradient values.
 */
void MainWindow::doGradientsUpdate()
{
    /// Redo preview with updated gradient values
    showImage(graphicsView);
}
