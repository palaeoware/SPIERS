/**
 * @file
 * Source: Progress Dialog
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
#include "gui/mainwindow/commandstep.h"
#include "app/guistate.h"
#include "app/appsettings.h"
#include "app/globals.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "gui/dialogs/progressdialog.h"
#include "io/fileio.h"
#include "io/spe/legacysettings.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "io/output.h"
#include "processing/curves.h"
#include "gui/views/paintbrush.h"
#include "undo/threedstroke.h"
#include "gui/views/threedstrokepainter.h"
#include "undo/undo.h"

#include <QProcess>
#include <QMutexLocker>
#include <QVarLengthArray>
#include <QStringList>
#include <QFile>
#include <QSaveFile>
#include <QScopeGuard>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QCloseEvent>
#include <QtGlobal>
#include <QListWidget>
#include <QFileDialog>
#include <QShortcut>
#include <QtConcurrent/QtConcurrentRun>
#include <QMessageBox>

namespace
{

/**
 *
 * Pauses the undo, autosave and screen update timers until the returned guard
 * goes: work that lets every event through (stopRequested()) must not have
 * them save or redraw half-done state.
 *
 **/
[[nodiscard]] auto pauseTimersForWork()
{
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    return qScopeGuard([timersWerePaused]()
    {
        guiState().setTimersPaused(timersWerePaused);
    });
}

}

/**
 * @brief ProgressDialog::ProgressDialog
 * @param parent
 * @param f
 */
ProgressDialog::ProgressDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);
    copying = false;

    new QShortcut(QKeySequence(Qt::Key_Escape), this, SLOT(escape()));

}

/**
 * @brief ProgressDialog::closeEvent
 * @param event
 */
void ProgressDialog::closeEvent(QCloseEvent *event)
{
    // The close button stops cancellable work; the dialog stays until the work has stopped
    if (copying)
    {
        escape();
        event->ignore();
    }
    else
    {
        event->accept();
    }
}

/**
 *
 * Escape (the shortcut, or QDialog's own Escape handling) asks cancellable
 * work to stop; other work cannot be stopped part-way and carries on.
 * Cancellable work stops where the project stays whole: between slices or
 * files, undoing what a half-done operation started where it must.
 *
 **/
void ProgressDialog::escape()
{
    if (m_cancellable)
    {
        m_escapePressed = true;
    }
}

void ProgressDialog::reject()
{
    if (copying)
    {
        escape();
        return;
    }
    QDialog::reject();
}

/**
 *
 * Keeps the dialog painted and lets the user's Escape or close button reach
 * it, and says whether they asked to stop. Only the dialog takes input: it
 * is application modal (copying.ui), so the main window cannot be used
 * while the work runs.
 *
 **/
bool ProgressDialog::stopRequested()
{
    qApp->processEvents();
    return m_escapePressed;
}

/**
 *
 * Copies the files of @p source into @p dest and reads old SPIERS curve
 * files in @p source into the curves (CopyFiles(), then
 * ImportLegacyCurves()). With @p cancellable, Escape stops the copying
 * between files: it then returns false, reads no curves, and the caller
 * removes what it copied.
 *
 **/
bool ProgressDialog::Copy(QDir source, QDir dest, bool cancellable)
{
    if (!CopyFiles(source, dest, cancellable)) return false;
    ImportLegacyCurves(source);
    return true;
}

/**
 *
 * Copies the files of @p source into @p dest, one at a time, leaving out old
 * SPIERS curve files (named "curves..."; ImportLegacyCurves() reads them).
 * With @p cancellable, Escape stops it between files. A file that cannot be
 * copied stops it too, with a message naming it. Either way it returns false,
 * and the caller removes what it copied.
 *
 **/
bool ProgressDialog::CopyFiles(QDir source, QDir dest, bool cancellable)
{
    const QStringList FilesToCopy = source.entryList(QDir::Files);
    const QString n1 = source.canonicalPath();
    const QString n2 = dest.canonicalPath();

    show();
    this->setWindowTitle("Copying Files...");

    copying = true;
    m_cancellable = cancellable;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    bool stopped = false;
    int n = 0;
    progressBar->setMaximum(FilesToCopy.count());
    for (const QString &str : FilesToCopy)
    {
        if (str.left(6) != "curves" && !QFile::copy(n1 + "/" + str, n2 + "/" + str))
        {
            Message(QStringLiteral("Could not copy %1 (is it open in another program, or the disk full?). The copy has been stopped and removed.").arg(str));
            stopped = true;
            break;
        }
        progressBar->setValue(n++);
        if (stopRequested())
        {
            stopped = true;
            break;
        }
    }
    copying = false;
    hide();
    return !stopped;
}

/**
 *
 * Reads the old SPIERS curve files in @p source (named "curves...", one a
 * slice, in name order) into the open project's curves: a file of the wrong
 * size blanks every curve on its slice. If the files were damaged, asks
 * whether to delete the curves.
 *
 **/
