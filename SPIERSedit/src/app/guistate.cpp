/**
 * @file
 * Source: State of the editor window for the current run
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "app/guistate.h"

GuiState::GuiState()
{
}

GuiState &GuiState::instance()
{
    static GuiState state;
    return state;
}

GuiState &guiState()
{
    return GuiState::instance();
}

QString GuiState::launchFile() const
{
    return m_launchFile;
}

void GuiState::setLaunchFile(const QString &file)
{
    m_launchFile = file;
}

QString GuiState::currentOpenFileName() const
{
    return m_currentOpenFileName;
}

void GuiState::setCurrentOpenFileName(const QString &file)
{
    m_currentOpenFileName = file;
}

bool GuiState::active() const
{
    return m_active;
}

int GuiState::openCommandSteps() const
{
    return m_openCommandSteps;
}

void GuiState::setOpenCommandSteps(int count)
{
    m_openCommandSteps = count;
}

void GuiState::setActive(bool active)
{
    m_active = active;
}

bool GuiState::threeDStrokeActive() const
{
    return m_threeDStrokeActive;
}

void GuiState::setThreeDStrokeActive(bool active)
{
    m_threeDStrokeActive = active;
}

GuiState::LargeUndoRunAnswer GuiState::largeUndoRunAnswer() const
{
    return m_largeUndoRunAnswer;
}

void GuiState::setLargeUndoRunAnswer(const LargeUndoRunAnswer &answer)
{
    m_largeUndoRunAnswer = answer;
}

int GuiState::largeUndoQuestionsShown() const
{
    return m_largeUndoQuestionsShown;
}

void GuiState::noteLargeUndoQuestionShown()
{
    m_largeUndoQuestionsShown++;
}

GuiState::ThreeDUndoChoice GuiState::threeDUndoChoice() const
{
    return m_threeDUndoChoice;
}

void GuiState::setThreeDUndoChoice(ThreeDUndoChoice choice)
{
    m_threeDUndoChoice = choice;
}

qint64 GuiState::threeDUndoAskBytes() const
{
    return m_threeDUndoAskBytes;
}

void GuiState::setThreeDUndoAskBytes(qint64 bytes)
{
    m_threeDUndoAskBytes = bytes;
}

int GuiState::slowWorkShowAfterMs() const
{
    return m_slowWorkShowAfterMs;
}

void GuiState::setSlowWorkShowAfterMs(int milliseconds)
{
    m_slowWorkShowAfterMs = milliseconds;
}

SlowWorkProgress *GuiState::slowWorkProgress() const
{
    return m_slowWorkProgress;
}

void GuiState::setSlowWorkProgress(SlowWorkProgress *progress)
{
    m_slowWorkProgress = progress;
}

bool GuiState::timersPaused() const
{
    return m_timersPaused;
}

void GuiState::setTimersPaused(bool paused)
{
    m_timersPaused = paused;
}

int GuiState::lastMouseX() const
{
    return m_lastMouseX;
}

void GuiState::setLastMouseX(int x)
{
    m_lastMouseX = x;
}

int GuiState::lastMouseY() const
{
    return m_lastMouseY;
}

void GuiState::setLastMouseY(int y)
{
    m_lastMouseY = y;
}

bool GuiState::mouseMoved() const
{
    return m_mouseMoved;
}

void GuiState::setMouseMoved(bool moved)
{
    m_mouseMoved = moved;
}

bool GuiState::rebuildingLists() const
{
    return m_rebuildingLists;
}

void GuiState::setRebuildingLists(bool rebuilding)
{
    m_rebuildingLists = rebuilding;
}

bool GuiState::noSelectionUpdate() const
{
    return m_noSelectionUpdate;
}

void GuiState::setNoSelectionUpdate(bool noUpdate)
{
    m_noSelectionUpdate = noUpdate;
}

bool GuiState::listPressIsDoubleClick(const QTreeWidgetItem *item, int column)
{
    const QTime now = QTime::currentTime();
    if (m_lastColumnPressed == column && m_lastItemPressed == item && m_lastTimePressed.msecsTo(now) < 500)
    {
        return true;
    }
    m_lastItemPressed = item;
    m_lastTimePressed = now;
    m_lastColumnPressed = column;
    return false;
}

QElapsedTimer &GuiState::listDoubleClickTimer()
{
    return m_listDoubleClickTimer;
}

bool GuiState::redrawNeeded() const
{
    return m_redrawNeeded;
}

void GuiState::setRedrawNeeded(bool needed)
{
    m_redrawNeeded = needed;
}

bool GuiState::gradientPreview() const
{
    return m_gradientPreview;
}

void GuiState::setGradientPreview(bool preview)
{
    m_gradientPreview = preview;
}

QGraphicsPixmapItem *GuiState::mainImage() const
{
    return m_mainImage;
}

void GuiState::setMainImage(QGraphicsPixmapItem *image)
{
    m_mainImage = image;
}

double GuiState::viewZoom() const
{
    return m_viewZoom;
}

void GuiState::setViewZoom(double zoom)
{
    m_viewZoom = zoom;
}

SliceScene *GuiState::scene() const
{
    return m_scene;
}

void GuiState::setScene(SliceScene *scene)
{
    m_scene = scene;
}

RangeHistogramScene *GuiState::rangeScene() const
{
    return m_rangeScene;
}

void GuiState::setRangeScene(RangeHistogramScene *scene)
{
    m_rangeScene = scene;
}

HistogramView *GuiState::histogram() const
{
    return m_histogram;
}

void GuiState::setHistogram(HistogramView *histogram)
{
    m_histogram = histogram;
}

QList<QGraphicsItem *> &GuiState::curveMarkers()
{
    return m_curveMarkers;
}
