/**
 * @file
 * Source: Resample Dialog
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

#include "app/failurereport.h"
#include "project/curve.h"
#include "gui/dialogs/resampledialog.h"
#include "app/guistate.h"
#include "app/globals.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "io/fileio.h"
#include "io/slices/greyfiles.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "io/slices/sourceimagefiles.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/views/paintbrush.h"
#include "ml/mlinterface.h"

#include <QFileInfo>
#include <QMessageBox>
#include <QMutexLocker>

ResampleDialog::ResampleDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    setupUi(this);

    QString t = label->text();
    QTextStream ts(&t);
    ts << geometry.colMonoScale << ")";
    label->setText(t);

    t = label2->text();
    QTextStream ts2(&t);
    ts2 << slices.zsparsity << ")";
    label2->setText(t);

    spinBox->setValue(geometry.colMonoScale);
    SpinBoxZ->setValue(slices.zsparsity);
}

int ResampleDialog::ClosestTo(QString NewFileString)
{
    const ProjectSlices slices = requireProject()->slices();
    //find the closest entry in Files to this
    int i = slices.fullFiles.indexOf(NewFileString);

    if (i == -1)
    {
        reportProgramError(QStringLiteral("Resample: a new slice is not among the source slices. Its curves are copied from the first slice."));
        return 0;
    }

    bool up = false;
    int posup = i;
    int posdown = i;
    do
    {
        if (up)
        {
            posup++;
            if (posup < slices.fullFiles.count())
            {
                if (slices.files.indexOf(slices.fullFiles[posup]) != -1) return posup;
            }
        }
        else
        {
            posdown--;
            if (posdown >= 0)
            {
                if (slices.files.indexOf(slices.fullFiles[posdown]) != -1) return posdown;
            }
        }
        up = !up;
    }
    while (posup < slices.fullFiles.count() || posdown >= 0);
    reportProgramError(QStringLiteral("Resample: no kept slice to copy a new slice's curves from. They are copied from the first slice."));
    return 0;
}

/// Adds the slice of source image @p sourceFile to @p blankedSlices (by file name, once)
static void noteBlankedSlice(QStringList *blankedSlices, const QString &sourceFile)
{
    const QString name = QFileInfo(sourceFile).fileName();
    if (!blankedSlices->contains(name))
    {
        blankedSlices->append(name);
    }
}

/**
 *
 * Tells the user which slices resampling gave blank @p what because a file
 * of theirs could not be read (the user went on without it), then empties
 * @p blankedSlices. Nothing if there are none.
 *
 **/
static void reportBlankedSlices(QStringList &blankedSlices, const QString &what)
{
    if (blankedSlices.isEmpty())
    {
        return;
    }
    const int shown = 10; /// Slices named in the message
    QString message = QStringLiteral("These slices could not be read, so resampling gave them blank %1 at the new size:\n").arg(what);
    message += QStringList(blankedSlices.mid(0, shown)).join(QLatin1Char('\n'));
    if (blankedSlices.size() > shown)
    {
        message += QStringLiteral("\n... and %1 more.").arg(blankedSlices.size() - shown);
    }
    blankedSlices.clear();
    Message(message);
}

