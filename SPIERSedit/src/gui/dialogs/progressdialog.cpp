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
#include "app/workprogress.h"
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

void ProgressDialog::begin(const QString &title, bool cancellable, bool visible)
{
    copying = true; // the close button and Escape cannot close the dialog while work runs
    m_cancellable = cancellable;
    m_escapePressed = false;
    setWindowTitle(title);
    if (visible)
    {
        show();
    }
}

void ProgressDialog::setSteps(int steps)
{
    progressBar->setMaximum(steps);
}

void ProgressDialog::setStep(int step)
{
    progressBar->setValue(step);
}

void ProgressDialog::keepPainted()
{
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
}

bool ProgressDialog::stopWasRequested() const
{
    return m_escapePressed;
}

void ProgressDialog::end()
{
    copying = false;
    hide();
}

/**
 *
 * Asks with this dialog as the parent, so the question stays above it while
 * it is shown (it is application modal).
 *
 **/
bool ProgressDialog::ask(const QString &title, const QString &text, WorkQuestion buttons)
{
    switch (buttons)
    {
        case WorkQuestion::YesNo:
            return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
        case WorkQuestion::OkCancel:
            return QMessageBox::question(this, title, text, QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok;
    }
    return false;
}

/**
 * @brief ProgressDialog::GenerateLinear
 * @param SliceSelectorList
 */

//New generate for local contrast enhancement
//Base is copy of generateLinear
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

    begin(QStringLiteral("Applying 3D brush..."), true);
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
    setSteps(qMax(1, sliceTotal));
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
        setStep(count++);
        if (!sinceEvents.isValid() || sinceEvents.elapsed() >= 50) //keep the dialog painted without paying for it on every slice
        {
            stopRequested();
            sinceEvents.restart();
        }
        WriteAllData(wfile);
        if (stopWasRequested()) //stop with this slice saved; the current slice is reloaded below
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

    const bool cancelled = stopWasRequested();
    if (cancelled) //put back every slice the stroke changed
    {
        for (const ThreeDStrokeSlice &record : std::as_const(painted))
        {
            ThreeDStroke::loadSlice(record);
            ThreeDStroke::restore(record, false);
            WriteAllData(record.slice);
        }
    }
    end();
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
