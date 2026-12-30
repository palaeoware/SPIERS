/**
 * @file
 * Source: Main Window: curves panel and curve actions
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
#include "app/logging.h"
#include "project/curve.h"
#include "gui/mainwindow/commandstep.h"
#include "gui/mainwindow/mainwindow.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "gui/dialogs/curveresizedialog.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "project/outputobject.h"
#include "project/segment.h"
#include "gui/dialogs/selectsegmentdialog.h"
#include "undo/undo.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QTime>

void MainWindow::cmac()
{
    const ProjectPtr project = requireProject();
    const bool crosses = actionCurveMarkersAsCrosses->isChecked();
    project->updateEditingOptions([crosses](ProjectEditingOptions &options)
    {
        options.curveMarkersAsCrosses = crosses;
    });
    showImage(graphicsView);
}

void MainWindow::lockShape()
{
    const ProjectPtr project = requireProject();
    const bool locked = actionLockCurveShape->isChecked();
    project->updateEditingOptions([locked](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = locked;
    });
}

void MainWindow::on_actionCurveMarkersAsCrosses_triggered()
{
    cmac();
}

void MainWindow::on_actionLockCurveShape_triggered(bool checked)
{
    const ProjectPtr project = requireProject();
    project->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = checked;
    });
}

void MainWindow::on_actionAddNewPoint_triggered()
{
    const ProjectPtr project = requireProject();
    addNode(*project);
    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionRemoveNodeUnderCursor_triggered()
{
    const ProjectPtr project = requireProject();
    killNode(*project, [this]()
    {
        return QMessageBox::question(this, "Remove Nodes", "Minimum of four points required - do you want to remove all curve points from this image?",
                                     QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok;
    });
    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionAutomateCurveOverSelectedSlices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    const QList<QTreeWidgetItem *> selectedCurves =
        curvesPanel->curvesTreeWidget->selectedItems();
    if (selectedCurves.size() != 1)
    {
        showMessageBox("Select a single curve to automate");
        return;
    }

    int curveIndex = -1;
    for (int i = 0; i < curves.size(); i++)
    {
        if (curvesPanel->item(i) == selectedCurves.first())
        {
            curveIndex = i;
            break;
        }
    }
    if (curveIndex < 0)
    {
        showMessageBox("Could not find the selected curve");
        return;
    }
    if (curves[curveIndex]->automaticallyInterpolated)
    {
        showMessageBox("The selected curve is already automated");
        return;
    }

    int firstSlice = -1;
    int lastSlice = -1;
    int sourceSlice = -1;
    int sourceCount = 0;
    int selectedSliceCount = 0;
    for (int slice = 0; slice < slices.files.size(); slice++)
    {
        if (!sliceSelectorList->item(slice)->isSelected())
            continue;
        selectedSliceCount++;
        if (firstSlice < 0)
            firstSlice = slice;
        lastSlice = slice;
        if (curves[curveIndex]
                ->splinePoints[slice * slices.zsparsity]
                ->count > 0)
        {
            sourceSlice = slice;
            sourceCount++;
        }
    }
    if (selectedSliceCount < 2)
    {
        showMessageBox("Select at least two slices for the automatic range");
        return;
    }
    if (sourceCount != 1)
    {
        showMessageBox(
            "The curve must contain data on precisely one "
            "selected slice");
        return;
    }

    const int sourceStoredSlice = sourceSlice * slices.zsparsity;
    for (int slice = 0;
            slice < curves[curveIndex]->splinePoints.size();
            slice++)
    {
        if (slice != sourceStoredSlice
                && curves[curveIndex]->splinePoints[slice]->count > 0)
        {
            showMessageBox(
                "The curve already contains data outside its "
                "single selected source slice");
            return;
        }
    }

    CommandStep undoStep(this, QStringLiteral("Automate curve"));
    QString errorMessage;
    if (!automateCurve(*project,
                       curveIndex,
                       firstSlice,
                       lastSlice,
                       sourceSlice,
                       &errorMessage))
    {
        showMessageBox(errorMessage);
        return;
    }
    curvesPanel->refresh();
    showImage(graphicsView);
}

void MainWindow::on_actionStopAutomaticCurveInterpolation_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<QTreeWidgetItem *> selectedItems =
        curvesPanel->curvesTreeWidget->selectedItems();
    QList<int> curveIndices;
    for (int curve = 0; curve < curves.size(); curve++)
    {
        if (selectedItems.contains(curvesPanel->item(curve))
                && curves[curve]->automaticallyInterpolated)
        {
            curveIndices.append(curve);
        }
    }
    if (curveIndices.isEmpty())
    {
        showMessageBox("No automated curves are selected");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Stop curve automation"));
    for (int curveIndex : curveIndices)
        deautomateCurve(*project, curveIndex);
    curvesPanel->refresh();
    showImage(graphicsView);
}

void MainWindow::on_actionMakeNodeUnderCursorCalculated_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    if (project->selectedCurve() < 0
            || !curves[project->selectedCurve()]->automaticallyInterpolated)
    {
        showMessageBox("Select an automated curve");
        return;
    }
    const int storedSlice = project->currentFile() * slices.zsparsity;
    const Curve *curve = curves[project->selectedCurve()];
    if (storedSlice <= curve->automaticStartSlice
            || storedSlice >= curve->automaticEndSlice)
    {
        showMessageBox(
            "Nodes on the first and last automatic slices "
            "must remain fixed");
        return;
    }
    const int node = findClosestNode(*project, guiState().lastMouseX(), guiState().lastMouseY());
    if (node < 0)
    {
        showMessageBox("There is no curve node under the cursor");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Make curve node calculated"));
    QString errorMessage;
    if (!releaseAutomatedCurveNode(*project,
                                   project->selectedCurve(),
                                   project->currentFile(),
                                   node,
                                   false,
                                   &errorMessage))
    {
        showMessageBox(errorMessage);
        return;
    }
    curvesPanel->refresh();
    showImage(graphicsView);
}

void MainWindow::on_actionMakeCurrentSliceNodesCalculated_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    if (project->selectedCurve() < 0
            || !curves[project->selectedCurve()]->automaticallyInterpolated)
    {
        showMessageBox("Select an automated curve");
        return;
    }
    const int storedSlice = project->currentFile() * slices.zsparsity;
    const Curve *curve = curves[project->selectedCurve()];
    if (storedSlice <= curve->automaticStartSlice
            || storedSlice >= curve->automaticEndSlice)
    {
        showMessageBox(
            "Nodes on the first and last automatic slices "
            "must remain fixed");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Make slice's curve nodes calculated"));
    QString errorMessage;
    if (!releaseAutomatedCurveNode(*project,
                                   project->selectedCurve(),
                                   project->currentFile(),
                                   -1,
                                   true,
                                   &errorMessage))
    {
        showMessageBox(errorMessage);
        return;
    }
    curvesPanel->refresh();
    showImage(graphicsView);
}

bool MainWindow::applyUndoCurveListChanges(const UndoEvent &event, bool after)
{
    const ProjectPtr project = requireProject();
    const QList<UndoCurveRecord> &toRemove = after ? event.curvesRemoved : event.curvesAdded;
    QList<UndoCurveRecord> toInsert = after ? event.curvesAdded : event.curvesRemoved;
    if (toRemove.isEmpty() && toInsert.isEmpty() && !event.storedOutputObjects) return false;
    const QList<UndoOutputObjectRecord> &objectsFrom = after ? event.outputObjectsBefore : event.outputObjectsAfter;
    const QList<UndoOutputObjectRecord> &objectsTo = after ? event.outputObjectsAfter : event.outputObjectsBefore;
    // The output objects go back as stored only if nothing outside the history has changed them since the step
    const bool objectsAsStored = event.storedOutputObjects && currentOutputObjectRecords(*project) == objectsFrom;
    QList<int> idsBefore;
    for (const Curve *curve : project->curves()) idsBefore.append(curve->id);

    // Make the curves to put back first: the Curve constructor reads the project, which withCurves() locks
    std::sort(toInsert.begin(), toInsert.end(), [](const UndoCurveRecord &a, const UndoCurveRecord &b)
    {
        return a.index < b.index;
    });
    QList<Curve *> inserted;
    for (const UndoCurveRecord &record : std::as_const(toInsert)) inserted.append(curveFromRecord(*project, record));
    QSet<int> removeIds;
    for (const UndoCurveRecord &record : toRemove) removeIds.insert(record.id);
    QList<Curve *> dead;
    project->withCurves([&](QList<Curve *> &curves)
    {
        for (int i = static_cast<int>(curves.count()) - 1; i >= 0; i--)
        {
            if (removeIds.contains(curves.at(i)->id)) dead.append(curves.takeAt(i));
        }
        for (int i = 0; i < inserted.count(); i++) curves.insert(qBound(0, toInsert.at(i).index, static_cast<int>(curves.count())), inserted.at(i));
    });
    // The slices of a segment-linked curve change with it, added or removed
    for (const Curve *curve : std::as_const(dead)) curve->markSegmentSlicesChanged(project.data());
    for (const Curve *curve : std::as_const(inserted)) curve->markSegmentSlicesChanged(project.data());
    qDeleteAll(dead);
    const int curveCount = static_cast<int>(project->curves().count());
    project->setCurveCount(curveCount);
    if (project->selectedCurve() >= curveCount) project->setSelectedCurve(curveCount - 1);
    project->setCurvesDirty(true);

    if (objectsAsStored)
    {
        qDeleteAll(project->takeOutputObjects());
        for (const UndoOutputObjectRecord &record : objectsTo) project->addOutputObject(outputObjectFromRecord(*project, record));
        project->setOutputObjectsCount(static_cast<int>(objectsTo.count()));
        // What is shown on every slice and in the 3D output view follows the output objects, as after the Output panel's commands
        project->resetFilesDirty();
        if (previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode) previewWidget3D->rebuildAll();
    }
    else
    {
        if (event.storedOutputObjects) qCWarning(lcUndo, "Undo: the output objects changed after this step; they are kept, following the curves' new places");
        // Output objects name curves by index: follow each curve to its new place (a curve no longer there is dropped)
        QHash<int, int> indexNow;
        const QList<Curve *> curves = project->curves();
        for (int i = 0; i < curves.count(); i++) indexNow.insert(curves.at(i)->id, i);
        for (OutputObject *object : project->outputObjects())
        {
            for (int &component : object->curveComponents)
            {
                component = component >= 0 && component < idsBefore.count() ? indexNow.value(idsBefore.at(component), -1) : -1;
            }
        }
        cleanseOutputObjects();
    }
    curvesPanel->refresh();
    outputObjectsPanel->refresh();
    return true;
}

void MainWindow::curveCopy(int fromfile)
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    QList <QTreeWidgetItem *> selitems = curvesPanel->curvesTreeWidget->selectedItems();
    if (selitems.count() == 0) showMessageBox("No curves selected to copy");
    else
    {
        QList<int> destinationSlices;
        for (int slice = 0; slice < slices.files.count(); slice++)
        {
            if (sliceSelectorList->item(slice)->isSelected()
                    && slice != fromfile)
            {
                destinationSlices.append(slice);
            }
        }

        for (Curve *curve : curves)
        {
            if (selitems.contains(curvesPanel->itemFor(curve))
                    && curve->automaticallyInterpolated)
            {
                if (destinationSlices.count() != 1)
                {
                    showMessageBox(
                        "An automatically interpolated curve can "
                        "only be copied to one slice at a time");
                    return;
                }
                const int sourceStored = fromfile * slices.zsparsity;
                const int destinationStored =
                    destinationSlices.first() * slices.zsparsity;
                if (sourceStored < curve->automaticStartSlice
                        || sourceStored > curve->automaticEndSlice
                        || destinationStored
                        < curve->automaticStartSlice
                        || destinationStored
                        > curve->automaticEndSlice)
                {
                    showMessageBox(
                        "Automatic curve copying must remain "
                        "inside the automatic slice range");
                    return;
                }
            }
        }
        CommandStep undoStep(this, QStringLiteral("Copy curves to selected slices"));
        for (int i = 0; i < selitems.count(); i++)
        {
            for (int j = 0;  j < curveCount; j++)
            {
                if (curvesPanel->item(j) == selitems[i])   //found a selected curve
                {
                    for (int k = 0; k < slices.files.count(); k++)
                        if (sliceSelectorList->item(k)->isSelected() && k != fromfile)
                        {
                            //k is slice, c is curve
                            curves[j]->splinePoints[k * slices.zsparsity]->x.clear();
                            curves[j]->splinePoints[k * slices.zsparsity]->y.clear();
                            curves[j]->splinePoints[k * slices.zsparsity]->fixed.clear();
                            for (int l = 0; l < curves[j]->splinePoints[fromfile * slices.zsparsity]->count; l++)
                            {
                                curves[j]->splinePoints[k * slices.zsparsity]->x.append(curves[j]->splinePoints[fromfile * slices.zsparsity]->x[l]);
                                curves[j]->splinePoints[k * slices.zsparsity]->y.append(curves[j]->splinePoints[fromfile * slices.zsparsity]->y[l]);
                            }
                            curves[j]->splinePoints[k * slices.zsparsity]->count = curves[j]->splinePoints[k * slices.zsparsity]->x.count();
                            if (curves[j]->automaticallyInterpolated)
                            {
                                curves[j]
                                    ->splinePoints[k * slices.zsparsity]
                                    ->fixed.fill(
                                        char(1),
                                        curves[j]
                                        ->splinePoints[k * slices.zsparsity]
                                        ->count);
                                if (!recalculateAutomatedCurve(*project, j))
                                {
                                    showMessageBox(
                                        "Could not recalculate the "
                                        "automatic curve after copying");
                                    return;
                                }
                            }
                            if (curves[j]->segment != 0) project->setFileDirty(k, true);

                        }
                }
            }
        }
        showImage(graphicsView);
    }
    project->setCurvesDirty(true);

    curvesPanel->refresh();
}

void MainWindow::on_actionCopyCurvesFromPrevious_triggered()
{
    const ProjectPtr project = requireProject();
    if (project->currentFile() == 0) showMessageBox("This is the first slice image in the dataset");
    else curveCopy(project->currentFile() - 1);
    curvesPanel->refresh();
}

void MainWindow::on_actionCopyCurvesFromNext_triggered()
{
    const ProjectPtr project = requireProject();
    const ProjectSlices slices = project->slices();
    if (project->currentFile() == slices.files.count() - 1) showMessageBox("This is the last slice image in the dataset");
    else curveCopy(project->currentFile() + 1);
    curvesPanel->refresh();
}

void MainWindow::on_actionCopyCurvesToCurrent_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    QList <QTreeWidgetItem *> selitems = curvesPanel->curvesTreeWidget->selectedItems();
    QList <QListWidgetItem *> selslices = sliceSelectorList->selectedItems();
    if (selslices.count() != 1) showMessageBox("Select a single slice to copy curves from");
    else
    {
        int sourceSlice = -1;
        for (int slice = 0; slice < slices.files.count(); slice++)
        {
            if (sliceSelectorList->item(slice)->isSelected())
            {
                sourceSlice = slice;
                break;
            }
        }

        for (Curve *curve : curves)
        {
            if (!selitems.contains(curvesPanel->itemFor(curve))
                    || !curve->automaticallyInterpolated)
            {
                continue;
            }
            const int sourceStored = sourceSlice * slices.zsparsity;
            const int destinationStored = project->currentFile() * slices.zsparsity;
            if (sourceSlice == project->currentFile())
            {
                showMessageBox("The curve source and destination are the same slice");
                return;
            }
            if (sourceStored < curve->automaticStartSlice
                    || sourceStored > curve->automaticEndSlice
                    || destinationStored < curve->automaticStartSlice
                    || destinationStored > curve->automaticEndSlice)
            {
                showMessageBox(
                    "Automatic curve copying must remain inside "
                    "the automatic slice range");
                return;
            }
        }

        CommandStep undoStep(this, QStringLiteral("Copy curves to this slice"));
        for (int i = 0; i < selitems.count(); i++)
        {
            for (int j = 0;  j < curveCount; j++)
            {
                if (curvesPanel->item(j) == selitems[i])   //found a selected curve
                {
                    for (int k = 0; k < slices.files.count(); k++)
                        if (sliceSelectorList->item(k)->isSelected() && k != project->currentFile())
                        {
                            //k is slice, c is curve
                            curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->x.clear();
                            curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->y.clear();
                            curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->fixed.clear();
                            for (int l = 0; l < curves[j]->splinePoints[k * slices.zsparsity]->count; l++)
                            {
                                curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->x.append(curves[j]->splinePoints[k * slices.zsparsity]->x[l]);
                                curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->y.append(curves[j]->splinePoints[k * slices.zsparsity]->y[l]);
                            }
                            curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->count = curves[j]->splinePoints[project->currentFile() * slices.zsparsity]->x.count();
                            if (curves[j]->automaticallyInterpolated)
                            {
                                curves[j]
                                    ->splinePoints[project->currentFile() * slices.zsparsity]
                                    ->fixed.fill(
                                        char(1),
                                        curves[j]
                                        ->splinePoints[project->currentFile() * slices.zsparsity]
                                        ->count);
                                if (!recalculateAutomatedCurve(*project, j))
                                {
                                    showMessageBox(
                                        "Could not recalculate the "
                                        "automatic curve after copying");
                                    return;
                                }
                            }
                        }
                }
            }
        }
        showImage(graphicsView);
        project->setCurvesDirty(true);
        project->setCurvesUndoDirty(true);
        project->setFileDirty(project->currentFile(), true);
        curvesPanel->refresh();
    }
}

void MainWindow::on_actionCopyFromCurrentSliceToSelected_triggered()
{
    const ProjectPtr project = requireProject();
    curveCopy(project->currentFile());
    curvesPanel->refresh();
}

void MainWindow::on_actionRemoveSelectedCurvesFromSelectedSlices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    QList <QTreeWidgetItem *> selitems = curvesPanel->curvesTreeWidget->selectedItems();
    for (Curve *curve : curves)
    {
        if (selitems.contains(curvesPanel->itemFor(curve))
                && curve->automaticallyInterpolated)
        {
            showMessageBox(
                "Slice removal is disabled for automatically "
                "interpolated curves");
            return;
        }
    }
    QList <QListWidgetItem *> selslices = sliceSelectorList->selectedItems();
    CommandStep undoStep(this, QStringLiteral("Remove curves from selected slices"));
    for (int i = 0; i < selitems.count(); i++)
    {
        for (int j = 0;  j < curveCount; j++)
        {
            if (curvesPanel->item(j) == selitems[i])   //found a selected curve
            {
                for (int k = 0; k < slices.files.count(); k++)
                    if (sliceSelectorList->item(k)->isSelected())   //and a selected slice
                    {
                        //k is slice, j is curve
                        curves[j]->splinePoints[k * slices.zsparsity]->x.clear();
                        curves[j]->splinePoints[k * slices.zsparsity]->y.clear();
                        curves[j]->splinePoints[k * slices.zsparsity]->fixed.clear();
                        curves[j]->splinePoints[k * slices.zsparsity]->count = 0;
                        if (curves[j]->segment != 0) project->setFileDirty(k, true);
                    }
            }
        }
    }
    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionResizeKeepingCurveShape_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    //this works on all selected slices
    QList <QTreeWidgetItem *> selitems = curvesPanel->curvesTreeWidget->selectedItems();
    if (selitems.count() == 0) showMessageBox ("No curves selected");
    else
    {
        for (Curve *curve : curves)
        {
            if (selitems.contains(curvesPanel->itemFor(curve))
                    && curve->automaticallyInterpolated)
            {
                showMessageBox(
                    "Curve resizing is disabled for automatically "
                    "interpolated curves");
                return;
            }
        }
        CurveResizeDialog dialog;
        dialog.exec();
        if (dialog.cancelled == false)
        {
            double percentsize = dialog.doubleSpinBox->value();
            CommandStep undoStep(this, QStringLiteral("Resize curves"));
            for (int i = 0; i < selitems.count(); i++)
            {
                for (int j = 0;  j < curveCount; j++)
                {
                    if (curvesPanel->item(j) == selitems[i])   //found a selected curve
                    {
                        for (int k = 0; k < slices.files.count(); k++)
                            if (sliceSelectorList->item(k)->isSelected())   //and a selected slice
                            {
                                //k is slice, j is curve
                                //find centroid
                                double xpos = 0;
                                double ypos = 0;
                                for (int n = 0; n < curves[j]->splinePoints[k * slices.zsparsity]->count; n++)
                                {
                                    xpos += curves[j]->splinePoints[k * slices.zsparsity]->x[n];
                                    ypos += curves[j]->splinePoints[k * slices.zsparsity]->y[n];
                                }
                                xpos /= curves[j]->splinePoints[k * slices.zsparsity]->count;
                                ypos /= curves[j]->splinePoints[k * slices.zsparsity]->count;

                                //now redo all positions in terms of percent to here!
                                for (int n = 0; n < curves[j]->splinePoints[k * slices.zsparsity]->count; n++)
                                {
                                    curves[j]->splinePoints[k * slices.zsparsity]->x[n] = xpos + (curves[j]->splinePoints[k * slices.zsparsity]->x[n] - xpos) * percentsize / 100;
                                    curves[j]->splinePoints[k * slices.zsparsity]->y[n] = ypos + (curves[j]->splinePoints[k * slices.zsparsity]->y[n] - ypos) * percentsize / 100;
                                }
                                if (curves[j]->segment != 0) project->setFileDirty(k, true);
                            }
                    }
                }
            }
            showImage(graphicsView);
        }
    }
}

void MainWindow::on_actionGreyOutCurvesNotNoCurrentSlice_triggered()
{
    curvesPanel->refresh();
}

void MainWindow::on_actionInterpolateOverSelectedSlices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();

    //Interpolate selected curve(s) from first to last selected slice
    QList <QTreeWidgetItem *> selitems = curvesPanel->curvesTreeWidget->selectedItems();

    if (selitems.count() != 1) showMessageBox ("Select a single curve");
    else
    {
        int c = -1;
        for (int i = 0; i < curveCount; i++)
            if (curvesPanel->item(i) == selitems[0]) c = i;

        if (c == -1)
        {
            reportProgramError(QStringLiteral("Interpolate over selected slices: the selected curve is not in the curve list. Nothing was interpolated."));
            return;
        }
        if (curves[c]->automaticallyInterpolated)
        {
            showMessageBox(
                "Manual interpolation is disabled for an "
                "automatically interpolated curve");
            return;
        }
        QList <QListWidgetItem *> selitems2 = sliceSelectorList->selectedItems();
        if (selitems2.count() < 2) showMessageBox ("Select at least two slices to interpolate between");
        else
        {
            //work out first and last slices

            int firstFile = -1, lastFile = -1;
            for (int i = 0; i < slices.files.count(); i++)
            {
                if (sliceSelectorList->item(i)->isSelected())
                {
                    if (firstFile == -1) firstFile = i;
                    lastFile = i;
                }
            }
            firstFile *= slices.zsparsity;
            lastFile *= slices.zsparsity;
            if (firstFile + 1 >= lastFile)
            {
                showMessageBox("Nothing to interpolate!");
                return;
            }
            //loop through selected curves, check all
            if (curves[c]->splinePoints[firstFile]->count != curves[c]->splinePoints[lastFile]->count) showMessageBox("Curve must have same number of points on first and last slices");
            else
            {
                if (QMessageBox::question(this, "Interpolate Curves",
                                          "This will interpolate selected curves between first and last selected slices - any data in intervening slices will be overwritten. Are you sure?", QMessageBox::Yes | QMessageBox::Cancel,
                                          QMessageBox::Yes)
                        == QMessageBox::Yes)
                {
                    //OK, do the interpolation

                    //One undo step: edits before it, then the interpolation
                    CommandStep undoStep(this, QStringLiteral("Interpolate curve"));

                    //remove all intervening curves
                    for (int i = firstFile + 1; i < lastFile; i++)
                    {
                        curves[c]->splinePoints[i]->count = curves[c]->splinePoints[firstFile]->count;
                        curves[c]->splinePoints[i]->x.clear();
                        curves[c]->splinePoints[i]->y.clear();
                        curves[c]->splinePoints[i]->fixed.clear();
                        if (curves[c]->segment != 0) project->setFileDirty(i / slices.zsparsity, true);
                    }
                    for (int j = 0; j < curves[c]->splinePoints[firstFile]->count; j++)
                    {
                        double x = curves[c]->splinePoints[firstFile]->x[j];
                        double y = curves[c]->splinePoints[firstFile]->y[j];
                        double xinc = (curves[c]->splinePoints[lastFile]->x[j] - x) / static_cast<double>(lastFile - firstFile);
                        double yinc = (curves[c]->splinePoints[lastFile]->y[j] - y) / static_cast<double>(lastFile - firstFile);
                        for (int i = firstFile + 1; i < lastFile; i++)
                        {
                            x += xinc;
                            y += yinc;
                            curves[c]->splinePoints[i]->x.append(x);
                            curves[c]->splinePoints[i]->y.append(y);
                        }
                    }
                }
            }
        }
    }

    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionExportCurvesAsCSV_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    QString filen = QFileDialog::getSaveFileName(
                        this,
                        "CSV file for curves output",
                        "",
                        "CSV files (*.csv)");

    if (filen.isNull()) return; //if nothing there, cancel

    QFile file(filen);
    if (!file.open(QIODevice::WriteOnly))
    {
        showMessageBox("Warning - can't open");
        return;
    }
    QTextStream out(&file);

    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    //do export of curves

    for (int i = 0; i < curves.count(); i++)
    {
        for (int j = 0; j < curves[i]->splinePoints.count(); j++)
        {
            out << curves[i]->splinePoints[j]->count;
            for (int k = 0; k < curves[i]->splinePoints[j]->x.count(); k++)
            {
                out << "," << curves[i]->splinePoints[j]->x[k];
                out << "," << curves[i]->splinePoints[j]->y[k];
            }
            out << Qt::endl;
        }
    }
    file.close();
}

void MainWindow::on_actionImportCurvesAsCSV_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    for (Curve *curve : curves)
    {
        if (curve->automaticallyInterpolated)
        {
            showMessageBox(
                "CSV curve import is disabled while any curve "
                "uses automatic interpolation");
            return;
        }
    }
    showMessageBox("This is an experimental bodge. Only use if the curves dataset you are importing has the same number of curves and the same number of tomograms");
    QString filen = QFileDialog::getOpenFileName(
                        this,
                        "CSV curves file",
                        "",
                        "CSV files (*.csv)");

    if (filen.isNull()) return; //if nothing there, cancel

    QFile file(filen);
    if (!file.open(QIODevice::ReadOnly))
    {
        showMessageBox("Warning - can't open");
        return;
    }

    //First header - standard text, v number, then SettingsFileName (might not be same as current filename - so store!)
    //do export of curves

    for (int i = 0; i < curves.count(); i++)
    {
        for (int j = 0; j < curves[i]->splinePoints.count(); j++)
        {
            QString temp;
            temp = file.readLine();
            QStringList items = temp.split(",");
            curves[i]->splinePoints[j]->count = items[0].toInt();
            curves[i]->splinePoints[j]->x.clear();
            curves[i]->splinePoints[j]->y.clear();
            curves[i]->splinePoints[j]->fixed.clear();
            int pos = 1;

            for (int k = 0; k < curves[i]->splinePoints[j]->count; k++)
            {
                curves[i]->splinePoints[j]->x.append((items[pos++]).toDouble());
                curves[i]->splinePoints[j]->y.append((items[pos++]).toDouble());
            }
        }
    }
    file.close();
}
