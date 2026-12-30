/**
 * @file
 * Source: Rewriting every working or source file at another compression level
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

#include "app/appsettings.h"
#include "app/globals.h"
#include "app/workprogress.h"
#include "io/fileio.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/recompression.h"
#include "project/projectmanager.h"
#include "project/slicewriter.h"

#include <QFile>
#include <QImage>
#include <QSaveFile>
#include <QVector>

void recompressWorkingFiles(Project &project, WorkProgress &progress, int level)
{
    // Rewrites every working file: queued writes first
    project.sliceWriter().flush();
    const int segmentCount = project.segmentCount();
    const ProjectSlices slices = project.slices();
    const int before = appSettings().fileCompressionLevel();

    saveChangedSliceData(project, project.currentFile());
    appSettings().setFileCompressionLevel(level);

    // Each slice is rewritten whole, and the loader reads either format: stopping between slices is safe
    progress.begin(QStringLiteral("Recompressing Files..."), true);
    const auto timersPaused = pauseTimersForWork();
    progress.setSteps(slices.fileCount);

    for (int i = 0; i < slices.fileCount; i++)
    {
        for (int n = 0; n < segmentCount; n++) loadSegmentImage(project, i, n);
        for (int n = 0; n < segmentCount; n++) saveSegmentImage(project, i, n);
        loadMasks(project, i);
        saveMasks(project, i);
        loadLocks(project, i);
        saveLocks(project, i);

        progress.setStep(i);
        if (progress.stopRequested()) break;
    }
    appSettings().setFileCompressionLevel(before);

    loadSliceData(project, project.currentFile());
    progress.end();
}

void recompressSourceFiles(Project &project, WorkProgress &progress, int level)
{
    // Each image is replaced whole, and the project names each where it is: stopping between images is safe
    progress.begin(QStringLiteral("Recompressing Files..."), true);
    const auto timersPaused = pauseTimersForWork();
    progress.setSteps(project.slices().fullFiles.count());
    QImage image;

    //do GS check

    bool sourceIsGrey = false;
    image.load(project.slices().fullFiles[0]);

    if (image.allGray() && image.format() != QImage::Format_Indexed8)
        if (progress.ask(QStringLiteral("Convert to Greyscale?"),
                         QStringLiteral("The first image at least appears to be a greyscale image saved as colour.\nDo you want to convert all images to greyscale? This slow the conversion process, but will save space and increase performance.\nClick 'Yes' if you want to convert all images to greyscale, or 'No' to proceed as normal.\n"),
                         WorkQuestion::YesNo)) sourceIsGrey = true;

    QVector <QRgb> clut(256);

    for (int i = 0; i < 256; i++)
        clut[i] = qRgb(i, i, i);

    const char *format = level == 0 ? "BMP" : (level == 1 ? "PNG" : "JPG");
    const int quality = level == 0 ? 0 : (level == 1 ? 50 : 100);
    int failures = 0; /// Files left as they were: unreadable, or the new file could not be written
    int done = 0;     /// Files dealt with before Escape stopped the work (all of them if it did not)
    for (int i = 0; i < project.slices().fullFiles.count(); i++)
    {
        const QString source = project.slices().fullFiles.at(i);
        const int lastdot = source.lastIndexOf(".");
        QString sfname = source.left(lastdot);
        if (level == 0) sfname += ".bmp";
        if (level == 1) sfname += ".png";
        if (level == 2) sfname += ".jpg";

        // The original goes only once its replacement is safely written: the
        // new file is written whole beside it (QSaveFile), even when it has
        // the same name, so a failed write never loses the source image
        bool written = false;
        if (image.load(source))
        {
            QImage converted = image;
            //convert to GS if necessary
            if (sourceIsGrey)
            {
                //Converting RGB to grey
                const QImage colour = image.convertToFormat(QImage::Format_RGB32);
                const int w = colour.width();
                const int h = colour.height();
                QImage imageGS(w, h, QImage::Format_Indexed8);
                imageGS.setColorTable(clut);
                for (int y = 0; y < h; y++)
                {
                    const uchar *data1 = colour.constScanLine(y);
                    uchar *data2 = imageGS.scanLine(y);
                    for (int x = 0; x < w; x++) data2[x] = RED(data1, 4 * x);
                }
                converted = imageGS;
            }
            QSaveFile out(sfname);
            written = out.open(QIODevice::WriteOnly) && converted.save(&out, format, quality) && out.commit();
        }
        if (!written)
        {
            failures++;
        }
        else
        {
            //remove old one if they are different
            if (source.toLower() != sfname.toLower()) QFile::remove(source);
            project.updateSlices([i, &sfname](ProjectSlices &slices)
            {
                slices.fullFiles[i] = sfname;
            });
        }

        done++;
        progress.setStep(i);
        if (progress.stopRequested()) break;
    }

    project.updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.files.clear();
            for (int i = 0; i < slices.fullFiles.count(); i += slices.zsparsity)
            {
                slices.files.append(slices.fullFiles[i]);
            }
            slices.fileCount = slices.files.count();
        }
        else slices.files = slices.fullFiles;
    });

    // Stopped part-way, the dataset holds grey and colour images: each slice's own format is used as it loads
    if (sourceIsGrey && failures == 0 && done == project.slices().fullFiles.count())
    {
        project.updateGeometry([](ProjectGeometry &geometry)
        {
            geometry.greyImage = true;
        });
    }
    if (sourceIsGrey) clearSliceCache(project);
    progress.end();
    writeProjectFile(project);
    if (failures > 0)
    {
        showMessageBox(QStringLiteral("%1 of %2 source files could not be converted (unreadable, or the new file could not be written); they were left as they were.")
                       .arg(failures).arg(project.slices().fullFiles.count()));
    }
}