void ProgressDialog::ImportLegacyCurves(QDir source)
{
    const int curveCount = requireProject()->curveCount();
    const QStringList FilesToCopy = source.entryList();
    const QString n1 = source.canonicalPath();
    int counter = 0; //for curves
    int readErrors = 0; /// Curve file reads that went past the end of the file
    for (const QString &str : FilesToCopy)
    {
        if (str.left(6) != "curves") continue;
        QFile f(n1 + "/" + str);
        if (f.size() == 408518)
        {

            if (!f.open(QIODevice::ReadOnly)) continue;
            QDataStream in(&f);    // Set up the datastream object
            in.setByteOrder(QDataStream::LittleEndian);  //Windows is LE, so will keep ALL our datafiles LE
            double dummy;
            in >> dummy; //should be -100000 - don't bother to check!
            //now read splinex (0 to 254, 0 to 99)
            //temp arrays first
            double SplineX[255][100];
            double SplineY[255][100];
            int SplineCount[255];


            for (int j = 0; j < 100; j++)
                for (int i = 0; i < 255; i++)
                {
                    in >> SplineX[i][j];
                }

            for (int j = 0; j < 100; j++)
                for (int i = 0; i < 255; i++)
                {
                    in >> SplineY[i][j];
                }

            for (int i = 0; i < 255; i++)
                SplineCount[i] = GetShort(&in, readErrors);


            //OK, now we can try filling

            for (int i = 0; i < curveCount; i++)
            {


                requireProject()->curves()[i]->SplinePoints[counter]->Count = SplineCount[i];

                for (int j = 0; j < SplineCount[i]; j++)
                {
                    requireProject()->curves()[i]->SplinePoints[counter]->X.append(SplineX[i][j]);
                    requireProject()->curves()[i]->SplinePoints[counter]->Y.append(SplineY[i][j]);
                }
            }
            counter++;

        }
        else
        {

            //Curve files the wrong size - need to just blank all the curves
            for (int i = 0; i < curveCount; i++)
            {
                if (counter < requireProject()->curves()[i]->SplinePoints.count())
                {
                    requireProject()->curves()[i]->SplinePoints[counter]->Count = 0;
                    requireProject()->curves()[i]->SplinePoints[counter]->X.clear();
                    requireProject()->curves()[i]->SplinePoints[counter]->Y.clear();
                }
            }
            counter++;
        }
    }

    if (readErrors != 0)
    {
        if (QMessageBox::question(this, "Import Curves", "Errors encountered with curve import - should I reset curves to avoid crashes?",
                                  QMessageBox::Yes | QMessageBox::No)
                == QMessageBox::Yes)
            //clear all curves
        {
            const QList<Curve *> dead = requireProject()->takeCurves();
            for (const Curve *curve : dead) curve->markSegmentSlicesChanged(requireProject().data());
            qDeleteAll(dead);
            requireProject()->setCurveCount(0);
            requireProject()->setSelectedCurve(-1);
        }
    }
}

/**
 *
 * Writes an empty working file for segment @p snum (its index; the files are
 * numbered from 1) on every slice. Returns true when every file is written.
 * Escape stops it, and a file that cannot be written ends it: the files it
 * wrote are removed again, so the caller adds no segment and leaves nothing.
 *
 **/
bool ProgressDialog::MakeNewSegFiles(int snum)
{
    // Writes working files directly: queued writes first
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    show();
    this->setWindowTitle("Creating Files...");
    copying = true;
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    progressBar->setMaximum(slices.files.count());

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
        progressBar->setValue(i);
        if (stopRequested()) break;
    }
    const bool complete = !failed && written.count() == slices.files.count();
    if (!complete)
    {
        for (const QString &file : std::as_const(written)) QFile::remove(file);
    }
    copying = false;
    hide();
    if (failed)
    {
        Message(QStringLiteral("Could not write the new segment's files; no segment was added. Check the disk has space and the folder is not read-only."));
    }
    return complete;
}

/**
 * @brief ProgressDialog::DeleteSegments
 * @param list
 */
void ProgressDialog::DeleteSegments(QList <int> list)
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
    show();
    copying = true;
    this->setWindowTitle("Deleting Segment Files...");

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
    progressBar->setMaximum(slices.fullFiles.count() + 1);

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
            progressBar->setValue(i);
            qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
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

    close();
}

/**
 * @brief ProgressDialog::GenerateLinear
 * @param SliceSelectorList
 */

