/**
 * @file
 * Source: MLProgress, how machine-learning work reports its progress and asks whether to stop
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

#include "ml/mlprogress.h"

MLProgressListener *MLProgress::s_listener = nullptr;

void MLProgress::setListener(MLProgressListener *listener)
{
    s_listener = listener;
}

void MLProgress::show(const QString &highLevelText, const QString &detailText, const QString &windowTitle)
{
    if (s_listener)
    {
        s_listener->show(highLevelText, detailText, windowTitle);
    }
}

void MLProgress::setHighLevelText(const QString &text)
{
    if (s_listener)
    {
        s_listener->setHighLevelText(text);
    }
}

void MLProgress::setDetailText(const QString &text)
{
    if (s_listener)
    {
        s_listener->setDetailText(text);
    }
}

void MLProgress::hide()
{
    if (s_listener)
    {
        s_listener->hide();
    }
}

bool MLProgress::isCancelled()
{
    return s_listener && s_listener->isCancelled();
}
