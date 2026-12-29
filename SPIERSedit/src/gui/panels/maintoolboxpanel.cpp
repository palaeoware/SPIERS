/**
 * @file
 * Source: The Main Toolbox: brightness brush settings, the mask and segment boxes, contrast and transparency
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

#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/panels/maintoolboxpanel.h"
#include "gui/panels/maskspanel.h"
#include "gui/panels/segmentspanel.h"
#include "gui/views/rangehistogramscene.h"
#include "gui/views/sliceimage.h"
#include "project/mask.h"
#include "project/projectmanager.h"
#include "project/segment.h"

MainToolboxPanel::MainToolboxPanel(QWidget *parent) : QWidget(parent)
{
    setupUi(this);
}

void MainToolboxPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

void MainToolboxPanel::on_TransSlider_valueChanged(int trans)
//Transparency setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([trans](ProjectDisplaySettings &display)
    {
        display.transparency = trans;
    });
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_MinSlider_valueChanged(int val)
//Min/max slider handlers
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMin = val;
    });
    if (MaxSlider->value() < (val))
    {
        MaxSlider->setValue(val);
        MaxSlider->update();
    }
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_MaxSlider_valueChanged(int val)
//Min/max slider handlers
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMax = val;
    });
    if (MinSlider->value() > val)
    {
        MinSlider->setValue(val);
        MinSlider->update();
    }
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_SpinUp_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = trans;
    });
}

void MainToolboxPanel::on_SpinDown_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = trans;
    });
}

void MainToolboxPanel::on_SpinSoft_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenSoft = trans;
    });
}

void MainToolboxPanel::on_MaskBoxLeft_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    if (m_refillingBoxes == false)
    {
        int old = project->selectedMask();
        project->setSelectedMask((MaskBoxLeft->itemData(index)).toInt());

        m_window->masksPanel->refreshMask(old);
        m_window->masksPanel->refreshMask(project->selectedMask());
    }
    return;
}

void MainToolboxPanel::on_MaskBoxRight_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    if (m_refillingBoxes == false)
    {
        int old = project->selectedRightMask();
        project->setSelectedRightMask((MaskBoxRight->itemData(index)).toInt());
        m_window->masksPanel->refreshMask(old);
        m_window->masksPanel->refreshMask(project->selectedRightMask());
        return;
    }
}

void MainToolboxPanel::on_SegBoxLeft_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    if (m_refillingBoxes == false)
    {
        int old = project->currentSegment();
        project->setCurrentSegment((SegBoxLeft->itemData(index)).toInt());
        if (old >= 0) m_window->segmentsPanel->refreshSegment(old);
        if (project->currentSegment() >= 0) m_window->segmentsPanel->refreshSegment(project->currentSegment());
        m_window->SetUpGenerationToolbox(project->currentSegment());
        showImage(m_window->graphicsView); //might update if grey mode
        guiState().rangeScene()->Refresh();
    }
}

void MainToolboxPanel::on_SegBoxRight_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();

    if (m_refillingBoxes == false)
    {
        int old = project->currentRightSegment();
        project->setCurrentRightSegment((SegBoxRight->itemData(index)).toInt());
        if (old >= 0) m_window->segmentsPanel->refreshSegment(old);
        if (project->currentRightSegment() >= 0) m_window->segmentsPanel->refreshSegment(project->currentRightSegment());
        showImage(m_window->graphicsView); //might update if grey mode
    }
}

void MainToolboxPanel::refreshMaskBoxes()
{
    const ProjectPtr project = requireProject();
    const QList<Mask *> maskSettings = project->maskSettings();
    const int maxUsedMask = project->maxUsedMask();
    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    MaskBoxLeft->clear();
    MaskBoxRight->clear();
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            if (maskSettings[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        MaskBoxLeft->addItem(maskSettings[i]->Name, QVariant(i));
        MaskBoxRight->addItem(maskSettings[i]->Name, QVariant(i));
    }


    int found = MaskBoxLeft->findData(project->selectedMask());
    if (found == -1) MaskBoxLeft->setCurrentIndex(0);
    else MaskBoxLeft->setCurrentIndex(found);

    found = MaskBoxLeft->findData(project->selectedRightMask());
    if (found == -1) MaskBoxRight->setCurrentIndex(0);
    else MaskBoxRight->setCurrentIndex(found);
    m_refillingBoxes = false;
}

void MainToolboxPanel::refreshSegmentBoxes()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();

    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    SegBoxLeft->clear();
    SegBoxRight->clear();
    SegBoxRight->addItem("[Delete All]", -2);

    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        SegBoxLeft->addItem(segments[i]->Name, QVariant(i));
        SegBoxRight->addItem(segments[i]->Name, QVariant(i));
    }

    int found = SegBoxLeft->findData(project->currentSegment());
    if (found == -1) SegBoxLeft->setCurrentIndex(0);
    else SegBoxLeft->setCurrentIndex(found);

    found = SegBoxRight->findData(project->currentRightSegment());
    if (found == -1) SegBoxRight->setCurrentIndex(0);
    else SegBoxRight->setCurrentIndex(found);

    m_refillingBoxes = false;

}
