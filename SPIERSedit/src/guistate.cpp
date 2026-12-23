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

#include "guistate.h"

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

void GuiState::setActive(bool active)
{
    m_active = active;
}

bool GuiState::timersPaused() const
{
    return m_timersPaused;
}

void GuiState::setTimersPaused(bool paused)
{
    m_timersPaused = paused;
}
