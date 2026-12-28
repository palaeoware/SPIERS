/**
 * @file
 * Source: Recording what work changes on other slices, for its undo step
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

#include "undo/slicechangerecorder.h"

namespace
{

/// Records nothing: work outside the GUI, or before the factory is set
class NoSliceChangeRecorder : public SliceChangeRecorder
{
public:
    void before(int) override {}
    void after() override {}
    void finish() override {}
};

}

static SliceChangeRecorderFactory s_generationRecorderFactory; /// See setGenerationRecorderFactory()

void setGenerationRecorderFactory(const SliceChangeRecorderFactory &factory)
{
    s_generationRecorderFactory = factory;
}

std::unique_ptr<SliceChangeRecorder> makeGenerationRecorder(const QList<int> &selectedSlices, const QList<int> &segments)
{
    if (s_generationRecorderFactory)
    {
        return s_generationRecorderFactory(selectedSlices, segments);
    }
    return std::make_unique<NoSliceChangeRecorder>();
}
