/**
 * @file
 * Header: The logging categories of SPIERSedit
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

#include "app/logging.h"

Q_LOGGING_CATEGORY(lcApp, "spiersedit.app", QtInfoMsg)
Q_LOGGING_CATEGORY(lcGui, "spiersedit.gui", QtInfoMsg)
Q_LOGGING_CATEGORY(lcIo, "spiersedit.io", QtInfoMsg)
Q_LOGGING_CATEGORY(lcMl, "spiersedit.ml", QtInfoMsg)
Q_LOGGING_CATEGORY(lcPreview, "spiersedit.preview", QtInfoMsg)
Q_LOGGING_CATEGORY(lcProcessing, "spiersedit.processing", QtInfoMsg)
Q_LOGGING_CATEGORY(lcProject, "spiersedit.project", QtInfoMsg)
Q_LOGGING_CATEGORY(lcUndo, "spiersedit.undo", QtInfoMsg)
