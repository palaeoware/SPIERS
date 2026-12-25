/**
 * @file
 * Header: Globals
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

#ifndef __GLOBALS_H__
#define __GLOBALS_H__

#include <QString>
#include <QStringList>
#include <QList>
#include <QByteArray>
#include <QDir>
#include <QImage>
#include <QMessageBox>
#include <QColor>
#include <QtDebug>
#include <QTreeWidgetItem>
#include <QTabWidget>
#include <QMutex>
#include <QGraphicsRectItem>
#include <QGraphicsTextItem>
#include <QTime>
#include "mlinterface.h"
#include "pointlist.h"
#include "mainwindow.h"
#include "curve.h"
#include "mask.h"
#include "outputobject.h"
#include "segment.h"

// ============================================================================
// COMPILE-TIME CONSTANTS
// ============================================================================

// Internal versions for input/output file purposes
#define SPEFILEVERSION 4
#define SPVFILEVERSION 1010

// Legal Stuff
#define COPYRIGHT "Copyright © 2008-2026 Mark D. Sutton, Russell J. Garwood, Alan R.T. Spencer"
#define LICENCE "This program comes with ABSOLUTELY NO WARRANTY. This is free software, and you are welcome to redistribute it under the conditions of the GPL v3 license"

// Programme Name
#define PRODUCTNAME "SPIERSedit"

// Email
#define EMAIL "palaeoware@gmail.com"

// Github
#define GITURL "https://github.com/"
#define GITREPOSITORY "palaeoware/SPIERS"
#define GITISSUE "/issues"

// OpenGL
#define GL_MAJOR 4
#define GL_MINOR 1
#define GL_MAJOR_MAC 4
#define GL_MINOR_MAC 1

// Read the Docs
#define READTHEDOCS "https://spiersedit.readthedocs.io/"

// Pixel manipulation macros (endian-sensitive, not portable)
#define ALPHA(pointer, offset) pointer[offset+3]
#define RED(pointer, offset) pointer[offset+2]
#define GREEN(pointer, offset) pointer[offset+1]
#define BLUE(pointer, offset) pointer[offset]

// Export gridding table scale
#define GRID_SCALE 32

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

extern void Error(QString message);
extern void Message(QString message);

extern void WriteSuperGlobals();            /// Save app settings to QSettings
extern void ReadSuperGlobals();             /// Load app settings from QSettings
extern void RecentFile(QString fname);      /// Add file to recent list
extern bool IsDatasetLoaded();              /// Check if project data loaded
extern void ResetFilesDirty();              /// Reset per-file dirty flags

#endif // __GLOBALS_H__
