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

void MainToolboxPanel::on_transSlider_valueChanged(int trans)
//Transparency setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([trans](ProjectDisplaySettings &display)
    {
        display.transparency = trans;
    });
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_minSlider_valueChanged(int val)
//Min/max slider handlers
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMin = val;
    });
    if (maxSlider->value() < (val))
    {
        maxSlider->setValue(val);
        maxSlider->update();
    }
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_maxSlider_valueChanged(int val)
//Min/max slider handlers
{
    const ProjectPtr project = requireProject();
    project->updateDisplaySettings([val](ProjectDisplaySettings &display)
    {
        display.contrastMax = val;
    });
    if (minSlider->value() > val)
    {
        minSlider->setValue(val);
        minSlider->update();
    }
    showImage(m_window->graphicsView);
}

void MainToolboxPanel::on_spinUp_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = trans;
    });
}

void MainToolboxPanel::on_spinDown_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = trans;
    });
}

void MainToolboxPanel::on_spinSoft_valueChanged(int trans)
//Brush setting changed - store it in the project
{
    const ProjectPtr project = requireProject();
    project->updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenSoft = trans;
    });
}

void MainToolboxPanel::on_maskBoxLeft_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    if (m_refillingBoxes == false)
    {
        int old = project->selectedMask();
        project->setSelectedMask((maskBoxLeft->itemData(index)).toInt());

        m_window->masksPanel->refreshMask(old);
        m_window->masksPanel->refreshMask(project->selectedMask());
    }
    return;
}

void MainToolboxPanel::on_maskBoxRight_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    if (m_refillingBoxes == false)
    {
        int old = project->selectedRightMask();
        project->setSelectedRightMask((maskBoxRight->itemData(index)).toInt());
        m_window->masksPanel->refreshMask(old);
        m_window->masksPanel->refreshMask(project->selectedRightMask());
        return;
    }
}

void MainToolboxPanel::on_segBoxLeft_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    if (m_refillingBoxes == false)
    {
        int old = project->currentSegment();
        project->setCurrentSegment((segBoxLeft->itemData(index)).toInt());
        if (old >= 0) m_window->segmentsPanel->refreshSegment(old);
        if (project->currentSegment() >= 0) m_window->segmentsPanel->refreshSegment(project->currentSegment());
        m_window->setUpGenerationToolbox(project->currentSegment());
        showImage(m_window->graphicsView); //might update if grey mode
        guiState().rangeScene()->refresh();
    }
}

void MainToolboxPanel::on_segBoxRight_currentIndexChanged(int index)
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();

    if (m_refillingBoxes == false)
    {
        int old = project->currentRightSegment();
        project->setCurrentRightSegment((segBoxRight->itemData(index)).toInt());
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
    maskBoxLeft->clear();
    maskBoxRight->clear();
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            if (maskSettings[j]->listOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->listOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        maskBoxLeft->addItem(maskSettings[i]->name, QVariant(i));
        maskBoxRight->addItem(maskSettings[i]->name, QVariant(i));
    }


    int found = maskBoxLeft->findData(project->selectedMask());
    if (found == -1) maskBoxLeft->setCurrentIndex(0);
    else maskBoxLeft->setCurrentIndex(found);

    found = maskBoxLeft->findData(project->selectedRightMask());
    if (found == -1) maskBoxRight->setCurrentIndex(0);
    else maskBoxRight->setCurrentIndex(found);
    m_refillingBoxes = false;
}

void MainToolboxPanel::refreshSegmentBoxes()
{
    const ProjectPtr project = requireProject();
    const QList<Segment *> segments = project->segments();
    const int segmentCount = project->segmentCount();

    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    segBoxLeft->clear();
    segBoxRight->clear();
    segBoxRight->addItem("[Delete All]", -2);

    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->listOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->listOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        segBoxLeft->addItem(segments[i]->name, QVariant(i));
        segBoxRight->addItem(segments[i]->name, QVariant(i));
    }

    int found = segBoxLeft->findData(project->currentSegment());
    if (found == -1) segBoxLeft->setCurrentIndex(0);
    else segBoxLeft->setCurrentIndex(found);

    found = segBoxRight->findData(project->currentRightSegment());
    if (found == -1) segBoxRight->setCurrentIndex(0);
    else segBoxRight->setCurrentIndex(found);

    m_refillingBoxes = false;

}
