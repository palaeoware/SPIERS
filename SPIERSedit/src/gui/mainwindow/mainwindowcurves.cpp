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
    const bool crosses = actionCurve_markers_as_crosses->isChecked();
    project->updateEditingOptions([crosses](ProjectEditingOptions &options)
    {
        options.curveMarkersAsCrosses = crosses;
    });
    showImage(graphicsView);
}

void MainWindow::lockShape()
{
    const ProjectPtr project = requireProject();
    const bool locked = actionLock_curve_shape->isChecked();
    project->updateEditingOptions([locked](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = locked;
    });
}

void MainWindow::on_actionCurve_markers_as_crosses_triggered()
{
    cmac();
}

void MainWindow::on_actionLock_curve_shape_triggered(bool checked)
{
    const ProjectPtr project = requireProject();
    project->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = checked;
    });
}

void MainWindow::on_actionAdd_new_point_triggered()
{
    const ProjectPtr project = requireProject();
    addNode(*project);
    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionRemove_node_under_cursor_triggered()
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

void MainWindow::on_actionAutomate_curve_over_selected_slices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    const QList<QTreeWidgetItem *> selectedCurves =
        curvesPanel->CurvesTreeWidget->selectedItems();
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
    if (curves[curveIndex]->AutomaticallyInterpolated)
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
        if (!SliceSelectorList->item(slice)->isSelected())
            continue;
        selectedSliceCount++;
        if (firstSlice < 0)
            firstSlice = slice;
        lastSlice = slice;
        if (curves[curveIndex]
                ->SplinePoints[slice * slices.zsparsity]
                ->Count > 0)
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
            slice < curves[curveIndex]->SplinePoints.size();
            slice++)
    {
        if (slice != sourceStoredSlice
                && curves[curveIndex]->SplinePoints[slice]->Count > 0)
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

void MainWindow::on_actionStop_automatic_curve_interpolation_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<QTreeWidgetItem *> selectedItems =
        curvesPanel->CurvesTreeWidget->selectedItems();
    QList<int> curveIndices;
    for (int curve = 0; curve < curves.size(); curve++)
    {
        if (selectedItems.contains(curvesPanel->item(curve))
                && curves[curve]->AutomaticallyInterpolated)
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

void MainWindow::on_actionMake_node_under_cursor_calculated_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    if (project->selectedCurve() < 0
            || !curves[project->selectedCurve()]->AutomaticallyInterpolated)
    {
        showMessageBox("Select an automated curve");
        return;
    }
    const int storedSlice = project->currentFile() * slices.zsparsity;
    const Curve *curve = curves[project->selectedCurve()];
    if (storedSlice <= curve->AutomaticStartSlice
            || storedSlice >= curve->AutomaticEndSlice)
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

void MainWindow::on_actionMake_current_slice_nodes_calculated_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const ProjectSlices slices = project->slices();
    if (project->selectedCurve() < 0
            || !curves[project->selectedCurve()]->AutomaticallyInterpolated)
    {
        showMessageBox("Select an automated curve");
        return;
    }
    const int storedSlice = project->currentFile() * slices.zsparsity;
    const Curve *curve = curves[project->selectedCurve()];
    if (storedSlice <= curve->AutomaticStartSlice
            || storedSlice >= curve->AutomaticEndSlice)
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
    const QList<UndoCurveRecord> &toRemove = after ? event.CurvesRemoved : event.CurvesAdded;
    QList<UndoCurveRecord> toInsert = after ? event.CurvesAdded : event.CurvesRemoved;
    if (toRemove.isEmpty() && toInsert.isEmpty() && !event.StoredOutputObjects) return false;
    const QList<UndoOutputObjectRecord> &objectsFrom = after ? event.OutputObjectsBefore : event.OutputObjectsAfter;
    const QList<UndoOutputObjectRecord> &objectsTo = after ? event.OutputObjectsAfter : event.OutputObjectsBefore;
    // The output objects go back as stored only if nothing outside the history has changed them since the step
    const bool objectsAsStored = event.StoredOutputObjects && currentOutputObjectRecords(*project) == objectsFrom;
    QList<int> idsBefore;
    for (const Curve *curve : project->curves()) idsBefore.append(curve->Id);

    // Make the curves to put back first: the Curve constructor reads the project, which withCurves() locks
    std::sort(toInsert.begin(), toInsert.end(), [](const UndoCurveRecord &a, const UndoCurveRecord &b)
    {
        return a.Index < b.Index;
    });
    QList<Curve *> inserted;
    for (const UndoCurveRecord &record : std::as_const(toInsert)) inserted.append(curveFromRecord(*project, record));
    QSet<int> removeIds;
    for (const UndoCurveRecord &record : toRemove) removeIds.insert(record.Id);
    QList<Curve *> dead;
    project->withCurves([&](QList<Curve *> &curves)
    {
        for (int i = static_cast<int>(curves.count()) - 1; i >= 0; i--)
        {
            if (removeIds.contains(curves.at(i)->Id)) dead.append(curves.takeAt(i));
        }
        for (int i = 0; i < inserted.count(); i++) curves.insert(qBound(0, toInsert.at(i).Index, static_cast<int>(curves.count())), inserted.at(i));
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
        if (event.StoredOutputObjects) qCWarning(lcUndo, "Undo: the output objects changed after this step; they are kept, following the curves' new places");
        // Output objects name curves by index: follow each curve to its new place (a curve no longer there is dropped)
        QHash<int, int> indexNow;
        const QList<Curve *> curves = project->curves();
        for (int i = 0; i < curves.count(); i++) indexNow.insert(curves.at(i)->Id, i);
        for (OutputObject *object : project->outputObjects())
        {
            for (int &component : object->CurveComponents)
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
    QList <QTreeWidgetItem *> selitems = curvesPanel->CurvesTreeWidget->selectedItems();
    if (selitems.count() == 0) showMessageBox("No curves selected to copy");
    else
    {
        QList<int> destinationSlices;
        for (int slice = 0; slice < slices.files.count(); slice++)
        {
            if (SliceSelectorList->item(slice)->isSelected()
                    && slice != fromfile)
            {
                destinationSlices.append(slice);
            }
        }

        for (Curve *curve : curves)
        {
            if (selitems.contains(curvesPanel->itemFor(curve))
                    && curve->AutomaticallyInterpolated)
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
                if (sourceStored < curve->AutomaticStartSlice
                        || sourceStored > curve->AutomaticEndSlice
                        || destinationStored
                        < curve->AutomaticStartSlice
                        || destinationStored
                        > curve->AutomaticEndSlice)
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
                        if (SliceSelectorList->item(k)->isSelected() && k != fromfile)
                        {
                            //k is slice, c is curve
                            curves[j]->SplinePoints[k * slices.zsparsity]->X.clear();
                            curves[j]->SplinePoints[k * slices.zsparsity]->Y.clear();
                            curves[j]->SplinePoints[k * slices.zsparsity]->Fixed.clear();
                            for (int l = 0; l < curves[j]->SplinePoints[fromfile * slices.zsparsity]->Count; l++)
                            {
                                curves[j]->SplinePoints[k * slices.zsparsity]->X.append(curves[j]->SplinePoints[fromfile * slices.zsparsity]->X[l]);
                                curves[j]->SplinePoints[k * slices.zsparsity]->Y.append(curves[j]->SplinePoints[fromfile * slices.zsparsity]->Y[l]);
                            }
                            curves[j]->SplinePoints[k * slices.zsparsity]->Count = curves[j]->SplinePoints[k * slices.zsparsity]->X.count();
                            if (curves[j]->AutomaticallyInterpolated)
                            {
                                curves[j]
                                    ->SplinePoints[k * slices.zsparsity]
                                    ->Fixed.fill(
                                        char(1),
                                        curves[j]
                                        ->SplinePoints[k * slices.zsparsity]
                                        ->Count);
                                if (!recalculateAutomatedCurve(*project, j))
                                {
                                    showMessageBox(
                                        "Could not recalculate the "
                                        "automatic curve after copying");
                                    return;
                                }
                            }
                            if (curves[j]->Segment != 0) project->setFileDirty(k, true);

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
    QList <QTreeWidgetItem *> selitems = curvesPanel->CurvesTreeWidget->selectedItems();
    QList <QListWidgetItem *> selslices = SliceSelectorList->selectedItems();
    if (selslices.count() != 1) showMessageBox("Select a single slice to copy curves from");
    else
    {
        int sourceSlice = -1;
        for (int slice = 0; slice < slices.files.count(); slice++)
        {
            if (SliceSelectorList->item(slice)->isSelected())
            {
                sourceSlice = slice;
                break;
            }
        }

        for (Curve *curve : curves)
        {
            if (!selitems.contains(curvesPanel->itemFor(curve))
                    || !curve->AutomaticallyInterpolated)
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
            if (sourceStored < curve->AutomaticStartSlice
                    || sourceStored > curve->AutomaticEndSlice
                    || destinationStored < curve->AutomaticStartSlice
                    || destinationStored > curve->AutomaticEndSlice)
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
                        if (SliceSelectorList->item(k)->isSelected() && k != project->currentFile())
                        {
                            //k is slice, c is curve
                            curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->X.clear();
                            curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->Y.clear();
                            curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->Fixed.clear();
                            for (int l = 0; l < curves[j]->SplinePoints[k * slices.zsparsity]->Count; l++)
                            {
                                curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->X.append(curves[j]->SplinePoints[k * slices.zsparsity]->X[l]);
                                curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->Y.append(curves[j]->SplinePoints[k * slices.zsparsity]->Y[l]);
                            }
                            curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->Count = curves[j]->SplinePoints[project->currentFile() * slices.zsparsity]->X.count();
                            if (curves[j]->AutomaticallyInterpolated)
                            {
                                curves[j]
                                    ->SplinePoints[project->currentFile() * slices.zsparsity]
                                    ->Fixed.fill(
                                        char(1),
                                        curves[j]
                                        ->SplinePoints[project->currentFile() * slices.zsparsity]
                                        ->Count);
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

void MainWindow::on_actionCopy_from_current_slice_to_selected_triggered()
{
    const ProjectPtr project = requireProject();
    curveCopy(project->currentFile());
    curvesPanel->refresh();
}

void MainWindow::on_actionRemove_selected_curves_from_selected_slices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    QList <QTreeWidgetItem *> selitems = curvesPanel->CurvesTreeWidget->selectedItems();
    for (Curve *curve : curves)
    {
        if (selitems.contains(curvesPanel->itemFor(curve))
                && curve->AutomaticallyInterpolated)
        {
            showMessageBox(
                "Slice removal is disabled for automatically "
                "interpolated curves");
            return;
        }
    }
    QList <QListWidgetItem *> selslices = SliceSelectorList->selectedItems();
    CommandStep undoStep(this, QStringLiteral("Remove curves from selected slices"));
    for (int i = 0; i < selitems.count(); i++)
    {
        for (int j = 0;  j < curveCount; j++)
        {
            if (curvesPanel->item(j) == selitems[i])   //found a selected curve
            {
                for (int k = 0; k < slices.files.count(); k++)
                    if (SliceSelectorList->item(k)->isSelected())   //and a selected slice
                    {
                        //k is slice, j is curve
                        curves[j]->SplinePoints[k * slices.zsparsity]->X.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Y.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Fixed.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Count = 0;
                        if (curves[j]->Segment != 0) project->setFileDirty(k, true);
                    }
            }
        }
    }
    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionResize_keeping_curve_shape_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    //this works on all selected slices
    QList <QTreeWidgetItem *> selitems = curvesPanel->CurvesTreeWidget->selectedItems();
    if (selitems.count() == 0) showMessageBox ("No curves selected");
    else
    {
        for (Curve *curve : curves)
        {
            if (selitems.contains(curvesPanel->itemFor(curve))
                    && curve->AutomaticallyInterpolated)
            {
                showMessageBox(
                    "Curve resizing is disabled for automatically "
                    "interpolated curves");
                return;
            }
        }
        CurveResizeDialog dialog;
        dialog.exec();
        if (dialog.Cancelled == false)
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
                            if (SliceSelectorList->item(k)->isSelected())   //and a selected slice
                            {
                                //k is slice, j is curve
                                //find centroid
                                double xpos = 0;
                                double ypos = 0;
                                for (int n = 0; n < curves[j]->SplinePoints[k * slices.zsparsity]->Count; n++)
                                {
                                    xpos += curves[j]->SplinePoints[k * slices.zsparsity]->X[n];
                                    ypos += curves[j]->SplinePoints[k * slices.zsparsity]->Y[n];
                                }
                                xpos /= curves[j]->SplinePoints[k * slices.zsparsity]->Count;
                                ypos /= curves[j]->SplinePoints[k * slices.zsparsity]->Count;

                                //now redo all positions in terms of percent to here!
                                for (int n = 0; n < curves[j]->SplinePoints[k * slices.zsparsity]->Count; n++)
                                {
                                    curves[j]->SplinePoints[k * slices.zsparsity]->X[n] = xpos + (curves[j]->SplinePoints[k * slices.zsparsity]->X[n] - xpos) * percentsize / 100;
                                    curves[j]->SplinePoints[k * slices.zsparsity]->Y[n] = ypos + (curves[j]->SplinePoints[k * slices.zsparsity]->Y[n] - ypos) * percentsize / 100;
                                }
                                if (curves[j]->Segment != 0) project->setFileDirty(k, true);
                            }
                    }
                }
            }
            showImage(graphicsView);
        }
    }
}

void MainWindow::on_actionGrey_out_curves_not_no_current_slice_triggered()
{
    curvesPanel->refresh();
}

void MainWindow::on_actionInterpolate_over_selected_slices_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();

    //Interpolate selected curve(s) from first to last selected slice
    QList <QTreeWidgetItem *> selitems = curvesPanel->CurvesTreeWidget->selectedItems();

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
        if (curves[c]->AutomaticallyInterpolated)
        {
            showMessageBox(
                "Manual interpolation is disabled for an "
                "automatically interpolated curve");
            return;
        }
        QList <QListWidgetItem *> selitems2 = SliceSelectorList->selectedItems();
        if (selitems2.count() < 2) showMessageBox ("Select at least two slices to interpolate between");
        else
        {
            //work out first and last slices

            int FirstFile = -1, LastFile = -1;
            for (int i = 0; i < slices.files.count(); i++)
            {
                if (SliceSelectorList->item(i)->isSelected())
                {
                    if (FirstFile == -1) FirstFile = i;
                    LastFile = i;
                }
            }
            FirstFile *= slices.zsparsity;
            LastFile *= slices.zsparsity;
            if (FirstFile + 1 >= LastFile)
            {
                showMessageBox("Nothing to interpolate!");
                return;
            }
            //loop through selected curves, check all
            if (curves[c]->SplinePoints[FirstFile]->Count != curves[c]->SplinePoints[LastFile]->Count) showMessageBox("Curve must have same number of points on first and last slices");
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
                    for (int i = FirstFile + 1; i < LastFile; i++)
                    {
                        curves[c]->SplinePoints[i]->Count = curves[c]->SplinePoints[FirstFile]->Count;
                        curves[c]->SplinePoints[i]->X.clear();
                        curves[c]->SplinePoints[i]->Y.clear();
                        curves[c]->SplinePoints[i]->Fixed.clear();
                        if (curves[c]->Segment != 0) project->setFileDirty(i / slices.zsparsity, true);
                    }
                    for (int j = 0; j < curves[c]->SplinePoints[FirstFile]->Count; j++)
                    {
                        double x = curves[c]->SplinePoints[FirstFile]->X[j];
                        double y = curves[c]->SplinePoints[FirstFile]->Y[j];
                        double xinc = (curves[c]->SplinePoints[LastFile]->X[j] - x) / static_cast<double>(LastFile - FirstFile);
                        double yinc = (curves[c]->SplinePoints[LastFile]->Y[j] - y) / static_cast<double>(LastFile - FirstFile);
                        for (int i = FirstFile + 1; i < LastFile; i++)
                        {
                            x += xinc;
                            y += yinc;
                            curves[c]->SplinePoints[i]->X.append(x);
                            curves[c]->SplinePoints[i]->Y.append(y);
                        }
                    }
                }
            }
        }
    }

    showImage(graphicsView);
    curvesPanel->refresh();
}

void MainWindow::on_actionExport_Curves_as_CSV_triggered()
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
        for (int j = 0; j < curves[i]->SplinePoints.count(); j++)
        {
            out << curves[i]->SplinePoints[j]->Count;
            for (int k = 0; k < curves[i]->SplinePoints[j]->X.count(); k++)
            {
                out << "," << curves[i]->SplinePoints[j]->X[k];
                out << "," << curves[i]->SplinePoints[j]->Y[k];
            }
            out << Qt::endl;
        }
    }
    file.close();
}

void MainWindow::on_actionImport_Curves_as_CSV_triggered()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    for (Curve *curve : curves)
    {
        if (curve->AutomaticallyInterpolated)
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
        for (int j = 0; j < curves[i]->SplinePoints.count(); j++)
        {
            QString temp;
            temp = file.readLine();
            QStringList items = temp.split(",");
            curves[i]->SplinePoints[j]->Count = items[0].toInt();
            curves[i]->SplinePoints[j]->X.clear();
            curves[i]->SplinePoints[j]->Y.clear();
            curves[i]->SplinePoints[j]->Fixed.clear();
            int pos = 1;

            for (int k = 0; k < curves[i]->SplinePoints[j]->Count; k++)
            {
                curves[i]->SplinePoints[j]->X.append((items[pos++]).toDouble());
                curves[i]->SplinePoints[j]->Y.append((items[pos++]).toDouble());
            }
        }
    }
    file.close();
}