//New generate for local contrast enhancement
//Base is copy of generateLinear
namespace
{
/**
 *
 * Records what Generate changes on each selected slice other than the
 * current one, for its undo step (the current slice's change is in the step's
 * pixel changes). Only inside a CommandStep, which takes the records when it
 * ends; elsewhere (machine learning, test data) nothing is recorded. Above the
 * undo memory threshold the user is asked first; no undo records nothing and
 * the step clears the history instead. Use: before(slice), generate the
 * slice, after(); finish() once the loop is done.
 *
 **/
class GenerationUndoRecorder
{
public:
    GenerationUndoRecorder(QListWidget *sliceList, const QList<int> &segments)
    {
        if (guiState().openCommandSteps() == 0 || segments.isEmpty()) return;
        const ProjectGeometry geometry = requireProject()->geometry();
        qint64 otherSlices = 0;
        for (int i = 0; i < sliceList->count(); i++) if (sliceList->item(i)->isSelected() && i != requireProject()->currentFile()) otherSlices++;
        if (otherSlices == 0) return;
        // Each slice stores its changes and its old values for the segments it writes: at most twice the grey data
        const qint64 estimate = otherSlices * segments.count() * static_cast<qint64>(geometry.fwidth4) * geometry.fheight * 2;
        // Asked once for a step, and once for a run of changes (a held arrow, a drag) that the step continues
        MainWindow::CommandSliceWork &work = g_mainWindow->commandSliceWork();
        const GuiState::LargeUndoRunAnswer run = guiState().largeUndoRunAnswer();
        bool keep = true;
        if (work.answered) keep = work.keep;
        else if (run.valid && run.label == work.label && run.revision == requireProject()->undoHistory().revision()) keep = run.keep;
        else keep = KeepLargeUndo(estimate, QStringLiteral("Generate Undo"),
                           QStringLiteral("Making this generation undoable may need up to %1 of memory (it changes %2 other slices).\n\n"
                                          "Keep undo: the generation can be undone. Older undo steps are dropped while the undo memory limit is exceeded.\n\n"
                                          "No undo: nothing is stored. The generation cannot be undone, and the undo history is cleared.")
                           .arg(QLocale().formattedDataSize(estimate)).arg(otherSlices));
        work.answered = true;
        work.keep = keep;
        if (!keep)
        {
            work.discardUndo = true;
            return;
        }
        m_recording = true;
        m_area = QRect(0, 0, geometry.fwidth, geometry.fheight);
        m_segments = segments;
    }

    /// Before @p slice is generated: loads it (generation loads it again, unchanged) and keeps what it writes
    void before(int slice)
    {
        m_current = ThreeDStrokeSlice();
        if (!m_recording || slice == requireProject()->currentFile()) return;
        LoadAllData(slice);
        m_current.slice = slice;
        m_current.area = m_area;
        m_current.segments = m_segments;
        m_current.before = ThreeDStroke::pack(m_current);
    }

    /// After the slice given to before() was generated (it is still in the editor's buffers): keeps what changed
    void after()
    {
        if (m_current.slice < 0) return;
        ThreeDStrokeChanges uncompressed;
        if (ThreeDStroke::recordChanges(&m_current, &uncompressed))
        {
            m_records.append(m_current);
            m_compressing.append(QtConcurrent::run(&ThreeDStroke::compress, uncompressed));
        }
        m_current = ThreeDStrokeSlice();
    }

    /// Hands the finished records to the open CommandStep, and notes that the current slice may have changed
    void finish()
    {
        if (guiState().openCommandSteps() == 0) return;
        for (int i = 0; i < m_records.count(); i++) //complete once compressed
        {
            const ThreeDStrokeChanges compressed = m_compressing[i].result();
            m_records[i].changes = compressed.changes;
            m_records[i].oldValues = compressed.oldValues;
        }
        MainWindow::CommandSliceWork &work = g_mainWindow->commandSliceWork();
        work.currentSliceChanged = true;
        // A step that generates twice (a range drag also sets the range boxes, which generate) keeps one record a slice
        if (!ThreeDStroke::mergeRecords(&work.otherSlices, m_records)) work.otherSlices.append(m_records);
        m_records.clear();
        m_compressing.clear();
    }

private:
    bool m_recording = false;                           /// Recording: inside a CommandStep, and undo kept
    QRect m_area;                                       /// The whole slice
    QList<int> m_segments;                              /// The segments generation writes
    ThreeDStrokeSlice m_current;                        /// The slice being generated (slice -1: none)
    QList<ThreeDStrokeSlice> m_records;                 /// Each other slice that changed
    QList<QFuture<ThreeDStrokeChanges>> m_compressing;  /// Each record's compression, on the pool threads
};
}

void ProgressDialog::GenerateLCE(QListWidget *SliceSelectorList)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = SliceSelectorList->selectedItems().count();
    GenerationUndoRecorder recorder(SliceSelectorList, {requireProject()->currentSegment()});
    if (c > 1) show(); //show progress dialog if multifile
    copying = true; //what does this do? Block GUI?
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();

    this->setWindowTitle("Perfoming Local Contrast Enhancement (LCE)...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if ((SliceSelectorList->item(i))->isSelected())
        {
            recorder.before(i);
            ApplyLCE(requireProject()->currentSegment(), i, false);
            recorder.after();
        }
        if (c > 1) progressBar->setValue(item_count++);
        if (c > 1 && stopRequested()) break;
    }
    //restore setup
    recorder.finish();
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close(); //close dialog
}

