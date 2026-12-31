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
#include "io/outputmodel.h"
#include "io/slicecomposer.h"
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
#include <QFileInfo>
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

#include <numeric>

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
// Run (the current export path)
//
// OutputModel says what the file holds, SliceComposer works out each slice of
// each object (the slices of the live link to SPIERSview too). The images of a
// slice are loaded one after another; its objects are then worked out in parallel.
// ============================================================

void ExportSPV::run(Project &project, int flag)
{
    m_progress.fixTextWidth(60);
    if (OutputModel::fromProject(project).isEmpty())
    {
        showMessageBox("Nothing to Export!");
        return;
    }
    const QString outputfile = flag < 2 ? m_progress.askOutputFile() : QFileInfo(project.slices().files.at(0)).path() + QStringLiteral("/") + project.settingsFileName() + QStringLiteral("/temp.spv");
    if (outputfile == "" || !writeTo(project, outputfile, true)) return;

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

bool ExportSPV::writeTo(Project &project, const QString &outputfile, bool savesProject)
{
    // Reads the whole stack: queued writes first
    project.sliceWriter().flush();
    PixelBuffersLocker pixelsLocker(project);
    m_progress.fixTextWidth(60);

    const OutputModel model = OutputModel::fromProject(project);
    if (model.isEmpty())
    {
        showMessageBox("Nothing to Export!");
        return false;
    }
    QFile file(outputfile);
    if (!file.open(QIODevice::WriteOnly))
    {
        showMessageBox("Sorry, can't open spv file for writing");
        return false;
    }

    saveChangedSliceData(project, project.currentFile());
    if (savesProject) writeProjectFile(project);
    m_progress.begin("Creating SPIERSview file...");
    m_progress.setMaximum(model.sliceCount());

    // Each object keeps its slices between exports; only what changed since is worked out again
    const QList<OutputObject *> outputObjects = project.outputObjects();
    const qsizetype workingSliceCount = project.slices().files.count();
    QList<OutputObject *> exported;
    for (int i = 0; i < model.objectCount(); i++)
    {
        for (OutputObject *object : outputObjects) if (object->id == model.object(i).id) exported.append(object);
    }
    for (OutputObject *object : outputObjects)
    {
        if (object->exportedSlices.count() != workingSliceCount) object->exportedSlices = QList<ComposedSlice>(workingSliceCount);
    }
    for (int i = 0; i < exported.count(); i++)
    {
        // A member of a merged group shown or hidden, for one, changes the group in every slice
        const QByteArray madeFrom = model.madeFrom(i);
        if (exported.at(i)->exportedFrom != madeFrom) exported.at(i)->exportedSlices = QList<ComposedSlice>(workingSliceCount);
        exported.at(i)->exportedFrom = madeFrom;
    }

    SliceComposer composer = model.composer();
    for (int slice = 0; slice < model.sliceCount(); slice++)
    {
        if (m_progress.stopRequested()) break;
        m_progress.setValue(slice);
        const QList<int> workingSlices = model.workingSlicesOf(slice);
        const int first = workingSlices.first();
        m_progress.setText(QStringLiteral("File: %1").arg(first));
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

        bool isChanged = false;
        for (int workingSlice : workingSlices) if (project.fileDirty(workingSlice)) isChanged = true;
        if (isChanged)
        {
            for (OutputObject *object : outputObjects) object->exportedSlices[first] = ComposedSlice(); // hidden ones too: the marks go below
        }
        QList<int> toMake;
        for (int i = 0; i < exported.count(); i++) if (!exported.at(i)->exportedSlices.at(first).isMade) toMake.append(i);
        if (!toMake.isEmpty())
        {
            for (int place = 0; place < workingSlices.count(); place++)
            {
                const int workingSlice = workingSlices.at(place);
                for (int segment = 0; segment < project.segmentCount(); segment++) loadSegmentImage(project, workingSlice, segment);
                loadMasks(project, workingSlice);
                QList<QImage> images;
                const QList<QImage *> greyArrays = project.greyArrays();
                for (int segment = 0; segment < project.segmentCount(); segment++) images.append(*greyArrays.at(segment));
                composer.setWorkingSlice(place, images, project.masks(), segmentCurvesOnSlice(project, workingSlice));
            }
            QList<ComposedSlice> made(toMake.count());
            ComposedSlice *results = made.data();
            QList<int> places(toMake.count());
            std::iota(places.begin(), places.end(), 0);
            QtConcurrent::blockingMap(places, [&](int place)
            {
                results[place] = composer.compose(model.object(toMake.at(place)).parts, COMPOSED_SLICE_COMPRESSION);
            });
            for (int place = 0; place < toMake.count(); place++) exported.at(toMake.at(place))->exportedSlices[first] = made.at(place);
        }
        for (int workingSlice : workingSlices) project.setFileDirty(workingSlice, false);
    }

    bool isWritten = true;
    if (!m_progress.stopped())
    {
        QList<QList<ComposedSlice>> slices(model.objectCount());
        for (int i = 0; i < exported.count(); i++)
        {
            for (int slice = 0; slice < model.sliceCount(); slice++) slices[i].append(exported.at(i)->exportedSlices.at(model.workingSlicesOf(slice).first()));
        }
        isWritten = model.write(file, slices) && file.flush();
    }
    file.close();

    // Back to the slice shown
    loadSliceData(project, project.currentFile());
    m_progress.end();

    if (m_progress.stopped())
    {
        file.remove();
        return false;
    }
    if (!isWritten)
    {
        file.remove();
        showMessageBox("Sorry, the spv file could not be written. The disk may be full.");
        return false;
    }
    return true;
}
