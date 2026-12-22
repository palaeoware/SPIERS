/**
 * @file
 * Header: Deterministic synthetic image stacks for the SPIERSedit test harness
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

#ifndef SYNTHETICDATASET_H
#define SYNTHETICDATASET_H

#include <QString>
#include <QStringList>

/**
 *
 * Describes a synthetic CT-like image stack. The same spec always produces
 * byte-identical images, so results computed from it can be stored as golden
 * values and compared across code changes.
 *
 **/
struct DatasetSpec
{
    QString name;      /// Project name (also used for the .spe file and working directory)
    int width = 98;    /// Source image width in pixels (deliberately not a multiple of 4 by default)
    int height = 75;   /// Source image height in pixels
    int slices = 12;   /// Number of slices in the stack
    int seed = 1;      /// Seed for the deterministic noise generator
    QString notes;     /// Notes typed into the File > New dialog (empty by default)
    int zSparsity = 1; /// Z sampling set in the File > New dialog: use every zSparsity-th slice
    bool greyscale = false; /// Save the slices as 8-bit greyscale PNGs instead of RGB
};

/**
 *
 * Writes the stack described by @p spec as PNG files slice_000.png ... into
 * @p directory (created if needed). Each slice contains a smooth background
 * gradient, a bright sphere, a mid-grey box, a thin dark rod and low level
 * noise. Returns the absolute file paths in slice order, or an empty list on
 * failure.
 *
 **/
QStringList writeSyntheticDataset(const QString &directory, const DatasetSpec &spec);

#endif // SYNTHETICDATASET_H
