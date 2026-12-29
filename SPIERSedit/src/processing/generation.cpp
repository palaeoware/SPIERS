/**
 * @file
 * Source: Generating segments over the selected slices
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

#include "app/workprogress.h"
#include "io/slices/slicefiles.h"
#include "processing/beamhardening.h"
#include "processing/display.h"
#include "processing/generation.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "undo/slicechangerecorder.h"

void generateLinear(WorkProgress &progress, const QList<int> &selectedSlices)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = selectedSlices.count();
    const std::unique_ptr<SliceChangeRecorder> recorder = makeGenerationRecorder(selectedSlices, {requireProject()->currentSegment()});
    progress.begin(QStringLiteral("Generating linear segment files..."), true, c > 1);
    const auto timersPaused = pauseTimersForWork();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    if (c > 1) progress.setSteps(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {

        if (selectedSlices.contains(i))
        {
            recorder->before(i);
            MakeLinearGreyScale(requireProject()->currentSegment(), i, false);
            recorder->after();
        }
        if (c > 1) progress.setStep(item_count++);
        if (c > 1 && progress.stopRequested()) break;
    }
    recorder->finish();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}

void generateRange(WorkProgress &progress, const QList<int> &selectedSlices)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    int c = selectedSlices.count();
    // The segments it writes: the current one, or every activated one
    QList<int> written;
    for (int j = 0; j < segmentCount; j++)
    {
        if (requireProject()->generationSettings().rangeSelectedOnly ? j == requireProject()->currentSegment() : segments[j]->Activated) written.append(j);
    }
    const std::unique_ptr<SliceChangeRecorder> recorder = makeGenerationRecorder(selectedSlices, written);
    progress.begin(QStringLiteral("Generating range segment files..."), true, c > 1);
    const auto timersPaused = pauseTimersForWork();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    if (c > 1) progress.setSteps(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        if (selectedSlices.contains(i)) recorder->before(i);
        if (requireProject()->generationSettings().rangeSelectedOnly) if (selectedSlices.contains(i)) MakeRangeGreyScale(requireProject()->currentSegment(), i, false);
        if (!requireProject()->generationSettings().rangeSelectedOnly) if (selectedSlices.contains(i))
                for (int j = 0; j < segmentCount; j++) if (segments[j]->Activated) MakeRangeGreyScale(j, i, false);
        if (selectedSlices.contains(i)) recorder->after();

        if (c > 1) progress.setStep(item_count++);
        if (c > 1 && progress.stopRequested()) break;
    }
    recorder->finish();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}

void generateLCE(WorkProgress &progress, const QList<int> &selectedSlices)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = selectedSlices.count();
    const std::unique_ptr<SliceChangeRecorder> recorder = makeGenerationRecorder(selectedSlices, {requireProject()->currentSegment()});
    progress.begin(QStringLiteral("Perfoming Local Contrast Enhancement (LCE)..."), true, c > 1);
    const auto timersPaused = pauseTimersForWork();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    if (c > 1) progress.setSteps(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if (selectedSlices.contains(i))
        {
            recorder->before(i);
            ApplyLCE(requireProject()->currentSegment(), i, false);
            recorder->after();
        }
        if (c > 1) progress.setStep(item_count++);
        if (c > 1 && progress.stopRequested()) break;
    }
    //restore setup
    recorder->finish();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}

void generateRadial(WorkProgress &progress, const QList<int> &selectedSlices, BeamHardening *bh)
{
    const ProjectSlices slices = requireProject()->slices();
    //qDebug()<<"Here";
    if (!bh->HasSample())
        return;

    //qDebug()<<"... and Here";
    int c = selectedSlices.count();
    const std::unique_ptr<SliceChangeRecorder> recorder = makeGenerationRecorder(selectedSlices, {requireProject()->currentSegment()});
    progress.begin(QStringLiteral("Perfoming radial corrections ..."), true, c > 1);
    const auto timersPaused = pauseTimersForWork();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    if (c > 1) progress.setSteps(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if (selectedSlices.contains(i))
        {
            recorder->before(i);
            ApplyRadial(requireProject()->currentSegment(), i, bh, false);
            recorder->after();
        }
        if (c > 1) progress.setStep(item_count++);
        if (c > 1 && progress.stopRequested()) break;
    }
    //restore setup
    recorder->finish();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}

void generateGradient(WorkProgress &progress, const QList<int> &selectedSlices)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = selectedSlices.count();
    const std::unique_ptr<SliceChangeRecorder> recorder = makeGenerationRecorder(selectedSlices, {requireProject()->currentSegment()});
    progress.begin(QStringLiteral("Applying gradient corrections ..."), true, c > 1);
    const auto timersPaused = pauseTimersForWork();
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    if (c > 1) progress.setSteps(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if (selectedSlices.contains(i))
        {
            recorder->before(i);
            ApplyGradient(requireProject()->currentSegment(), i); //once: it used to run once per activated segment, adding the gradient again each time
            recorder->after();
            item_count++;
            if (c > 1)
            {
                progress.setStep(item_count);
                if (progress.stopRequested()) break;
            }
        }
    }
    //restore setup
    recorder->finish();
    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}

void generateAllBlank(WorkProgress &progress)
{

    const ProjectSlices slices = requireProject()->slices();
    progress.begin(QStringLiteral("Creating initial segment files..."), false);
    progress.setSteps(slices.files.count());
    for (int i = 0; i < slices.files.count(); i++)
    {
        MakeBlankGreyScale(requireProject()->currentSegment(), i, false);
        progress.setStep(i);
        progress.keepPainted();
    }

    loadSliceData(*requireProject(), requireProject()->currentFile());
    progress.end();
}
