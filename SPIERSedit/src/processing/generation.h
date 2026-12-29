/**
 * @file
 * Header: Generating segments over the selected slices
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

#ifndef GENERATION_H
#define GENERATION_H

#include <QList>

class BeamHardening;
class Project;
class WorkProgress;

/*
 * Each generates the current segment (range: the current or every activated
 * one) on every slice in @p selectedSlices (indices into the slice list),
 * showing progress for more than one; Escape stops it between slices. Inside
 * a CommandStep the other slices' changes are recorded for its undo step
 * (makeGenerationRecorder()). The current slice is loaded again afterwards;
 * the caller redraws.
 */

/// Linear generation
void generateLinear(Project &project, WorkProgress &progress, const QList<int> &selectedSlices);
/// Range generation: the current segment, or every activated one (the range settings say which)
void generateRange(Project &project, WorkProgress &progress, const QList<int> &selectedSlices);
/// Local contrast enhancement
void generateLCE(Project &project, WorkProgress &progress, const QList<int> &selectedSlices);
/// Radial (beam hardening) correction with @p bh; nothing without a sample
void generateRadial(Project &project, WorkProgress &progress, const QList<int> &selectedSlices, BeamHardening *bh);
/// Gradient correction along the selected curve (the caller checks exactly one curve is selected)
void generateGradient(Project &project, WorkProgress &progress, const QList<int> &selectedSlices);

/**
 *
 * Writes a blank file of the current segment on every slice (a new
 * project's first segment), showing progress.
 *
 **/
void generateAllBlank(Project &project, WorkProgress &progress);

#endif // GENERATION_H
