/**
 * @file
 * Header: The logging categories of SPIERSedit, one per source folder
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

#ifndef LOGGING_H
#define LOGGING_H

#include <QLoggingCategory>

/**
 *
 * One logging category per source folder; log with qCDebug(lcIo), qCWarning(lcMl)
 * and so on, never with the plain qDebug(). Every category starts with debug
 * messages off and info, warnings and errors on. Turn more on with the
 * QT_LOGGING_RULES environment variable, for example
 * QT_LOGGING_RULES="spiersedit.ml.debug=true" or "spiersedit.*.debug=true".
 *
 **/
Q_DECLARE_LOGGING_CATEGORY(lcApp)        /// spiersedit.app: start-up, settings, failure reports
Q_DECLARE_LOGGING_CATEGORY(lcGui)        /// spiersedit.gui: the main window, panels and dialogs
Q_DECLARE_LOGGING_CATEGORY(lcIo)         /// spiersedit.io: the .spe file, slice files, export
Q_DECLARE_LOGGING_CATEGORY(lcMl)         /// spiersedit.ml: machine-learning generation and its caches
Q_DECLARE_LOGGING_CATEGORY(lcPreview)    /// spiersedit.preview: the 3D preview
Q_DECLARE_LOGGING_CATEGORY(lcProcessing) /// spiersedit.processing: generation and the slice image
Q_DECLARE_LOGGING_CATEGORY(lcProject)    /// spiersedit.project: the project, slice cache and writer
Q_DECLARE_LOGGING_CATEGORY(lcUndo)       /// spiersedit.undo: the undo history

#endif // LOGGING_H
