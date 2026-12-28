/**
 * @file
 * Header: Recording what work changes on other slices, for its undo step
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

#ifndef SLICECHANGERECORDER_H
#define SLICECHANGERECORDER_H

#include <QList>

#include <functional>
#include <memory>

/**
 *
 * Records what work (generation) changes on each slice other than the
 * current one, for the undo step of the command that runs it. Call before()
 * as each slice starts, after() once it is generated and still in the
 * editor's buffers, and finish() at the end. The GUI makes the real one
 * (setGenerationRecorderFactory()); without it nothing is recorded.
 *
 **/
class SliceChangeRecorder
{
public:
    virtual ~SliceChangeRecorder() = default;

    /// Before @p slice is generated
    virtual void before(int slice) = 0;
    /// After the slice given to before() was generated
    virtual void after() = 0;
    /// The work is done: hands what was recorded to the command's step
    virtual void finish() = 0;
};

/// Makes the recorder for generation over @p selectedSlices that writes the segments @p segments
using SliceChangeRecorderFactory = std::function<std::unique_ptr<SliceChangeRecorder>(const QList<int> &selectedSlices, const QList<int> &segments)>;

/// Sets how generation makes its recorder (the GUI's records into the open CommandStep)
void setGenerationRecorderFactory(const SliceChangeRecorderFactory &factory);

/**
 *
 * The recorder for generation over @p selectedSlices that writes the
 * segments @p segments: the factory's (which may ask whether to keep a
 * large undo), or one that records nothing.
 *
 **/
std::unique_ptr<SliceChangeRecorder> makeGenerationRecorder(const QList<int> &selectedSlices, const QList<int> &segments);

#endif // SLICECHANGERECORDER_H
