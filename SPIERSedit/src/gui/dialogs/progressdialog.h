/**
 * @file
 * Header: Progress Dialog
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

#ifndef PROGRESSDIALOG_H
#define PROGRESSDIALOG_H

#include <QDir>
#include <QList>
#include <QListWidget>

#include "ui_copying.h"
#include "app/workprogress.h"
#include "gui/mainwindow/mainwindow.h"
#include "processing/beamhardening.h"
#include "undo/threedstroke.h"

#include <QList>
#include <QPoint>

/**
 * @brief The ProgressDialog class
 */
class ProgressDialog : public QDialog, public Ui::Copying, public WorkProgress
{
    Q_OBJECT
public:
    ProgressDialog( QWidget *parent = nullptr, Qt::WindowFlags f = {} );
    bool Copy(QDir source, QDir dest, bool cancellable = false);
    bool CopyFiles(QDir source, QDir dest, bool cancellable);
    void ImportLegacyCurves(QDir source);
    bool MakeNewSegFiles(int snum);
    void DeleteSegments(QList <int> list);
    void GenerateLCE(QListWidget *SliceSelectorList);
    void GenerateGradient(QListWidget *SliceSelectorList);
    void GenerateLinear(QListWidget *SliceSelectorList);
    void GenerateRange(QListWidget *SliceSelectorList);
    void GenerateAllBlank();
    void MaskCopy(int fromfile, MainWindow *mw);
    void MaskCopy2(int fromfile, MainWindow *mw);
    void CurvesToMasks(MainWindow *mw);
    void CompressAllWorkingFiles(int level);
    void CompressAllSourceFiles(int level);
    bool Apply3DStroke(const QList<QPoint> &path, StrokeButton button, const ThreeDStrokeSlice *currentSliceBefore, QList<ThreeDStrokeSlice> *changes = nullptr,
                       bool keepRecords = true);
    bool copying;

    void GenerateRadial(QListWidget *SliceSelectorList, BeamHardening *bh);

    void begin(const QString &title, bool cancellable, bool visible = true) override;
    void setSteps(int steps) override;
    void setStep(int step) override;
    void keepPainted() override;
    bool stopRequested() override;
    bool stopWasRequested() const override;
    void end() override;
    bool ask(const QString &title, const QString &text, WorkQuestion buttons) override;
protected:
    void closeEvent(QCloseEvent *event) override;

public slots:
    void reject() override;

private:
    QVector <uchar> LCE_sample;
    bool m_cancellable = false;   /// The work in hand can stop part-way (the 3D brush, generation, copying, new segment files, recompression)
    bool m_escapePressed = false; /// Escape pressed or the dialog closed while cancellable work runs
private slots:
    void escape();

};

#endif // PROGRESSDIALOG_H