void ProgressDialog::GenerateGradient(QListWidget *SliceSelectorList)
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    int curveCount = 0;
    for (int i = 0; i < curves.count(); i++)
        if (g_mainWindow->curvesPanel->item(i)->isSelected())
            curveCount++;
    if (requireProject()->selectedCurve() == -1 || curveCount != 1)
    {
        QMessageBox::warning(nullptr, "Cannot proceed", "You must have one and only one curve selected to use gradient generation", QMessageBox::Ok);
        return;
    }

    int c = SliceSelectorList->selectedItems().count();
    GenerationUndoRecorder recorder(SliceSelectorList, {requireProject()->currentSegment()});
    if (c > 1) show(); //show progress dialog if multifile
    copying = true; //what does this do? Block GUI?
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();

    this->setWindowTitle("Applying gradient corrections ...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if ((SliceSelectorList->item(i))->isSelected())
        {
            recorder.before(i);
            ApplyGradient(requireProject()->currentSegment(), i); //once: it used to run once per activated segment, adding the gradient again each time
            recorder.after();
            item_count++;
            if (c > 1)
            {
                progressBar->setValue(item_count);
                if (stopRequested()) break;
            }
        }
    }
    //restore setup
    recorder.finish();
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close(); //close dialog
}

void ProgressDialog::GenerateRadial(QListWidget *SliceSelectorList, BeamHardening *bh)
{
    const ProjectSlices slices = requireProject()->slices();
    //qDebug()<<"Here";
    if (!bh->HasSample())
        return;

    //qDebug()<<"... and Here";
    int c = SliceSelectorList->selectedItems().count();
    GenerationUndoRecorder recorder(SliceSelectorList, {requireProject()->currentSegment()});
    if (c > 1) show(); //show progress dialog if multifile
    copying = true; //what does this do? Block GUI?
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();

    this->setWindowTitle("Perfoming radial corrections ...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        //for each file
        if ((SliceSelectorList->item(i))->isSelected())
        {
            recorder.before(i);
            ApplyRadial(requireProject()->currentSegment(), i, bh, false);
            recorder.after();
        }
        if (c > 1) progressBar->setValue(item_count++);
        if (c > 1 && stopRequested()) break;
    }
    //restore setup
    recorder.finish();
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close(); //close dialog
}

void ProgressDialog::GenerateLinear(QListWidget *SliceSelectorList)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = SliceSelectorList->selectedItems().count();
    GenerationUndoRecorder recorder(SliceSelectorList, {requireProject()->currentSegment()});
    if (c > 1) show();
    copying = true;
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    this->setWindowTitle("Generating linear segment files...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {

        if ((SliceSelectorList->item(i))->isSelected())
        {
            recorder.before(i);
            MakeLinearGreyScale(requireProject()->currentSegment(), i, false);
            recorder.after();
        }
        if (c > 1) progressBar->setValue(item_count++);
        if (c > 1 && stopRequested()) break;
    }
    recorder.finish();
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close();
}


/**
 * @brief ProgressDialog::GeneratePoly
 * @param SliceSelectorList
 *
 * Despite its name this runs the legacy polynomial generation, not machine
 * learning (ML generation is MLInterface::Generate). Nothing calls it; it is
 * kept until the polynomial code is retired. MakePolyGreyScale() does nothing
 * for segments without a polynomial from an older project.
 */
void ProgressDialog::GenerateML(QListWidget *SliceSelectorList)
{
    const ProjectSlices slices = requireProject()->slices();
    int c = SliceSelectorList->selectedItems().count();
    if (c > 1) show();
    copying = true;
    this->setWindowTitle("Generating machine learning predictions...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        if ((SliceSelectorList->item(i))->isSelected()) MakePolyGreyScale(requireProject()->currentSegment(), i, false);
        if (c > 1) progressBar->setValue(item_count++);
        if (c > 1) qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
    }
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close();
}


/**
 * @brief ProgressDialog::GenerateRange
 * @param SliceSelectorList
 */
void ProgressDialog::GenerateRange(QListWidget *SliceSelectorList)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    int c = SliceSelectorList->selectedItems().count();
    // The segments it writes: the current one, or every activated one
    QList<int> written;
    for (int j = 0; j < segmentCount; j++)
    {
        if (requireProject()->generationSettings().rangeSelectedOnly ? j == requireProject()->currentSegment() : segments[j]->Activated) written.append(j);
    }
    GenerationUndoRecorder recorder(SliceSelectorList, written);
    if (c > 1) show();
    copying = true;
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    this->setWindowTitle("Generating range segment files...");
    WriteAllData(requireProject()->currentFile());
    if (c > 1)  progressBar->setMaximum(c);
    int item_count = 0;
    for (int i = 0; i < slices.files.count(); i++)
    {
        if ((SliceSelectorList->item(i))->isSelected()) recorder.before(i);
        if (requireProject()->generationSettings().rangeSelectedOnly) if ((SliceSelectorList->item(i))->isSelected()) MakeRangeGreyScale(requireProject()->currentSegment(), i, false);
        if (!requireProject()->generationSettings().rangeSelectedOnly) if ((SliceSelectorList->item(i))->isSelected())
                for (int j = 0; j < segmentCount; j++) if (segments[j]->Activated) MakeRangeGreyScale(j, i, false);
        if ((SliceSelectorList->item(i))->isSelected()) recorder.after();

        if (c > 1) progressBar->setValue(item_count++);
        if (c > 1 && stopRequested()) break;
    }
    recorder.finish();
    LoadAllData(requireProject()->currentFile());
    copying = false;
    if (c > 1) close();
}

