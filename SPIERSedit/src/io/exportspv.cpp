/**
 * @file
 * Source: ExportSPV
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

#include "app/logging.h"
#include "project/curve.h"
#include "io/exportspv.h"
#include "io/exportprogress.h"
#include "app/globals.h"
#include "io/fileio.h"
#include "io/slices/greyfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "processing/display.h"
#include "io/output.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "processing/curves.h"

#include <QtConcurrent/QtConcurrentMap>
#include <QProcess>
#include <QMutexLocker>
#include <QVarLengthArray>
#include <QStringList>
#include <QFile>
#include <QDir>
#include <QEventLoop>
#include <QtGlobal>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QUrl>

// ============================================================
// Construction / dialog boilerplate
// ============================================================

ExportSPV::ExportSPV(ExportProgress &progress)
    : m_progress(progress)
{
    countMessage = "";
}

// ============================================================
// Internal helpers shared by run() and runLegacy()
// ============================================================

void ExportSPV::writeSPVData(int fullOutArrayCount, QByteArray fullOutArray, QVector<double> *trigArray, int trigCount, QDataStream *out)
{
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

    (*out) << fullOutArrayCount;
    out->writeRawData(fullOutArray.constData(), fullOutArray.size());

    (*out) << trigCount;
    for (int z = 0; z < trigCount; z++)
        (*out) << (*trigArray)[z];
}

void ExportSPV::reverseStretches(QList<double> *stretches, int firstSlice, int lastSlice)
{
    int n;
    QVector<double> thicks;
    thicks.resize(lastSlice + 1);

    for (n = firstSlice + 2; n <= lastSlice; n++)
        thicks[n] = (*stretches)[n] - (*stretches)[n - 1];

    for (n = firstSlice + 2; n <= lastSlice; n++)
        (*stretches)[n] = (*stretches)[n - 1] + thicks[lastSlice - (n - 2)];
}

bool ExportSPV::doIHaveChildren(Project &project, int parent)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    for (int i = 0; i < outputObjectsCount; i++)
        if (outputObjects[i]->isGroup == false && outputObjects[i]->parent == parent && outputObjects[i]->show) return true;
        else
        {
            if (outputObjects[i]->isGroup && outputObjects[i]->parent == parent && outputObjects[i]->show) if (doIHaveChildren(project, i)) return true;
        }
    return false;
}

bool ExportSPV::amIMerged(Project &project, int n)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    if (outputObjects[n]->parent == -1) return false;
    if (outputObjects[outputObjects[n]->parent]->merge == true) return true;
    return amIMerged(project, outputObjects[n]->parent);
}

void ExportSPV::collectVisibleObjectsInListOrder(Project &project, QList<int> *tt, int parent)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    QList<bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (outputObjects[j]->listOrder < lowestval && usedflags[j] == false && outputObjects[j]->parent == parent)
            {
                lowestval = outputObjects[j]->listOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) return;
        int i = lowestindex;
        usedflags[i] = true;

        if (outputObjects[i]->show)
        {
            if (outputObjects[i]->isGroup)
            {
                if (outputObjects[i]->merge) tt->append(i);
                else collectVisibleObjectsInListOrder(project, tt, i);
            }
            else
                tt->append(i);
        }
    }
}

QByteArray ExportSPV::expandGrid(QByteArray *grid, int awidth, int aheight)
{
    QByteArray newGrid(grid->size(), '\0');

    int gxsize = (awidth / GRID_SCALE) + 1;
    int gysize = (aheight / GRID_SCALE) + 1;

    int gridPos = 0;
    for (int j = 0; j < gysize; j++)
        for (int i = 0; i < gxsize; i++)
        {
            if (grid->at(gridPos))
            {
                newGrid[gridPos] = 255u;
                if (i > 0)
                {
                    newGrid[gridPos - 1] = 255u;
                    if (j > 0) newGrid[gridPos - 1 - gxsize] = 255u;
                    if (j < (gysize - 1)) newGrid[gridPos - 1 + gxsize] = 255u;
                }
                if (i < (gxsize - 1))
                {
                    newGrid[gridPos + 1] = 255u;
                    if (j > 0) newGrid[gridPos + 1 - gxsize] = 255u;
                    if (j < (gysize - 1)) newGrid[gridPos + 1 + gxsize] = 255u;
                }
                if (j > 0) newGrid[gridPos - gxsize] = 255u;
                if (j < (gysize - 1)) newGrid[gridPos + gxsize] = 255u;
            }
            gridPos++;
        }
    return newGrid;
}

// ============================================================
// Legacy path helpers (used by RunLegacy / MeasureVols)
// ============================================================

void ExportSPV::makeMergeObject(Project &project, int *fullOutArrayCount, QByteArray *fullOutArray, QVector<double> *trigArray, int *trigCount, int parent, long long int asize, int filesused,
                                int awidth,
                                int aheight, QDataStream *out, QList<double> *stretches)
{
    const ProjectOutputSettings output = project.outputSettings();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    QList<bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (outputObjects[j]->listOrder < lowestval && usedflags[j] == false && outputObjects[j]->parent == parent)
            {
                lowestval = outputObjects[j]->listOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) return;
        int i = lowestindex;
        usedflags[i] = true;

        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

        if (outputObjects[i]->show)
        {
            if (outputObjects[i]->isGroup)
            {
                if (doIHaveChildren(project, i))
                {
                    makeMergeObject(project, fullOutArrayCount, fullOutArray, trigArray, trigCount, i,
                                    asize, filesused, awidth, aheight, out, stretches);
                }
            }
            else
            {
                populateOutputArray(project, fullOutArrayCount, fullOutArray, &count, output.firstOutputFile, output.lastOutputFile, i, awidth, aheight, &m_progress);
                if (out != nullptr) populateTriangleList(project, i, output.firstOutputFile, output.lastOutputFile, stretches, outputObjects[i]->resample, trigArray, trigCount);
            }
        }
    }
}

void ExportSPV::makeMergeObject2(Project &project, int parent, OutputObject *target)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    QList<bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (outputObjects[j]->listOrder < lowestval && usedflags[j] == false && outputObjects[j]->parent == parent)
            {
                lowestval = outputObjects[j]->listOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) return;
        int i = lowestindex;
        usedflags[i] = true;

        if (outputObjects[i]->show)
        {
            if (outputObjects[i]->isGroup)
            {
                if (doIHaveChildren(project, i)) makeMergeObject2(project, i, target);
            }
            else
                target->mergeObjects.append(outputObjects[i]);
        }
    }
}

void ExportSPV::doOutputRecursive(Project &project, QList<int> *translationtable, int *nexttransentry, QList<int> *translationtable2, int *nexttransentry2, int parent, long long int asize,
                                  int filesused,
                                  int awidth, int aheight, QDataStream *out, QList<double> *stretches)
{
    const ProjectOutputSettings output = project.outputSettings();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    QList<bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (outputObjects[j]->listOrder < lowestval && usedflags[j] == false && outputObjects[j]->parent == parent)
            {
                lowestval = outputObjects[j]->listOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) return;
        int i = lowestindex;
        usedflags[i] = true;

        m_progress.setValue((*nexttransentry) + 1);
        if (out != nullptr) //an export (not Measure volumes): let Escape and the close button reach the dialog, which is application modal
        {
            if (m_progress.stopRequested()) return;
        }
        else
        {
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
        }

        if (outputObjects[i]->show)
        {
            if (outputObjects[i]->isGroup)
            {
                if (outputObjects[i]->merge)
                {
                    if (doIHaveChildren(project, i))
                    {
                        asize = static_cast<long long int>(filesused) * static_cast<long long int>(awidth) * static_cast<long long int>(aheight);
                        QByteArray fullOutArray;
                        int fullOutArrayCount = 0;
                        QVector<double> trigArray;
                        int trigCount = 0;

                        if (out == nullptr) count = 0;
                        else count = -1;
                        makeMergeObject(project, &fullOutArrayCount, &fullOutArray, &trigArray, &trigCount, i, asize, filesused, awidth, aheight, out, stretches);

                        (*translationtable)[(*nexttransentry)] = i;
                        (*translationtable2)[(*nexttransentry)++] = (*nexttransentry2)++;

                        if (out == nullptr)
                        {
                            QTextStream t(&countMessage);
                            if (countMessage.length() == 0) t << "Total voxels in volume: " << asize << "\n";
                            t << outputObjects[i]->name << ": " << count << " voxels (" << (static_cast<double>((static_cast<long long int>(count) * static_cast<long long int>(100000)) / asize)) / 1000 << "%)\n";
                        }
                        else
                        {
                            writeSPVData(fullOutArrayCount, fullOutArray, &trigArray, trigCount, out);
                        }
                    }
                }
                else
                {
                    if (doIHaveChildren(project, i))
                    {
                        (*translationtable)[(*nexttransentry)++] = i;
                        doOutputRecursive(project, translationtable, nexttransentry, translationtable2, nexttransentry2, i,
                                          asize, filesused, awidth, aheight, out, stretches);
                    }
                }
            }
            else
            {
                asize = static_cast<long long int>(filesused) * static_cast<long long int>(awidth) * static_cast<long long int>(aheight);
                QByteArray fullOutArray;
                int fullOutArrayCount = 0;
                if (out == nullptr) count = 0;
                else count = -1;

                populateOutputArray(project, &fullOutArrayCount, &fullOutArray, &count, output.firstOutputFile, output.lastOutputFile, i, awidth, aheight, &m_progress);

                QVector<double> trigArray;
                int trigCount = 0;
                if (out != nullptr)
                    populateTriangleList(project, i, output.firstOutputFile, output.lastOutputFile, stretches, outputObjects[i]->resample, &trigArray, &trigCount);

                if (out == nullptr)
                {
                    QTextStream t(&countMessage);
                    if (countMessage.length() == 0) t << "Total voxels in volume: " << asize << "\n";
                    t << outputObjects[i]->name << ": " << count << " voxels (" << (static_cast<double>((static_cast<long long int>(count) * static_cast<long long int>(100000)) / asize)) / 1000 << "%)\n";
                }
                else
                {
                    writeSPVData(fullOutArrayCount, fullOutArray, &trigArray, trigCount, out);
                }

                (*translationtable)[(*nexttransentry)] = i;
                (*translationtable2)[(*nexttransentry)++] = (*nexttransentry2)++;
            }
        }
    }
}

void ExportSPV::getOutputList(Project &project, QList<OutputObject *> *outlist, QList<int> *translationtable, int *nexttransentry, QList<int> *translationtable2, int *nexttransentry2, int parent)
{
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    QList<bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (outputObjects[j]->listOrder < lowestval && usedflags[j] == false && outputObjects[j]->parent == parent)
            {
                lowestval = outputObjects[j]->listOrder;
                lowestindex = j;
            }
        }
        if (lowestindex == -1) return;
        int i = lowestindex;
        usedflags[i] = true;

        if (outputObjects[i]->show)
        {
            if (outputObjects[i]->isGroup)
            {
                if (outputObjects[i]->merge)
                {
                    if (doIHaveChildren(project, i))
                    {
                        (*translationtable)[(*nexttransentry)] = i;
                        (*translationtable2)[(*nexttransentry)++] = (*nexttransentry2)++;
                        outlist->append(outputObjects[i]);

                        outputObjects[i]->mergeObjects.clear();
                        makeMergeObject2(project, i, outputObjects[i]);
                    }
                }
                else
                {
                    if (doIHaveChildren(project, i))
                    {
                        (*translationtable)[(*nexttransentry)++] = i;
                        getOutputList(project, outlist, translationtable, nexttransentry, translationtable2, nexttransentry2, i);
                    }
                }
            }
            else
            {
                (*translationtable)[(*nexttransentry)] = i;
                (*translationtable2)[(*nexttransentry)++] = (*nexttransentry2)++;
                outlist->append(outputObjects[i]);
            }
        }
    }
}

// ============================================================
// MeasureVols
// ============================================================

void ExportSPV::measureVols(Project &project)
{
    const ProjectOutputSettings output = project.outputSettings();
    // Reads the whole stack: queued writes first
    project.sliceWriter().flush();
    const int outputObjectsCount = project.outputObjectsCount();
    const ProjectGeometry geometry = project.geometry();
    int n;
    long long int asize = 0;
    int flen, pos;
    Q_UNUSED(flen);
    Q_UNUSED(pos);
    int awidth, aheight;

    QList<int> translationtable1;
    collectVisibleObjectsInListOrder(project, &translationtable1, -1);

    int actualOutputObjectCount = translationtable1.count();
    if (actualOutputObjectCount == 0)
    {
        showMessageBox("Nothing to Count!");
        return;
    }

    int filesused = output.lastOutputFile - output.firstOutputFile + 1;
    pos = 0;
    flen = geometry.fwidth * geometry.fheight - 1;

    aheight = (geometry.fheight - geometry.fheight % output.xyDownsample) / output.xyDownsample;
    awidth = (geometry.fwidth - geometry.fwidth % output.xyDownsample) / output.xyDownsample;
    filesused = (filesused - filesused % output.zDownsample) / output.zDownsample;

    m_progress.begin("Counting voxels in volume...");

    saveChangedSliceData(project, project.currentFile());
    writeProjectFile(project);
    m_progress.setMaximum(actualOutputObjectCount);

    QList<int> translationtable;
    for (int i = 0; i < outputObjectsCount; i++) translationtable.append(0);
    int nexttransentry = 0, nexttransentry2 = 0;
    QList<int> translationtable2;
    for (int i = 0; i < outputObjectsCount; i++) translationtable2.append(0);

    QList<double> stretches;
    for (n = 0; n <= filesused + 1; n++) stretches.append(n);

    doOutputRecursive(project, &translationtable, &nexttransentry, &translationtable2, &nexttransentry2, -1, asize, filesused, awidth, aheight, static_cast<QDataStream *>(nullptr), &stretches);

    loadSliceData(project, project.currentFile());
    m_progress.end();
    showMessageBox(countMessage);
}

// ============================================================
// RunLegacy  (original ExportSPV — kept for comparison)
// ============================================================

void ExportSPV::runLegacy(Project &project, int flag)
{
    const ProjectOutputSettings output = project.outputSettings();
    // Reads the whole stack: queued writes first
    project.sliceWriter().flush();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const int outputObjectsCount = project.outputObjectsCount();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    int n;
    long long int asize = 0;
    QString outputfile;
    QByteArray compressedbuffer;
    QList<double> stretches, stretches2;
    int flen, pos;
    Q_UNUSED(flen);
    int awidth, aheight;

    m_progress.fixTextWidth(60);

    QList<int> translationtable1;
    collectVisibleObjectsInListOrder(project, &translationtable1, -1);
    int actualOutputObjectCount = translationtable1.count();
    if (actualOutputObjectCount == 0)
    {
        showMessageBox("Nothing to Export!");
        return;
    }

    int filesused = output.lastOutputFile - output.firstOutputFile + 1;

    stretches.append(0);
    if (output.firstOutputFile == 0) stretches.append(0);
    else stretches.append(slices.stretches[output.firstOutputFile - 1]);
    for (n = output.firstOutputFile; n <= output.lastOutputFile; n++) stretches.append(slices.stretches[n]);

    if (output.mirroring) reverseStretches(&stretches, 0, filesused + 1);

    if (flag < 2)
    {
        outputfile = m_progress.askOutputFile();
    }
    else
    {
        int lastsep, lastdot;
        QString fname = slices.files.at(0);
        lastsep = qMax(fname.lastIndexOf("\\"), fname.lastIndexOf("/"));
        lastdot = fname.lastIndexOf(".");
        QString sfname = fname.left(lastsep);
        QString actfn = fname.mid(lastsep + 1, lastdot - lastsep - 1);
        outputfile = sfname + "/" + project.settingsFileName() + "/temp.spv";
    }
    if (outputfile == "") return;
    QFile file(outputfile);

    pos = 0;
    flen = geometry.fwidth * geometry.fheight - 1;

    aheight = (geometry.fheight - geometry.fheight % output.xyDownsample) / output.xyDownsample;
    awidth = (geometry.fwidth - geometry.fwidth % output.xyDownsample) / output.xyDownsample;
    filesused = (filesused - filesused % output.zDownsample) / output.zDownsample;

    if (output.zDownsample == 1) stretches2 = stretches;
    else
    {
        stretches2.append(0);
        int spos = 0;
        int zpos = 0;
        double tot = 0;
        do
        {
            tot = stretches[spos++];
            zpos++;
            if (zpos == output.zDownsample)
            {
                stretches2.append(tot);
                zpos = 0;
            };
        }
        while (spos < stretches.count());
    }

    if (!file.open(QIODevice::WriteOnly))
    {
        showMessageBox("Sorry, can't open spv file for writing");
        return;
    }
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_4_3);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<double>(-1);
    out << static_cast<int>(5);
    out << project.pixPerMM() / (static_cast<double>(output.xyDownsample * geometry.colMonoScale));
    out << project.slicePerMM();
    out << project.displaySettings().skewDown << project.displaySettings().skewLeft;
    out << awidth << aheight;
    out << filesused + 2;
    out << actualOutputObjectCount;

    QByteArray outKeys(402, 0);
    pos = 0;
    for (n = 0; n < translationtable1.count(); n++)
        if (outputObjects[translationtable1[n]]->key != OutputObject::NO_KEY) outKeys[(pos++ * 2)] = static_cast<char>(outputObjects[translationtable1[n]]->key);
        else outKeys[(pos++ * 2)] = 1;
    for (n = 0; n < 402; n++) out << static_cast<quint8>(outKeys[n]);

    QByteArray outColours(402 * 3, 0);
    for (int i = 0; i < 3; i++)
    {
        pos = 0;
        for (n = 0; n < translationtable1.count(); n++)
            outColours[(pos++ * 2 + 402 * i)] = static_cast<char>(outputObjects[translationtable1[n]]->colour[i]);
    }
    for (n = 0; n < 402 * 3; n++) out << static_cast<quint8>(outColours[n]);

    QByteArray outResamples(402, 0);
    pos = 0;
    for (n = 0; n < translationtable1.count(); n++) outResamples[(pos++ * 2)] = outputObjects[translationtable1[n]]->resample;
    for (n = 0; n < 402; n++) out << static_cast<quint8>(outResamples[n]);

    for (n = 0; n <= (filesused + 1); n++) out << stretches2[n];

    m_progress.begin("Creating SPIERSview file...");

    saveChangedSliceData(project, project.currentFile());
    writeProjectFile(project);
    m_progress.setMaximum(actualOutputObjectCount);

    QList<int> translationtable;
    for (int i = 0; i < outputObjectsCount; i++) translationtable.append(0);
    int nexttransentry = 0, nexttransentry2 = 0;
    QList<int> translationtable2;
    for (int i = 0; i < outputObjectsCount; i++) translationtable2.append(0);

    doOutputRecursive(project, &translationtable, &nexttransentry, &translationtable2, &nexttransentry2, -1,
                      asize, filesused, awidth, aheight, &out, &stretches2);
    // Escape stops the legacy export between output objects; the unfinished file is deleted
    if (m_progress.stopRequested())
    {
        file.close();
        file.remove();
        loadSliceData(project, project.currentFile());
        m_progress.end();
        return;
    }

    out << static_cast<int>(10000);
    out << nexttransentry;
    for (int i = 0; i < nexttransentry; i++) out << translationtable2[i];
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->parent == -1) out << static_cast<int>(-1);
        else out << translationtable.indexOf(outputObjects[translationtable[i]]->parent);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->isGroup && outputObjects[translationtable[i]]->merge == false) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(0);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->isGroup) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(0);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->key == OutputObject::NO_KEY) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(outputObjects[translationtable[i]]->key);
    for (int i = 0; i < nexttransentry; i++)
    {
        QString s;
        if (outputObjects[translationtable[i]]->key != OutputObject::NO_KEY)
        {
            s.append(QChar(static_cast<uchar>(outputObjects[translationtable[i]]->key)));
            s += " - ";
        }
        s += outputObjects[translationtable[i]]->name;
        out << static_cast<int>(s.size());
        out.writeRawData(s.toLatin1().constData(), s.size());
    }

    file.close();
    loadSliceData(project, project.currentFile());
    m_progress.end();

    qCDebug(lcIo) << "file:" + outputfile;

    if (flag > 0)
    {
#ifdef __APPLE__
        QString program = qApp->applicationFilePath();
        program.replace("/SPIERSedit", "/SPIERSview");
        QStringList arguments;
        arguments << outputfile;
        QProcess::startDetached(program, arguments, qApp->applicationDirPath());
#endif

#ifdef __linux__
        QString program = qApp->applicationFilePath();
        program.replace("/SPIERSedit", "/SPIERSview");
        QStringList arguments;
        arguments << outputfile;
        QProcess::startDetached(program, arguments, qApp->applicationDirPath());
#endif

#ifdef _WIN64
        QString program = "\"" + qApp->applicationDirPath() + "/SPIERSview64.exe" + "\"" + " \"" + outputfile + "\"";
        if (!QProcess::startDetached(program))
            QDesktopServices::openUrl(QUrl::fromLocalFile(outputfile));
#endif
    }
}

// ============================================================
// Run  (optimised export path)
//
// Optimisations vs the original ExportSPV_2:
//
//  1. zflag check folded into the grid-building loop — eliminates a
//     redundant full grid scan per slice per object.
//
//  2. Per-object pixel processing is parallelised with
//     QtConcurrent::blockingMap after each slice load.  The grey arrays
//     and masks are loaded sequentially (into the project's shared slice
//     buffers), then become read-only while all objects process their
//     pixels concurrently.
//     Each object writes only to its own Outputarray / temparray.
//     drawCurveOutput reads the curves (read-only during export) and
//     writes to the per-object output buffer — no shared mutable state.
//
//  3. Per-object post-processing (resample, pad, grid, compress) is also
//     parallelised across objects with QtConcurrent::blockingMap, giving
//     a proportional speedup for multi-object datasets.
// ============================================================

void ExportSPV::run(Project &project, int flag)
{
    const ProjectOutputSettings output = project.outputSettings();
    // Reads the whole stack: queued writes first
    project.sliceWriter().flush();
    PixelBuffersLocker pixelsLocker(project);
    QList<QImage *> &greyArrays = project.greyArrays();
    QByteArray &maskBuffer = project.masks();
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const QList<Curve *> curves = project.curves();
    const QList<Segment *> segments = project.segments();
    const int outputObjectsCount = project.outputObjectsCount();
    const int curveCount = project.curveCount();
    const int segmentCount = project.segmentCount();
    const ProjectSlices slices = project.slices();
    const ProjectGeometry geometry = project.geometry();
    int n;
    QString outputfile;
    QList<double> stretches, stretches2;
    int flen, pos;
    Q_UNUSED(flen);
    int awidth, aheight;

    m_progress.fixTextWidth(60);

    QList<int> translationtable1;
    collectVisibleObjectsInListOrder(project, &translationtable1, -1);

    int actualOutputObjectCount = translationtable1.count();
    if (actualOutputObjectCount == 0)
    {
        showMessageBox("Nothing to Export!");
        return;
    }

    int filesused = output.lastOutputFile - output.firstOutputFile + 1;

    stretches.append(0);
    if (output.firstOutputFile == 0) stretches.append(0);
    else stretches.append(slices.stretches[output.firstOutputFile - 1]);
    for (n = output.firstOutputFile; n <= output.lastOutputFile; n++) stretches.append(slices.stretches[n]);

    if (output.mirroring) reverseStretches(&stretches, 0, filesused + 1);

    if (flag < 2)
    {
        outputfile = m_progress.askOutputFile();
    }
    else
    {
        int lastsep, lastdot;
        QString fname = slices.files.at(0);
        lastsep = qMax(fname.lastIndexOf("\\"), fname.lastIndexOf("/"));
        lastdot = fname.lastIndexOf(".");
        QString sfname = fname.left(lastsep);
        QString actfn = fname.mid(lastsep + 1, lastdot - lastsep - 1);
        outputfile = sfname + "/" + project.settingsFileName() + "/temp.spv";
    }
    if (outputfile == "") return;
    QFile file(outputfile);

    pos = 0;
    flen = geometry.fwidth * geometry.fheight - 1;

    aheight = (geometry.fheight - geometry.fheight % output.xyDownsample) / output.xyDownsample;
    awidth = (geometry.fwidth - geometry.fwidth % output.xyDownsample) / output.xyDownsample;
    filesused = (filesused - filesused % output.zDownsample) / output.zDownsample;

    if (output.zDownsample == 1) stretches2 = stretches;
    else
    {
        stretches2.append(0);
        int spos = 0;
        int zpos = 0;
        double tot = 0;
        do
        {
            tot = stretches[spos++];
            zpos++;
            if (zpos == output.zDownsample)
            {
                stretches2.append(tot);
                zpos = 0;
            };
        }
        while (spos < stretches.count());

        while (stretches2.count() < filesused + 2)
        {
            int nc = stretches2.count();
            double diff = stretches2[nc - 1] - stretches2[nc - 2];
            stretches2.append(stretches2.last() + diff);
        }
    }

    if (!file.open(QIODevice::WriteOnly))
    {
        showMessageBox("Sorry, can't open spv file for writing");
        return;
    }
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_4_4);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<double>(-1);
    out << static_cast<int>(SPVFILEVERSION);
    out << project.pixPerMM() / (static_cast<double>(output.xyDownsample * geometry.colMonoScale));
    out << project.slicePerMM();
    out << project.displaySettings().skewDown << project.displaySettings().skewLeft;
    out << awidth << aheight;
    out << filesused + 2;
    out << actualOutputObjectCount;

    QByteArray outKeys(402, 0);
    pos = 0;
    for (n = 0; n < translationtable1.count(); n++)
        if (outputObjects[translationtable1[n]]->key != OutputObject::NO_KEY) outKeys[(pos++ * 2)] = static_cast<char>(outputObjects[translationtable1[n]]->key);
        else outKeys[(pos++ * 2)] = 1;
    for (n = 0; n < 402; n++) out << static_cast<quint8>(outKeys[n]);

    QByteArray outColours(402 * 3, 0);
    for (int i = 0; i < 3; i++)
    {
        pos = 0;
        for (n = 0; n < translationtable1.count(); n++)
            outColours[(pos++ * 2 + 402 * i)] = static_cast<uchar>(outputObjects[translationtable1[n]]->colour[i]);
    }
    for (n = 0; n < 402 * 3; n++) out << static_cast<quint8>(outColours[n]);

    QByteArray outResamples(402, 0);
    pos = 0;
    for (n = 0; n < translationtable1.count(); n++)
        outResamples[(pos++ * 2)] = outputObjects[translationtable1[n]]->resample;
    for (n = 0; n < 402; n++) out << static_cast<quint8>(outResamples[n]);

    for (n = 0; n <= (filesused + 1); n++) out << stretches2[n];

    saveChangedSliceData(project, project.currentFile());
    writeProjectFile(project);
    m_progress.begin("Creating SPIERSview file...");

    QList<int> translationtable;
    for (int i = 0; i < outputObjectsCount; i++) translationtable.append(0);
    QList<int> translationtable2;
    for (int i = 0; i < outputObjectsCount; i++) translationtable2.append(0);
    int nexttransentry = 0, nexttransentry2 = 0;

    QList<OutputObject *> outlist;
    getOutputList(project, &outlist, &translationtable, &nexttransentry, &translationtable2, &nexttransentry2, -1);

    m_progress.setMaximum(filesused);

    // Set up per-object working arrays
    foreach (OutputObject *object, outlist)
    {
        if (object->merge)
        {
            foreach (OutputObject *object2, object->mergeObjects)
            {
                object2->setUpForRender(project);
            }
        }
        object->setUpForRender(project);
        object->outputArray.resize(awidth * aheight);
    }

    const int fmax = (geometry.fwidth * geometry.fheight) - 1;

    int loopfrom, loopto, loopstep;
    if (output.mirroring)
    {
        loopto = output.firstOutputFile;
        loopfrom = loopto;
        loopstep = 0 - output.zDownsample;
        while ((loopfrom - loopstep) <= (output.lastOutputFile + loopstep + 1))
            loopfrom -= loopstep;
    }
    else
    {
        loopfrom = output.firstOutputFile;
        loopto = output.lastOutputFile;
        loopstep = output.zDownsample;
        loopto = loopto - (((loopto - loopfrom) + 1) % loopstep);
    }

    int filesDone = 0;

    for (int f = loopfrom; freached(f, loopto, loopfrom); f += loopstep)
    {
        if (m_progress.stopRequested()) break;
        m_progress.setValue(filesDone++);

        QString message;
        QTextStream ms(&message);
        ms << "File: " << f;
        m_progress.setText(message);
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

        // Check whether any z-sub-slices for this output slice are dirty
        bool dflag = false;
        for (int i = 0; i < output.zDownsample; i++) if (project.fileDirty(i + f)) dflag = true;

        if (dflag)
        {
            // Reset per-object working arrays
            foreach (OutputObject *object, outlist)
            {
                object->bigpos = 0;
                object->tpos = 0;
                if (output.xyDownsample * output.zDownsample > 1)
                    object->temparray.fill(0, (fmax + 1) * output.zDownsample);
                object->outputArray.fill(0);
            }

            // -------------------------------------------------------
            // Z sub-slice loop: load slice data sequentially, then
            // process all objects in parallel.
            // -------------------------------------------------------
            for (int i = 0; i < output.zDownsample; i++)
            {
                int usefile = f + i;
                if (usefile >= slices.fileCount) usefile = slices.fileCount - 1;

                // Sequential: writes to the project's grey arrays and masks
                for (int j = 0; j < segmentCount; j++) loadSegmentImage(project, usefile, j);
                loadMasks(project, usefile);

                // Parallel: the grey arrays, masks, segments and curves are now
                // read-only; each object writes only to its own arrays.
                QtConcurrent::blockingMap(outlist, [&](OutputObject * object)
                {
                    QList<OutputObject *> obsToUse;
                    if (object->merge) obsToUse = object->mergeObjects;
                    else obsToUse.append(object);

                    foreach (OutputObject *obj, obsToUse)
                    {
                        int bp = object->bigpos;
                        int tp = object->tpos;
                        QByteArray *outArr = &(object->outputArray);
                        QByteArray *tmpArr = &(object->temparray);
                        QList<bool> *uMasks = &(obj->useMasks);
                        QList<bool> *uSegs  = &(obj->useSegs);

                        if (output.xyDownsample * output.zDownsample == 1)
                        {
                            for (int y = geometry.fheight - 1; y >= 0; y--)
                                for (int x = 0; x < geometry.fwidth; x++)
                                {
                                    if ((*uMasks)[static_cast<quint8>(maskBuffer.at(y * geometry.fwidth + x))])
                                    {
                                        int high = 128, seg = -1;
                                        for (int s = 0; s < segmentCount; s++)
                                        {
                                            if (segments[s]->activated)
                                            {
                                                int pval = static_cast<int>(*((greyArrays[s]->constBits()) + (geometry.fheight - 1 - y) * geometry.fwidth4 + x));
                                                if (pval >= high)
                                                {
                                                    high = pval;
                                                    seg = s;
                                                }
                                            }
                                        }
                                        if (seg != -1 && (*uSegs)[seg])
                                            (*outArr)[bp] = static_cast<char>(255);
                                    }
                                    bp++;
                                }

                            for (int sn = 0; sn < curveCount; sn++)
                            {
                                if (curves[sn]->segment != 0)
                                {
                                    int segcv = curves[sn]->segment - 1;
                                    bool visible = segments[segcv]->activated && (*uSegs)[segcv];
                                    drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(outArr->data()), uMasks, !visible, maskBuffer);
                                }
                            }
                        }
                        else
                        {
                            int mi = i * (fmax + 1);
                            for (int y = geometry.fheight - 1; y >= 0; y--)
                                for (int x = 0; x < geometry.fwidth; x++)
                                {
                                    if ((*uMasks)[static_cast<quint8>(maskBuffer.at(y * geometry.fwidth + x))])
                                    {
                                        int high = 128, seg = -1;
                                        for (int s = 0; s < segmentCount; s++)
                                        {
                                            if (segments[s]->activated)
                                            {
                                                int pval = static_cast<int>(*((greyArrays[s]->constBits()) + (geometry.fheight - 1 - y) * geometry.fwidth4 + x));
                                                if (pval >= high)
                                                {
                                                    high = pval;
                                                    seg = s;
                                                }
                                            }
                                        }
                                        if (seg != -1 && (*uSegs)[seg])
                                            (*tmpArr)[tp] = static_cast<uchar>(255);
                                    }
                                    tp++;
                                }

                            for (int sn = 0; sn < curveCount; sn++)
                            {
                                if (curves[sn]->segment != 0)
                                {
                                    int segcv = curves[sn]->segment - 1;
                                    bool visible = segments[segcv]->activated && (*uSegs)[segcv];
                                    drawCurveOutput(project, sn, usefile, reinterpret_cast<uchar *>(tmpArr->data()) + mi, uMasks, !visible, maskBuffer);
                                }
                            }
                        }

                        object->bigpos = bp;
                        object->tpos   = tp;
                    }
                });

                project.setFileDirty(f + i, false);
            }

            // -------------------------------------------------------
            // Post-processing: resample, pad, grid, compress.
            // Each object is independent — run in parallel.
            // zflag check is folded into the grid loop.
            // -------------------------------------------------------
            QtConcurrent::blockingMap(outlist, [&](OutputObject * object)
            {
                QByteArray *outArr = &(object->outputArray);
                QByteArray *tmpArr = &(object->temparray);

                // Resample if needed
                if (output.xyDownsample * output.zDownsample > 1)
                {
                    for (int pn = 0; pn < awidth; pn++)
                        for (int pm = 0; pm < aheight; pm++)
                            if (resampleForLoRes(pn * output.xyDownsample, pm * output.xyDownsample, tmpArr, geometry, output))
                                (*outArr)[pm * awidth + pn] = 255u;
                }

                // Pad edges to zero so marching cubes produces closed surfaces
                int edgestart = 0;
                for (int pn = 0; pn < awidth; pn++)  (*outArr)[edgestart++] = 0;
                for (int pn = 1; pn < (aheight - 2); pn++)
                {
                    (*outArr)[edgestart] = 0;
                    edgestart += awidth;
                    (*outArr)[edgestart - 1] = 0;
                }
                for (int pn = 0; pn < awidth; pn++)  (*outArr)[edgestart++] = 0;

                // Build grid and check for empty slice in one pass
                bool zflag = true;
                const int gxsize = (awidth  / GRID_SCALE) + 1;
                const int gysize = (aheight / GRID_SCALE) + 1;
                QByteArray *gridArray = object->gridArrays[f];
                gridArray->fill(0, gxsize * gysize);

                int gridPos = 0;
                for (int gm = 0; gm < gysize; gm++)
                {
                    int ymax = gm * GRID_SCALE + GRID_SCALE;
                    if (ymax > aheight) ymax = aheight;
                    for (int gn = 0; gn < gxsize; gn++)
                    {
                        int xmax = gn * GRID_SCALE + GRID_SCALE;
                        if (xmax > awidth) xmax = awidth;
                        for (int mm = gm * GRID_SCALE; mm < ymax; mm++)
                        {
                            int pixpos = mm * awidth + gn * GRID_SCALE;
                            for (int nn = gn * GRID_SCALE; nn < xmax; nn++)
                            {
                                if ((*outArr)[pixpos++])
                                {
                                    (*gridArray)[gridPos] = 255u;
                                    zflag = false;
                                }
                            }
                        }
                        gridPos++;
                    }
                }

                // Compress non-empty slices
                if (!zflag)
                    (*(object->compressedSpvArrays[f])) = qCompress(*outArr, 9);
            });
        }
    }

    // Restore slice data for the currently displayed file
    for (int j = 0; j < segmentCount; j++) loadSegmentImage(project, project.currentFile(), j);
    loadMasks(project, project.currentFile());

    // Write all compressed data per object
    foreach (OutputObject *object, outlist)
    {
        out << filesDone;

        for (int f = loopfrom; freached(f, loopto, loopfrom); f += loopstep)
        {
            QByteArray *carray = object->compressedSpvArrays[f];
            if (carray->isEmpty())
            {
                out << static_cast<int>(-1);
            }
            else
            {
                int outsize = carray->size() - 4;
                out << outsize;
                out.writeRawData(carray->constData() + 4, outsize);

                QByteArray outputGrid = expandGrid(object->gridArrays[f], awidth, aheight);
                out.writeRawData(outputGrid.constData(), outputGrid.size());
            }
        }
        out << static_cast<int>(0); // triangle count (none in this path)
    }

    // Footer
    out << static_cast<int>(10000);
    out << nexttransentry;
    for (int i = 0; i < nexttransentry; i++)
        out << translationtable2[i];
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->parent == -1) out << static_cast<int>(-1);
        else out << translationtable.indexOf(outputObjects[translationtable[i]]->parent);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->isGroup && outputObjects[translationtable[i]]->merge == false) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(0);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->isGroup) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(0);
    for (int i = 0; i < nexttransentry; i++)
        if (outputObjects[translationtable[i]]->key == OutputObject::NO_KEY) out << static_cast<uchar>(1);
        else out << static_cast<uchar>(outputObjects[translationtable[i]]->key);
    for (int i = 0; i < nexttransentry; i++)
    {
        QString s;
        if (outputObjects[translationtable[i]]->key != OutputObject::NO_KEY)
        {
            s.append(QChar(static_cast<uchar>(outputObjects[translationtable[i]]->key)));
            s += " - ";
        }
        s += outputObjects[translationtable[i]]->name;
        out << static_cast<int>(s.size());
        out.writeRawData(s.toLatin1().constData(), s.size());
    }

    file.close();
    loadSliceData(project, project.currentFile());
    m_progress.end();

    if (m_progress.stopped())
    {
        file.remove();
        return;
    }

    if (flag > 0)
    {
#ifdef __APPLE__
        QString program = qApp->applicationFilePath();
        program.replace("/SPIERSedit", "/SPIERSview");
        QStringList arguments;
        arguments << outputfile;
        QProcess::startDetached(program, arguments, qApp->applicationDirPath());
#endif

#ifdef __linux__
        QString program = qApp->applicationFilePath();
        program.replace("/SPIERSedit", "/SPIERSview");
        QStringList arguments;
        arguments << outputfile;
        QProcess::startDetached(program, arguments, qApp->applicationDirPath());
#endif

#ifdef _WIN64
        QString program = "\"" + qApp->applicationDirPath() + "/SPIERSview64.exe" + "\"" + " \"" + outputfile + "\"";
        if (!QProcess::startDetached(program))
            QDesktopServices::openUrl(QUrl::fromLocalFile(outputfile));
#endif
    }
}
