/**
 * @file
 * Source: Creating and removing segment working files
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

#include "app/failurereport.h"
#include "app/globals.h"
#include "app/workprogress.h"
#include "io/segmentfiles.h"
#include "io/slices/workingfilepaths.h"
#include "project/curve.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QImage>
#include <QStringList>
#include <QVector>

bool makeNewSegmentFiles(Project &project, WorkProgress &progress, int snum)
{
    // Writes working files directly: queued writes first
    project.sliceWriter().flush();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    progress.begin(QStringLiteral("Creating Files..."), true);
    const auto timersPaused = pauseTimersForWork();
    progress.setSteps(slices.files.count());

    QImage tempimage(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);

    QVector <QRgb> ctable;
    ctable.resize(256);
    for (int i = 0; i < 256; i++)
        ctable[i] = qRgb(i, i, i);

    tempimage.setColorTable(ctable);
    tempimage.setColor(0, 1);
    tempimage.fill(0);

    QStringList written; /// The files written so far, removed again if the work stops
    bool failed = false;
    for (int i = 0; i < slices.files.count(); i++)
    {
        QString sfname = segmentFileStem(slices.files.at(i), project.settingsFileName(), snum) + QStringLiteral(".bmp");

        if (!tempimage.save(sfname))
        {
            failed = true;
            break;
        }
        written.append(sfname);
        progress.setStep(i);
        if (progress.stopRequested()) break;
    }
    const bool complete = !failed && written.count() == slices.files.count();
    if (!complete)
    {
        for (const QString &file : std::as_const(written)) QFile::remove(file);
    }
    progress.end();
    if (failed)
    {
        showMessageBox(QStringLiteral("Could not write the new segment's files; no segment was added. Check the disk has space and the folder is not read-only."));
    }
    return complete;
}

void deleteSegments(Project &project, WorkProgress &progress, QList <int> list)
{
    // Renames and removes working files: queued writes first
    project.sliceWriter().flush();
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const QList<Curve *> curves = project.curves();
    const int outputObjectsCount = project.outputObjectsCount();
    const int curveCount = project.curveCount();
    const ProjectSlices slices = project.slices();
    //1. Assemble a before and after list
    //2. Rename all the files
    //3. delete Segment items
    //4. delete extra GAs
    progress.begin(QStringLiteral("Deleting Segment Files..."), false);

    //First - work out a mask conversion table.
    QList <int> toSegs;
    int toSegPos = 0;

    //get conversion table
    for (int i = 0; i < project.segmentCount(); i++)
    {
        if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
            toSegs.append(toSegPos++);
        else
            toSegs.append(-1);//means delete
    }


    //OK, should now have correct conversion list - now handle file changes
    progress.setSteps(slices.fullFiles.count() + 1);

    for (int i = 0; i < slices.fullFiles.count(); i++)
    {
        for (int seg = 0; seg < project.segmentCount(); seg++)
        {
            //this is inneficient but won't matter
            if (toSegs[seg] != seg)
            {
                // sfname is now from name WITHOUT extension
                QString sfname = segmentFileStem(slices.fullFiles.at(i), project.settingsFileName(), seg);

                bool png = false;
                QFile oldfile(sfname + ".bmp");
                if (!(oldfile.exists()))
                {
                    oldfile.setFileName(sfname + ".png");
                    png = true;
                }

                if ((oldfile.exists())) //if it doesn't exist then can't delete or copy - just ignore (will be for z-downsampling reasons I hope)
                {
                    if (toSegs[seg] == -1)
                    {
                        oldfile.remove(); //delete
                    }
                    else
                    {
                        // Rename
                        QString sfname2 = segmentFileStem(slices.fullFiles.at(i), project.settingsFileName(), toSegs[seg]);

                        if (png)
                            sfname2.append(".png");
                        else
                            sfname2.append(".bmp");

                        while (!oldfile.rename(sfname2))
                        {
                            const QString message = QStringLiteral("Could not rename the segment file %1 to %2. Check it is not open in another program. "
                                                                   "If you stop trying, it keeps its old name, and its data shows in the wrong segment.")
                                                    .arg(oldfile.fileName(), sfname2);
                            if (reportWriteFailure(message, false) != WriteFailureChoice::RetryNow)
                            {
                                break;
                            }
                        }
                    }
                }
            }
            progress.setStep(i);
            progress.keepPainted();
        }
    }

    //sort out the curve segment selection
    for (int i = 0; i < curveCount; i++)
    {
        int oldseg = curves[i]->segment;
        if (oldseg > 0)
        {
            if (toSegs[oldseg - 1] == -1) curves[i]->segment = 0;
            else curves[i]->segment = toSegs[oldseg - 1] + 1;
        }
    }

    if (project.currentSegment() >= 0) if (toSegs[project.currentSegment()] == -1) project.setCurrentSegment(0);
    if (project.currentRightSegment() >= 0) if (toSegs[project.currentRightSegment()] == -1) project.setCurrentRightSegment(0);
    //Now hack apart the actual masksdetails list - move pointers as above

    //Shuffle the list back and drop the dead ones in one step, then delete them
    //(outside the Project lock, once no list holds them)
    const int oldSegmentCount = project.segmentCount();
    QList<Segment *> deadSegments;
    project.withSegments([&list, &toSegs, &deadSegments, oldSegmentCount](QList<Segment *> &segments)
    {
        for (int i = 0; i < list.count(); i++) deadSegments.append(segments[list[i]]);

        //shuffle list back
        for (int i = 0; i < oldSegmentCount; i++)
        {
            if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
                segments[toSegs[i]] = segments[i];
        }

        for (int i = 0; i < list.count(); i++) segments.removeLast();
    });
    qDeleteAll(deadSegments);

    project.adjustSegmentCount(-list.count());
    for (int i = 0; i < list.count(); i++)
    {
        delete greyArrays.takeLast();
    }

    //sort out output objects
    for (int i = 0; i < outputObjectsCount; i++)
        for (int j = 0; j < outputObjects[i]->componentSegments.count(); j++)
            outputObjects[i]->componentSegments[j] = toSegs[outputObjects[i]->componentSegments[j]];

    progress.end();
}