/**
 * @brief ProgressDialog::GenerateAllLinear
 */
void ProgressDialog::GenerateAllLinear()
{

    const ProjectSlices slices = requireProject()->slices();
    show();
    this->setWindowTitle("Creating initial segment files...");
    copying = true;
    //WriteAllData(CurrentFile);
    progressBar->setMaximum(slices.files.count());
    for (int i = 0; i < slices.files.count(); i++)
    {
        MakeLinearGreyScale(requireProject()->currentSegment(), i, false);
        progressBar->setValue(i);
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
    }

    LoadAllData(requireProject()->currentFile());
    copying = false;
    close();
}

/**
 * @brief ProgressDialog::GenerateAllBlank
 */
void ProgressDialog::GenerateAllBlank()
{

    const ProjectSlices slices = requireProject()->slices();
    show();
    this->setWindowTitle("Creating initial segment files...");
    copying = true;
    //WriteAllData(CurrentFile);
    progressBar->setMaximum(slices.files.count());
    for (int i = 0; i < slices.files.count(); i++)
    {
        MakeBlankGreyScale(requireProject()->currentSegment(), i, false);
        progressBar->setValue(i);
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
    }

    LoadAllData(requireProject()->currentFile());
    copying = false;
    close();
}

/**
 * @brief ProgressDialog::MaskCopy
 * @param fromfile
 * @param mw
 */
void ProgressDialog::MaskCopy(int fromfile, MainWindow *mw)
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const ProjectSlices slices = requireProject()->slices();
    bool IsShow = false;
    int count = 0;
    if (mw->SliceSelectorList->selectedItems().count() > 1) IsShow = true;
    const QList<int> selectedMasks = mw->masksPanel->selectedMasks();

    if (selectedMasks.isEmpty()) Message("No masks selected to copy");
    else
    {
        if (IsShow)
        {
            show();
            this->setWindowTitle("Copying Masks...");
            copying = true;
            progressBar->setMaximum(mw->SliceSelectorList->selectedItems().count());
        }
        SaveMasks(requireProject()->currentFile());
        LoadMasks(fromfile);
        QByteArray FromMasks = maskBuffer;
        int fsize = maskBuffer.size();
        for (int k = 0; k < slices.files.count(); k++)
        {
            if (mw->SliceSelectorList->item(k)->isSelected() && k != fromfile)
            {
                if (IsShow)
                {
                    progressBar->setValue(++count);
                    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
                }

                bool dflag = false;
                LoadMasks(k); //get mask info in
                for (int j : selectedMasks)
                {
                    //OK, copy stored mask data to this mask array
                    for (int n = 0; n < fsize; n++)
                        if ((int)((quint8)FromMasks[n]) == j && maskSettings[(quint8)maskBuffer[n]]->Lock == false)
                        {
                            maskBuffer[n] = (uchar)j;
                            dflag = true;
                        }
                }
                if (dflag) SaveMasks(k);
            }
        }
        if (IsShow)
        {
            copying = false;
            hide();
        }
        LoadMasks(requireProject()->currentFile());
        ShowImage(mw->graphicsView);
    }
}

/**
 * @brief ProgressDialog::MaskCopy2
 * @param fromfile
 * @param mw
 */
void ProgressDialog::MaskCopy2(int fromfile, MainWindow *mw) //this is copy from selected TO currentfile
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<int> selectedMasks = mw->masksPanel->selectedMasks();
    if (selectedMasks.isEmpty()) Message("No masks selected to copy");
    else
    {
        SaveMasks(requireProject()->currentFile());
        QByteArray ToMasks = maskBuffer; //store current masks
        int fsize = maskBuffer.size();

        LoadMasks(fromfile); //get mask info in
        for (int j : selectedMasks)
        {
            //OK, copy stored mask data to this mask array
            for (int n = 0; n < fsize; n++)
                if ((int)((quint8)maskBuffer[n]) == j && maskSettings[(quint8)ToMasks[n]]->Lock == false) ToMasks[n] = (uchar)j;
        }
        maskBuffer = ToMasks;
        SaveMasks(requireProject()->currentFile());
        ShowImage(mw->graphicsView);
    }
}

/**
 * @brief ProgressDialog::CurvesToMasks
 * @param mw
 */