void ResampleDialog::on_buttonBox_accepted()
{
    // Reads, renames and rewrites working files directly: queued writes first
    requireProject()->sliceWriter().flush();
    QStringList blankedSlices; /// Slices given blank files because one of theirs could not be read
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    QByteArray &lockBuffer = requireProject()->locks();
    QByteArray &maskBuffer = requireProject()->masks();
    if (requireProject()->slices().zsparsity != SpinBoxZ->value())
    {
        for (const Curve *curve : requireProject()->curves())
        {
            if (curve->AutomaticallyInterpolated)
            {
                Message(
                    "Stop automatic curve interpolation before "
                    "changing Z resampling");
                return;
            }
        }
    }

    guiState().setTimersPaused(true);
    const int segmentCount = requireProject()->segmentCount();
    const int curveCount = requireProject()->curveCount();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    // Local copy: changed part-way through when the binning changes, then
    // stored back in one step; the loops below read only this copy.
    ProjectGeometry geometry = requireProject()->geometry();
    QString mess;
    bool restartflag = false;
    //sort out zsparsity
    if (requireProject()->slices().zsparsity != SpinBoxZ->value())
    {
        saveChangedSliceData(requireProject()->currentFile());
        int oldzsparsity = requireProject()->slices().zsparsity;
        const int newZsparsity = SpinBoxZ->value();
        requireProject()->updateSlices([newZsparsity](ProjectSlices &slices)
        {
            slices.zsparsity = newZsparsity;
        });
        requireProject()->setCurrentFile((requireProject()->currentFile() * oldzsparsity) / requireProject()->slices().zsparsity);
        restartflag = true;

        QStringList NewFiles;
        if (requireProject()->slices().zsparsity == 1) NewFiles = requireProject()->slices().fullFiles;
        else if (requireProject()->slices().zsparsity > 1)
        {
            NewFiles.clear();
            for (int i = 0; i < requireProject()->slices().fullFiles.count(); i += requireProject()->slices().zsparsity)
            {
                NewFiles.append(requireProject()->slices().fullFiles[i]);
            }
            requireProject()->updateSlices([](ProjectSlices &slices)
            {
                slices.fileCount = slices.files.count();
            });
        }

        progressBar->setMaximum(NewFiles.count());
        //Blank masks and locks - this is so generation works properly
        for (int i = 0; i < geometry.fheight * geometry.fwidth; i++)
            maskBuffer[i] = 0;
        for (int i = 0; i < geometry.fheight * geometry.fwidth * 2; i++)
            lockBuffer[i] = 0;

        for (int i = 0; i < NewFiles.count(); i++)
        {
//          qDebug()<<"Start loop"<<i;
            progressBar->setValue(i);
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

//          qDebug()<<Files.indexOf(NewFiles[i]);
            if (requireProject()->slices().files.indexOf(NewFiles[i]) == -1)
            {
//              qDebug()<<"In";
                int c = ClosestTo(NewFiles[i]); //c is index of correct file in FullFiles

//              qDebug()<<"Checking file"<<i<<CheckBoxInterpolateCurves->isChecked();
                if (CheckBoxInterpolateCurves->isChecked())
                {

                    //OK, curves first. ONly task here is interpolation
                    for (int cu = 0; cu < curveCount; cu++)
                    {
                        curves[cu]->SplinePoints[i]->X = curves[cu]->SplinePoints[c]->X;
                        curves[cu]->SplinePoints[i]->Y = curves[cu]->SplinePoints[c]->Y;
                        curves[cu]->SplinePoints[i]->Count = curves[cu]->SplinePoints[c]->Count;
                    }
                }
//              qDebug()<<"Done curves";
                //This NewFile is NOT currently in use
                if (CheckBoxInterpolate->isChecked())
                    //can do nothing otherwise - keep existing, or if no existing a blank will be created
                {
                    //Need  to copy both locks, masks and curves from the closest entry in Files

                    //work out lock name of FROM file
                    QString Fname = requireProject()->slices().fullFiles.at(c);
                    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
                    int lastdot = Fname.lastIndexOf(".");
                    QString sfname = Fname.left(lastsep);
                    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
                    QString temp;
                    temp.append("/" + requireProject()->settingsFileName() + "/l_");
                    temp.append(actfn);
                    temp.append(".bmp");
                    sfname.append(temp);

                    QFile file(sfname);
                    if (file.exists() && file.size() > 0)
                    {
                        //There is a file to copy, so work out TO name
                        QString Fname2 = NewFiles[i];
                        int lastsep2 = qMax(Fname2.lastIndexOf("\\"), Fname2.lastIndexOf("/")); //this is last separator in path
                        int lastdot2 = Fname2.lastIndexOf(".");
                        QString sfname2 = Fname2.left(lastsep);
                        QString actfn2 = Fname2.mid(lastsep2 + 1, lastdot2 - lastsep2 - 1);
                        QString temp2;
                        temp2.append("/" + requireProject()->settingsFileName() + "/l_");
                        temp2.append(actfn2);
                        temp2.append(".bmp");
                        sfname2.append(temp2);

                        QFile file2(sfname2);
                        file2.remove(); //kill any existing lock file

                        file.copy(sfname2); //copy
                    }

                    //now repeat for masks
                    Fname = requireProject()->slices().fullFiles.at(c);
                    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
                    lastdot = Fname.lastIndexOf(".");
                    sfname = Fname.left(lastsep);
                    actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
                    temp = "";
                    temp.append("/" + requireProject()->settingsFileName() + "/m_");
                    temp.append(actfn);
                    temp.append(".bmp");
                    sfname.append(temp);

                    QFile file3(sfname);
                    if (file3.exists() && file3.size() > 0)
                    {
                        //There is a file to copy, so work out TO name - can redeclare as in an IF
                        QString Fname2 = NewFiles[i];
                        int lastsep2 = qMax(Fname.lastIndexOf("\\"), Fname2.lastIndexOf("/")); //this is last separator in path
                        int lastdot2 = Fname2.lastIndexOf(".");
                        QString sfname2 = Fname2.left(lastsep);
                        QString actfn2 = Fname2.mid(lastsep2 + 1, lastdot2 - lastsep2 - 1);
                        QString temp2;
                        temp2.append("/" + requireProject()->settingsFileName() + "/m_");
                        temp2.append(actfn2);
                        temp2.append(".bmp");
                        sfname2.append(temp2);

                        QFile file2(sfname2);
                        file2.remove(); //kill any existing mask file

                        file3.copy(sfname2);    //copy
                    }
                }
                for (int seg = 0; seg < segmentCount; seg++)
                {
//                  qDebug()<<"Making seg file";
                    int lastsep, lastdot;
                    QString Fname = NewFiles.at(i);
                    lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path
                    lastdot = Fname.lastIndexOf(".");
                    QString sfname = Fname.left(lastsep);
                    QString actfn = Fname.mid(lastsep + 1, lastdot - lastsep - 1);
                    QString temp = "/" + requireProject()->settingsFileName() + "/" + "s";
                    QString t2 = QString::asprintf("%d_", seg + 1);
                    temp.append(t2);
                    temp.append(actfn);
                    sfname.append(temp);
                    if (QFile(sfname + ".bmp").exists()) sfname += ".bmp";
                    else if (QFile(sfname + ".png").exists()) sfname += ".png";
                    //Load it from disk

                    //Now we get bodgy!
                    QFile f(sfname);
                    if (!(f.exists()))
                    {
                        // bodging - make backups of the current grey array pointer, files list
//                      qDebug()<<"File"<<sfname;
                        QStringList OldFiles = requireProject()->slices().files;
                        requireProject()->updateSlices([&NewFiles](ProjectSlices &slices)
                        {
                            slices.files = NewFiles;
                        });
                        QImage *backup = greyArrays[seg];
                        //create a new grey array...
                        greyArrays[seg] = new QImage(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);
                        QVector <QRgb> clut(256);
                        for (int ic = 0; ic < 256; ic++)
                            clut[ic] = qRgb(ic, ic, ic);
                        greyArrays[seg]->setColorTable(clut);
                        const bool OldRangeSelectedOnly = requireProject()->generationSettings().rangeSelectedOnly;
                        requireProject()->updateGenerationSettings([](ProjectGenerationSettings &generation)
                        {
                            generation.rangeSelectedOnly = true;
                        });

//                      qDebug()<<"About to load";
                        if (!loadSourceImageFile(requireProject()->slices().files[i]))
                        {
                            // Unreadable (the user went on without it): blank, never generated from the black stand-in
                            greyArrays[seg]->fill(0);
                            noteBlankedSlice(&blankedSlices, NewFiles[i]);
                        }
                        else if (g_mainWindow->generationPanel->method() == GenerationMethod::Linear) MakeLinearGreyScale(seg, i, true);
                        // Tab 1 was the old Polynomial tab and is now Machine Learning,
                        // which resampling cannot run. Only segments from older projects
                        // with a fitted polynomial keep the legacy behaviour; others are
                        // left empty rather than given a meaningless polynomial result.
                        else if (g_mainWindow->generationPanel->method() == GenerationMethod::MachineLearning)
                        {
                            if (HasLegacyPolynomial(segments[seg])) MakePolyGreyScale(seg, i, true);
                            else greyArrays[seg]->fill(0);
                        }
                        else if (g_mainWindow->generationPanel->method() == GenerationMethod::Range) MakeRangeGreyScale(seg, i, true);

                        writeSegmentFileDirect(requireProject()->slices().fullFiles.indexOf(NewFiles[i]), seg, *greyArrays[seg]);
//                      qDebug()<<"Saved";

                        //debodge!
                        delete greyArrays[seg];
                        greyArrays[seg] = backup;
                        requireProject()->updateSlices([&OldFiles](ProjectSlices &slices)
                        {
                            slices.files = OldFiles;
                        });
                        requireProject()->updateGenerationSettings([OldRangeSelectedOnly](ProjectGenerationSettings &generation)
                        {
                            generation.rangeSelectedOnly = OldRangeSelectedOnly;
                        });
//                      qDebug()<<"Debodged";
                    }
                }
            }
        }
        reportBlankedSlices(blankedSlices, QStringLiteral("segments"));
        //The slice indices have changed, so the old output range no longer means anything: output the whole new stack
        const int lastOutputFile = static_cast<int>(NewFiles.count()) - 1;
        requireProject()->updateOutputSettings([lastOutputFile](ProjectOutputSettings &output)
        {
            output.firstOutputFile = 0;
            output.lastOutputFile = lastOutputFile;
        });
        WriteSettings();
        ResetFilesDirty();
    }

    if (geometry.colMonoScale != spinBox->value())
    {

        if (spinBox->value() < geometry.colMonoScale) mess = "This will increase reconstruction resolution, but reduce performance and increase disk-space usage. Are you sure?";
        if (spinBox->value() > geometry.colMonoScale) mess =
                "This will decrease reconstruction resolution, but increase performance and decrease disk-space usage.\nResolution from downsampling is NOT recoverable by later upsampling. Are you sure you want to continue?";

        if (QMessageBox::question(this, "Resample files", mess, QMessageBox::Yes | QMessageBox::Cancel)
                == QMessageBox::Yes)
        {
            int OldColMonoScale = geometry.colMonoScale;
            int oldfwidth = geometry.fwidth;
            int oldfwidth4 = geometry.fwidth4;
            int oldfheight = geometry.fheight;
            geometry.colMonoScale = spinBox->value();
            geometry.fheight = geometry.cheight / geometry.colMonoScale;
            geometry.fwidth = geometry.cwidth / geometry.colMonoScale;
            geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
            requireProject()->setGeometry(geometry);
            uchar *data1, *data2;


            //Right, let's get on with it
            //Plan:
            //1. Save all data
            saveChangedSliceData(requireProject()->currentFile());

            //2. Go through each lock, mask and greyscale file, load, resample, write back (in accordance with current compression settings)
            //Will first upsample to 1:1, then downsample if necessary again
            progressBar->setMaximum(requireProject()->slices().files.count());

            for (int i = 0; i < requireProject()->slices().fullFiles.count(); i++)
            {
                progressBar->setValue(i);
                qApp->processEvents(QEventLoop::ExcludeUserInputEvents);


                //First up -Locks
                QByteArray locks;
                QByteArray biglocks(geometry.cwidth * geometry.cheight * 2, 0);
                QByteArray newlocks(geometry.fwidth * geometry.fheight * 2, 0);

                const WorkingFileRead locksRead = readLocksFileDirect(i, oldfwidth * oldfheight * 2, &locks);
                if (locksRead == WorkingFileRead::Unreadable)
                {
                    writeLocksFileDirect(i, newlocks); // blank at the new size: the old-size file no longer fits
                    noteBlankedSlice(&blankedSlices, requireProject()->slices().fullFiles.at(i));
                }
                if (locksRead == WorkingFileRead::Read)
                {
                    //set up biglocks
                    if (OldColMonoScale == 1) biglocks = locks;
                    else
                    {
                        //upsampling needed
                        data1 = (uchar *) biglocks.data();
                        data2  = (uchar *) locks.data();
                        for (int x = 0; x < oldfwidth; x++)
                            for (int y = 0; y < oldfheight; y++)
                            {
                                for (int a = 0; a < OldColMonoScale; a++)
                                    for (int b = 0; b < OldColMonoScale; b++)
                                    {
                                        data1[2 * (x * OldColMonoScale + a + (y * OldColMonoScale + b)*geometry.cwidth)] = data2[2 * (y * oldfwidth + x)];
                                    }
                            }
                    }



                    if (geometry.colMonoScale == 1) newlocks = biglocks;
                    else
                    {
                        //downsampling needed

                        //now downsample into newlocks
                        data1 = (uchar *) biglocks.data();
                        data2  = (uchar *) newlocks.data();
                        for (int x = 0; x < geometry.fwidth; x++)
                            for (int y = 0; y < geometry.fheight; y++)
                            {
                                int count = 0;
                                for (int a = 0; a < geometry.colMonoScale; a++)
                                    for (int b = 0; b < geometry.colMonoScale; b++)
                                    {
                                        if (data1[2 * (x * geometry.colMonoScale + a + (y * geometry.colMonoScale + b) * geometry.cwidth)]) count++;
                                    }
                                if (count >= (geometry.colMonoScale * geometry.colMonoScale) / 2) data2[x * geometry.fwidth + y] = 255;
                                else data2[x * geometry.fwidth + y] = 0;
                            }
                    }


                    writeLocksFileDirect(i, newlocks);
                }
                //Now masks

                QByteArray masks;
                QByteArray bigmasks(geometry.cwidth * geometry.cheight, 0);
                QByteArray newmasks(geometry.fwidth * geometry.fheight, 0);
                const WorkingFileRead masksRead = readMasksFileDirect(i, oldfwidth * oldfheight, &masks);
                if (masksRead == WorkingFileRead::Unreadable)
                {
                    writeMasksFileDirect(i, newmasks); // blank at the new size: the old-size file no longer fits
                    noteBlankedSlice(&blankedSlices, requireProject()->slices().fullFiles.at(i));
                }
                if (masksRead == WorkingFileRead::Read)
                {
                    //set up biglocks
                    if (OldColMonoScale == 1) bigmasks = masks;
                    else
                    {
                        //upsampling needed
                        data1 = (uchar *) bigmasks.data();
                        data2  = (uchar *) masks.data();
                        for (int x = 0; x < oldfwidth; x++)
                            for (int y = 0; y < oldfheight; y++)
                            {
                                for (int a = 0; a < OldColMonoScale; a++)
                                    for (int b = 0; b < OldColMonoScale; b++)
                                    {
                                        data1[(x * OldColMonoScale + a + (y * OldColMonoScale + b)*geometry.cwidth)] = data2[(y * oldfwidth + x)];
                                    }
                            }
                    }


                    if (geometry.colMonoScale == 1) newmasks = bigmasks;
                    else
                    {
                        //downsampling needed

                        //now downsample into newlocks
                        data1 = (uchar *) bigmasks.data();
                        data2  = (uchar *) newmasks.data();
                        int mcount[255]; //nice and simple!
                        for (int x = 0; x < geometry.fwidth; x++)
                            for (int y = 0; y < geometry.fheight; y++)
                            {
                                for (int j = 0; j <= maxUsedMask; j++)
                                    mcount[j] = 0;

                                for (int a = 0; a < geometry.colMonoScale; a++)
                                    for (int b = 0; b < geometry.colMonoScale; b++)
                                    {
                                        mcount[data1[(x * geometry.colMonoScale + a + (y * geometry.colMonoScale + b)*geometry.cwidth)]]++;
                                    }

                                int best = -1;
                                int max = -1;
                                for (int j = 0; j <= maxUsedMask; j++)
                                {
                                    if (mcount[j] > max)
                                    {
                                        max = mcount[j];
                                        best = j;
                                    }
                                }
                                //best is now mask to use - the most used in this square
                                data2[(y * geometry.fwidth + x)] = best;
                            }
                    }


                    writeMasksFileDirect(i, newmasks);
                }

                //Greyscales can be resampled using QImage resize?
                //Unfortunately they can't - can't handle edge padding properly - so need to do pix-by-pix
                for (int s = 0; s < segmentCount; s++)
                {
                    QVector <QRgb> clut(256);
                    for (int ic = 0; ic < 256; ic++)
                        clut[ic] = qRgb(ic, ic, ic);

                    int bigwidth = oldfwidth * OldColMonoScale;
                    int bigwidth4;
                    if ((bigwidth % 4) == 0) bigwidth4 = bigwidth;
                    else bigwidth4 = (bigwidth / 4) * 4 + 4;
                    int bigheight = oldfheight * OldColMonoScale;


                    QImage greydataold(oldfwidth, oldfheight, QImage::Format_Indexed8);
                    if (readSegmentFileDirect(i, s, &greydataold))
                    {
                        //Resample up to full size - this should be fine
                        //Actually seems that rescale is subtly bugged, so am writing my own
                        QImage greydata(oldfwidth * OldColMonoScale, oldfheight * OldColMonoScale, QImage::Format_Indexed8);
                        greydata.setColorTable(clut);

                        data1 = (uchar *) greydataold.bits();
                        data2 = (uchar *) greydata.bits();
                        for (int x = 0; x < oldfwidth * OldColMonoScale; x++)
                            for (int y = 0; y < oldfheight * OldColMonoScale; y++)
                            {
                                data2[x + y * bigwidth4] = data1[x / OldColMonoScale + (y / OldColMonoScale) * oldfwidth4];
                            }

                        //greydata=greydata.scaled(oldfwidth*OldColMonoScale, oldfheight*OldColMonoScale);//, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);


                        //Do resample even if new scale is 1 - will add the 0's to pad on edge!
                        //set up target image
                        QImage greydata2(geometry.fwidth, geometry.fheight, QImage::Format_Indexed8);

                        //give it a clut
                        greydata2.setColorTable(clut);


                        //now do resample bearing in mind possible overflows and all my *4 problems! May get messy.
                        data1 = (uchar *) greydata.bits();
                        data2  = (uchar *) greydata2.bits();
                        for (int x = 0; x < geometry.fwidth; x++)
                            for (int y = 0; y < geometry.fheight; y++)
                            {
                                int tot = 0;

                                for (int a = 0; a < geometry.colMonoScale; a++)
                                    for (int b = 0; b < geometry.colMonoScale; b++)
                                    {
                                        if (x < bigwidth && y < bigheight) tot += (uchar)data1[(x * geometry.colMonoScale + a + (y * geometry.colMonoScale + b) * bigwidth4)];
                                    }

                                tot /= (geometry.colMonoScale * geometry.colMonoScale);

                                data2[(y * geometry.fwidth4 + x)] = (uchar) tot;
                            }
                        writeSegmentFileDirect(i, s, greydata2);
                    }
                }
            }

            //2b. Do I need to redo curves? Yes!
            double factor = static_cast<double>(OldColMonoScale) / static_cast<double>(geometry.colMonoScale);
            for (int i = 0; i < requireProject()->slices().fullFiles.count(); i++)
                for (int j = 0; j < curveCount; j++)
                {
                    PointList *p = curves[j]->SplinePoints[i];

                    for (int k = 0; k < p->Count; k++)
                    {
                        p->X[k] *= factor;
                        p->Y[k] *= factor;
                    }
                }

            //3. Write my settings to disk - will have new ColMonoScale, fwidth, fheight
            WriteSettings();

            //4. Reload the dataset - do same as recent file, which is:
            restartflag = true;
            ResetFilesDirty();
        }
    }

    if (restartflag)
    {
        close();
        ReadSettings();
        guiState().setActive(false);
        guiState().brush().Brush_Flag_Restart();
        ClearImages();
        g_mainWindow->SetUpGUIFromSettings();
        g_mainWindow->Start();
    }

    reportBlankedSlices(blankedSlices, QStringLiteral("masks or locks"));
    g_mainWindow->mlInterface()->ResetRFAndSample();
    g_mainWindow->mlInterface()->RemoveAllCacheFiles(true);
    g_mainWindow->mlInterface()->ResetCachedData();
    guiState().setTimersPaused(false);
}

void ResampleDialog::on_buttonBox_rejected()
{
    close();
}

