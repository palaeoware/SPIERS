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
#include "project/curve.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QImage>
#include <QStringList>
#include <QVector>

bool makeNewSegmentFiles(WorkProgress &progress, int snum)
{
    // Writes working files directly: queued writes first
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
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
    int lastsep, lastdot;
    for (int i = 0; i < slices.files.count(); i++)
    {
        QString Fname = slices.files.at(i);
        lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
        lastdot = Fname.lastIndexOf(".");

        QString sfname = QString("%1/%2/s%3_%4.bmp")
                         .arg(Fname.left(lastsep))
                         .arg(requireProject()->settingsFileName())
                         .arg(snum + 1)
                         .arg(Fname.mid(lastsep + 1, lastdot - lastsep - 1));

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
        Message(QStringLiteral("Could not write the new segment's files; no segment was added. Check the disk has space and the folder is not read-only."));
    }
    return complete;
}

void deleteSegments(WorkProgress &progress, QList <int> list)
{
    // Renames and removes working files: queued writes first
    requireProject()->sliceWriter().flush();
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const QList<Curve *> curves = requireProject()->curves();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    //1. Assemble a before and after list
    //2. Rename all the files
    //3. delete Segment items
    //4. delete extra GAs
    progress.begin(QStringLiteral("Deleting Segment Files..."), false);

    //First - work out a mask conversion table.
    QList <int> ToSegs;
    int ToSegPos = 0;

    //get conversion table
    for (int i = 0; i < requireProject()->segmentCount(); i++)
    {
        if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
            ToSegs.append(ToSegPos++);
        else
            ToSegs.append(-1);//means delete
    }


    //OK, should now have correct conversion list - now handle file changes
    progress.setSteps(slices.fullFiles.count() + 1);

    for (int i = 0; i < slices.fullFiles.count(); i++)
    {
        for (int seg = 0; seg < requireProject()->segmentCount(); seg++)
        {
            //this is inneficient but won't matter
            if (ToSegs[seg] != seg)
            {
                int lastsep, lastdot;
                QString Fname = slices.fullFiles.at(i);
                lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
                lastdot = Fname.lastIndexOf(".");

                // sfname is now from name WITHOUT extension
                QString sfname = QString("%1/%2/s%3_%4")
                                 .arg(Fname.left(lastsep))
                                 .arg(requireProject()->settingsFileName())
                                 .arg(seg + 1)
                                 .arg(Fname.mid(lastsep + 1, lastdot - lastsep - 1));

                bool png = false;
                QFile oldfile(sfname + ".bmp");
                if (!(oldfile.exists()))
                {
                    oldfile.setFileName(sfname + ".png");
                    png = true;
                }

                if ((oldfile.exists())) //if it doesn't exist then can't delete or copy - just ignore (will be for z-downsampling reasons I hope)
                {
                    if (ToSegs[seg] == -1)
                    {
                        oldfile.remove(); //delete
                    }
                    else
                    {
                        // Rename
                        int lastsep, lastdot;
                        QString Fname = slices.fullFiles.at(i);
                        lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
                        lastdot = Fname.lastIndexOf(".");

                        QString sfname2 = QString("%1/%2/s%3_%4")
                                          .arg(Fname.left(lastsep))
                                          .arg(requireProject()->settingsFileName())
                                          .arg(ToSegs[seg] + 1)
                                          .arg(Fname.mid(lastsep + 1, lastdot - lastsep - 1));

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
        int oldseg = curves[i]->Segment;
        if (oldseg > 0)
        {
            if (ToSegs[oldseg - 1] == -1) curves[i]->Segment = 0;
            else curves[i]->Segment = ToSegs[oldseg - 1] + 1;
        }
    }

    if (requireProject()->currentSegment() >= 0) if (ToSegs[requireProject()->currentSegment()] == -1) requireProject()->setCurrentSegment(0);
    if (requireProject()->currentRightSegment() >= 0) if (ToSegs[requireProject()->currentRightSegment()] == -1) requireProject()->setCurrentRightSegment(0);
    //Now hack apart the actual masksdetails list - move pointers as above

    //Shuffle the list back and drop the dead ones in one step, then delete them
    //(outside the Project lock, once no list holds them)
    const int oldSegmentCount = requireProject()->segmentCount();
    QList<Segment *> deadSegments;
    requireProject()->withSegments([&list, &ToSegs, &deadSegments, oldSegmentCount](QList<Segment *> &segments)
    {
        for (int i = 0; i < list.count(); i++) deadSegments.append(segments[list[i]]);

        //shuffle list back
        for (int i = 0; i < oldSegmentCount; i++)
        {
            if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
                segments[ToSegs[i]] = segments[i];
        }

        for (int i = 0; i < list.count(); i++) segments.removeLast();
    });
    qDeleteAll(deadSegments);

    requireProject()->adjustSegmentCount(-list.count());
    for (int i = 0; i < list.count(); i++)
    {
        delete greyArrays.takeLast();
    }

    //sort out output objects
    for (int i = 0; i < outputObjectsCount; i++)
        for (int j = 0; j < outputObjects[i]->ComponentSegments.count(); j++)
            outputObjects[i]->ComponentSegments[j] = ToSegs[outputObjects[i]->ComponentSegments[j]];

    progress.end();
}