void ProgressDialog::CurvesToMasks(MainWindow *mw) //create a mask from a curve
{
    PixelBuffersLocker pixelsLocker;
    QByteArray &maskBuffer = requireProject()->masks();
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    const ProjectGeometry geometry = requireProject()->geometry();
    QList <QTreeWidgetItem *> selitems = mw->curvesPanel->CurvesTreeWidget->selectedItems();
    if (selitems.count() == 0)
    {
        Message("No curves selected!");
        return;
    }
    bool IsShow = false;
    int count = 0;
    QString slicestring;
    if (mw->SliceSelectorList->selectedItems().count() > 1)
    {
        slicestring = "all selected slices";
        IsShow = true;
    }
    else slicestring = "the selected slice";
    if (QMessageBox::question(this, "Mask from Curve", "This will add all pixels in the selected curves to the mask '"
                              + maskSettings[requireProject()->selectedMask()]->Name + "' for " + slicestring + ". Are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
            == QMessageBox::Ok)
    {

        QList <bool> UseMasks;
        for (int i = 0; i <= maxUsedMask; i++) UseMasks.append(true); //include all masks

        if (IsShow)
        {
            show();
            this->setWindowTitle("Modifying Masks...");
            copying = true;
            progressBar->setMaximum(mw->SliceSelectorList->selectedItems().count());
        }

        SaveMasks(requireProject()->currentFile());
        const int selectedMask = requireProject()->selectedMask(); // read once, not per pixel
        for (int i = 0; i < slices.fileCount; i++)
            if (mw->SliceSelectorList->item(i)->isSelected())
            {
                if (IsShow)
                {
                    progressBar->setValue(++count);
                    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
                }

                //draw all the curves
                QByteArray array(geometry.fwidth * geometry.fheight, 0); //initialise

                for (int sn = 0; sn < curveCount; sn++)
                {
                    if (mw->curvesPanel->item(sn)->isSelected())
                        DrawCurveOutput(sn, i, (uchar *) array.data(), &UseMasks, false, maskBuffer);
                }

                LoadMasks(i);
                for (int j = 0; j < geometry.fheight; j++)
                    for (int k = 0; k < geometry.fwidth; k++)
                        if (array[(geometry.fheight - 1 - j) * geometry.fwidth + k]) if (maskSettings[(quint8)maskBuffer[j * geometry.fwidth + k]]->Lock == false) maskBuffer[j * geometry.fwidth + k] = selectedMask;
                SaveMasks(i);
            }
        LoadMasks(requireProject()->currentFile());
        if (IsShow)
        {
            copying = false;
            hide();
        }
        ShowImage(mw->graphicsView);
    }
}

/**
 * @brief ProgressDialog::CompressAllWorkingFiles
 * @param level
 */
void ProgressDialog::CompressAllWorkingFiles(int level)
{
    // Rewrites every working file: queued writes first
    requireProject()->sliceWriter().flush();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    const int before = appSettings().fileCompressionLevel();

    WriteAllData(requireProject()->currentFile());
    appSettings().setFileCompressionLevel(level);

    show();
    this->setWindowTitle("Recompressing Files...");
    copying = true;
    // Each slice is rewritten whole, and the loader reads either format: stopping between slices is safe
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    progressBar->setMaximum(slices.fileCount);

    for (int i = 0; i < slices.fileCount; i++)
    {
        for (int n = 0; n < segmentCount; n++) LoadGreyData(i, n);
        for (int n = 0; n < segmentCount; n++) SaveGreyData(i, n);
        LoadMasks(i);
        SaveMasks(i);
        LoadLocks(i);
        SaveLocks(i);

        progressBar->setValue(i);
        if (stopRequested()) break;
    }
    appSettings().setFileCompressionLevel(before);

    LoadAllData(requireProject()->currentFile());
    copying = false;
}

/**
 * @brief ProgressDialog::CompressAllSourceFiles
 * @param level
 */
void ProgressDialog::CompressAllSourceFiles(int level)
{
    show();
    this->setWindowTitle("Recompressing Files...");
    copying = true;
    // Each image is replaced whole, and the project names each where it is: stopping between images is safe
    m_cancellable = true;
    m_escapePressed = false;
    const auto timersPaused = pauseTimersForWork();
    progressBar->setMaximum(requireProject()->slices().fullFiles.count());
    QImage image;

    //do GS check

    bool GSflag = false;
    image.load(requireProject()->slices().fullFiles[0]);

    if (image.allGray() && image.format() != QImage::Format_Indexed8)
        if (QMessageBox::question(this, "Convert to Greyscale?",
                                  "The first image at least appears to be a greyscale image saved as colour.\nDo you want to convert all images to greyscale? This slow the conversion process, but will save space and increase performance.\nClick 'Yes' if you want to convert all images to greyscale, or 'No' to proceed as normal.\n"
                                  , QMessageBox::Yes | QMessageBox::No)
                == QMessageBox::Yes) GSflag = true;

    QVector <QRgb> clut(256);

    for (int i = 0; i < 256; i++)
        clut[i] = qRgb(i, i, i);

    const char *format = level == 0 ? "BMP" : (level == 1 ? "PNG" : "JPG");
    const int quality = level == 0 ? 0 : (level == 1 ? 50 : 100);
    int failures = 0; /// Files left as they were: unreadable, or the new file could not be written
    int done = 0;     /// Files dealt with before Escape stopped the work (all of them if it did not)
    for (int i = 0; i < requireProject()->slices().fullFiles.count(); i++)
    {
        const QString source = requireProject()->slices().fullFiles.at(i);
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
            if (GSflag)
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
            requireProject()->updateSlices([i, &sfname](ProjectSlices &slices)
            {
                slices.fullFiles[i] = sfname;
            });
        }

        done++;
        progressBar->setValue(i);
        if (stopRequested()) break;
    }

    requireProject()->updateSlices([](ProjectSlices &slices)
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
    if (GSflag && failures == 0 && done == requireProject()->slices().fullFiles.count())
    {
        requireProject()->updateGeometry([](ProjectGeometry &geometry)
        {
            geometry.greyImage = true;
        });
    }
    if (GSflag) ClearCache();
    copying = false;
    WriteSettings();
    if (failures > 0)
    {
        Message(QStringLiteral("%1 of %2 source files could not be converted (unreadable, or the new file could not be written); they were left as they were.")
                .arg(failures).arg(requireProject()->slices().fullFiles.count()));
    }
}

/**
 *
 * A 3D click: the stroke of one point at the cursor, on the current slice and
 * the slices around it.
 *
 **/
void ProgressDialog::Apply3DBrush(StrokeButton button)
{
    //ML recalc only predicts for the current slice, so would write wrong data to other slices
    if (requireProject()->currentMode() == EditMode::Recalc && g_mainWindow->generationPanel->method() == GenerationMethod::MachineLearning)
    {
        Message("The 3D recalc brush is not currently supported for ML generation - use the 2D brush.");
        return;
    }
    Apply3DStroke({QPoint(guiState().lastMouseX(), guiState().lastMouseY())}, button, nullptr);
}

/**
 *
 * With @p keepRecords false (the user chose no undo for a large stroke)
 * nothing is recorded: Escape then stops the stroke but cannot remove it.
 *
 * Applies a 3D brush stroke along @p path to every slice the brush reaches:
 * forwards from the current slice, then backwards, each slice with the
 * brush's cross-section at its distance. With @p currentSliceBefore the
 * current slice was painted during the drag (this is how it was before) and
 * is only saved here. Escape or the close button cancels the whole stroke:
 * every slice it changed is put back, the current one included, and this
 * returns false. Otherwise @p changes, if given, receives the part of each
 * other slice the stroke changed, before and after.
 *
 **/
bool ProgressDialog::Apply3DStroke(const QList<QPoint> &path, StrokeButton button, const ThreeDStrokeSlice *currentSliceBefore, QList<ThreeDStrokeSlice> *changes,
                                   bool keepRecords)
{
    PixelBuffersLocker pixelsLocker;
    const ProjectSlices slices = requireProject()->slices();
    const QRect area = ThreeDStroke::pathArea(path);
    QList<ThreeDStrokeSlice> painted; //each slice painted here, before and after
    // Compressing each record is pure data work: it runs on the pool threads while the loop goes on
    QList<QFuture<ThreeDStrokeChanges>> compressing; //one for each record in painted

    // While the loop below runs, the editor's buffers hold other slices: the
    // undo, autosave and screen update timers must not read them
    const bool timersWerePaused = guiState().timersPaused();
    guiState().setTimersPaused(true);
    // and the 3D preview's rebuild waits, rather than holding the slice cache that each save needs
    EditorWorkScope editorWork;

    // Each mode loads only the buffers its brush reads and writes; the slices
    // are saved through WriteAllData, which writes only what is dirty
    auto loadForBrush = [](int file)
    {
        const int segmentCount = requireProject()->segmentCount();
        switch (requireProject()->currentMode())
        {
        case EditMode::Brighten:
            for (int n = 0; n < segmentCount; n++) LoadGreyData(file, n);
            break;
        case EditMode::Mask:
            LoadMasks(file);
            break;
        case EditMode::Lock:
            LoadLocks(file);
            break;
        case EditMode::Segment:
        {
            // The segment brush reads and writes the masks and locks only when it applies them;
            // when it does not, the buffers keep another slice's, unchanged, and are not saved
            const ProjectBrushSettings brushSettings = requireProject()->brushSettings();
            for (int n = 0; n < segmentCount; n++) LoadGreyData(file, n);
            if (brushSettings.segmentAppliesMasks) LoadMasks(file);
            if (brushSettings.segmentAppliesLocks) LoadLocks(file);
            break;
        }
        default: //recalc reads the colour data too
            LoadAllData(file);
            break;
        }
    };
    QElapsedTimer sinceEvents; //not started: the first slice processes events, which shows the dialog

    show();
    this->setWindowTitle("Applying 3D brush...");
    copying = true;
    m_cancellable = true;
    m_escapePressed = false;
    int count = 0;
    double BaseOffset = slices.stretches[requireProject()->currentFile()];
    //the slices the loop below visits: forwards, then backwards, each up to the
    //last slice the brush reaches
    int sliceTotal = 0;
    for (int direction : {1, -1})
    {
        for (int file = direction == 1 ? requireProject()->currentFile() : requireProject()->currentFile() - 1;
                file >= 0 && file < slices.files.count(); file += direction)
        {
            if (!guiState().brush().threeDBrushReaches(qAbs(slices.stretches[file] - BaseOffset),
                                                         PaintBrush::shapeFor(requireProject()->brushSettings().square, true)))
            {
                break;
            }
            sliceTotal++;
        }
    }
    // Whether the brush paints any pixel on a slice: the loop's own test (the brush sized for the slice).
    // It leaves the brush sized for that slice, as the loop sizes it again anyway
    auto brushReaches = [&slices, BaseOffset](int file)
    {
        guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true),
                                  qAbs(slices.stretches[file] - BaseOffset));
        return guiState().brush().PixelCount > 0;
    };
    progressBar->setMaximum(qMax(1, sliceTotal));
    int wfile = requireProject()->currentFile();

    bool forwards = true;
    bool done = false;
    do
    {
        // Each slice starts unpainted: brighten adds only what a pixel has not had yet in this stroke, so a
        // record shared by all slices left every slice but the first unchanged
        requireProject()->dirtyPixels().fill(0);
        guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true),
                                  qAbs(slices.stretches[wfile] - BaseOffset));

        if (wfile != requireProject()->currentFile() || !currentSliceBefore)
        {
            ThreeDStrokeSlice record;
            if (keepRecords) record = ThreeDStroke::capture(wfile, area);
            QByteArray sliceLocks;
            ThreeDStrokePainter::prepareSlice(&LCE_sample, &sliceLocks);
            for (const QPoint &point : path)
            {
                ThreeDStrokePainter::paintPoint(point.x(), point.y(), button, &LCE_sample, &sliceLocks);
            }
            ThreeDStrokeChanges uncompressed;
            if (keepRecords && ThreeDStroke::recordChanges(&record, &uncompressed))
            {
                painted.append(record);
                compressing.append(QtConcurrent::run(&ThreeDStroke::compress, uncompressed));
            }
        }
        progressBar->setValue(count++);
        if (!sinceEvents.isValid() || sinceEvents.elapsed() >= 50) //keep the dialog painted without paying for it on every slice
        {
            stopRequested();
            sinceEvents.restart();
        }
        WriteAllData(wfile);
        if (m_escapePressed) //stop with this slice saved; the current slice is reloaded below
        {
            done = true;
            goto past;
        }
        //attempt to load next file in sequence
        if (guiState().brush().PixelCount == 0)
        {
            if (forwards)
            {
                forwards = false;    //switch direction - or stop!
                wfile = requireProject()->currentFile() - 1;
                goto past;
            }
            else
            {
                done = true;
                goto past;
            }
        }

        if (forwards) wfile++;
        else wfile--;
        if (wfile >= slices.files.count() || wfile < 0)
        {
            if (forwards)
            {
                forwards = false;
                wfile = requireProject()->currentFile() - 1;
            }
            else done = true;
        }
