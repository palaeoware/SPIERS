/**
 * @file
 * Header: Text dumps of SPIERSview's state for golden file comparison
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

#ifndef VIEWSTATEDUMP_H
#define VIEWSTATEDUMP_H

#include <QString>
#include <QStringList>

/**
 *
 * Dumps of what SPIERSview holds, as lines of text compared with golden files.
 * They compare data, never rendered pixels (those depend on the graphics driver).
 * Floating point values are rounded before they are printed or hashed, so that
 * compilers that round the last bit differently give the same lines; the
 * marching cubes surface (integers) is hashed exactly.
 *
 * While globals move into classes, these functions are the one place in the
 * tests that must follow each move (read the new home instead of the global).
 * The golden files must not change when that happens; if they do, the move
 * changed behaviour.
 *
 * Paths under @p workFolder are printed as <work>/..., and the program version as <version>.
 *
 **/

/// The model as a whole: file state, scale and limits, information fields, the pieces (SPVs)
QStringList dumpModel(const QString &workFolder);

/// What the view shows and the SPV file saves with the model: colours, scale grid, lighting, menu switches
QStringList dumpView();

/// Every object: settings, surface sizes and hashes, matrices, bounding box
QStringList dumpObjects();

/// The object tree and the pieces list as the window shows them
QStringList dumpPanels();

/// dumpModel(), dumpObjects() and dumpPanels()
QStringList dumpEverything(const QString &workFolder);

/// A value rounded to 4 decimals as text, never "-0.0000"
QString rounded(double value);

#endif // VIEWSTATEDUMP_H
