/**
 * @file
 * Header: Display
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

#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <QImage>
#include <QString>
#include "app/globals.h"
#include "project/bytearray2d.h"
#include "processing/beamhardening.h"
#include <QList>

#include <functional>

class Project;
#include "project/labelledpoint.h"
#include "processing/generationmethod.h"

/// The machine-learning training labels of the given working slices (in order): a sample of @p percentage of
/// each slice's locked pixels, labelled with the segment brightest there. @p sliceStarted is told each slice.
extern QList<LabelledPoint> GenerateLabels(Project &project, const QList<int> &sliceIndexes, int percentage, const std::function<void(int)> &sliceStarted);
/// Empties the project's grey arrays (one empty entry per segment) and, once running, the slice cache
extern void ResetGreyArrays(Project &project);
/// Makes the slice image shown in the main view (source data, masks, segments) into @p myimage
extern void AlterImage(Project &project, QImage *myimage);
extern void MakeLinearGreyScale(Project &project, int seg, int fnum, bool flag);
extern void ApplyLCE(Project &project, int seg, int fnum, bool flag);
extern void ApplyGradient(Project &project, int seg, int fnum);
extern void ApplyRadial(Project &project, int seg, int fnum, BeamHardening *bh, bool flag);
extern void MakeBlankGreyScale(Project &project, int seg, int fnum, bool flag);
extern uchar GreyScalePixel(int w, int h, int r, int g, int b, int glob, const ProjectGeometry &geometry, QImage &colourImage);
extern uchar LCEPixel(int w, int h, uchar *original_data, QByteArray *new_locks, const ProjectGeometry &geometry, const ProjectGenerationSettings &generation);
extern uchar RadialPixel(int w, int h, uchar *original_data, QByteArray *new_locks, BeamHardening *bh, const ProjectGeometry &geometry);
extern bool HasLegacyPolynomial(const Segment *segment);
extern void MakePolyGreyScale(Project &project, int seg, int fnum, bool flag);
extern void MakeRangeGreyScale(Project &project, int seg, int fnum, bool flag);
extern uchar PolyPixel(int w, int h, int seg, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, double polyContrast);
extern uchar RangePixel(int w, int h, int bot, int top, double cen, double gra, int seg, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, const ProjectGenerationSettings &generation);
/// One pixel of a segment's grey levels made by @p method (linear, range or LCE; 0 otherwise)
extern uchar GenPixel(GenerationMethod method, int x, int y, int s, QVector<uchar> *sample, QByteArray *locks, const ProjectGeometry &geometry, const QList<Segment *> &segments, QImage &colourImage, const ProjectGenerationSettings &generation);
extern double CalcPoly(unsigned char r, unsigned char g, unsigned char b, Segment *seg);
extern QByteArray DoMaskLocking(Project &project);
extern QVector<int> GetSegmentMap(Project &project);

#endif // __DISPLAY_H__