past:
        if (wfile < 0) //turned back from the first slice: there is nothing behind it
        {
            done = true;
        }
        // A slice the brush does not reach is not loaded (it used to be loaded, painted with
        // nothing and saved unchanged): going forwards, turn back; going back, stop
        if (done == false && !brushReaches(wfile))
        {
            if (forwards)
            {
                forwards = false;
                wfile = requireProject()->currentFile() - 1;
                if (wfile < 0 || !brushReaches(wfile)) done = true;
            }
            else
            {
                done = true;
            }
        }
        if (done == false) //should be able to load next file
            loadForBrush(wfile);
    }
    while (done == false);
    for (int i = 0; i < painted.count(); i++) //the records are complete once compressed
    {
        const ThreeDStrokeChanges compressed = compressing[i].result();
        painted[i].changes = compressed.changes;
        painted[i].oldValues = compressed.oldValues;
    }

    const bool cancelled = m_escapePressed;
    if (cancelled) //put back every slice the stroke changed
    {
        for (const ThreeDStrokeSlice &record : std::as_const(painted))
        {
            ThreeDStroke::loadSlice(record);
            ThreeDStroke::restore(record, false);
            WriteAllData(record.slice);
        }
    }
    copying = false;
    LoadAllData(requireProject()->currentFile());
    if (cancelled && currentSliceBefore && keepRecords) //and the current slice as it was before the drag
    {
        ThreeDStroke::unpack(*currentSliceBefore, currentSliceBefore->before);
        WriteAllData(requireProject()->currentFile());
    }
    guiState().brush().resize(requireProject()->brushSettings().size, PaintBrush::shapeFor(requireProject()->brushSettings().square, true), 0);
    guiState().setTimersPaused(timersWerePaused);
    if (changes && !cancelled)
    {
        for (const ThreeDStrokeSlice &record : std::as_const(painted))
        {
            if (record.slice != requireProject()->currentFile()) changes->append(record);
        }
    }
    return !cancelled;
}
