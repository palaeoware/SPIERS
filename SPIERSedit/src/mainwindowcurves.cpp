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

#include "mainwindow.h"
#include "../../SPIERScommon/src/colourswatchlabel.h"
#include "curveresizedialog.h"
#include "display.h"
#include "guistate.h"
#include "selectsegmentdialog.h"
#include "undo.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QTextStream>
#include <QTime>

void MainWindow::cmac()
{
    const bool crosses = actionCurve_markers_as_crosses->isChecked();
    requireProject()->updateEditingOptions([crosses](ProjectEditingOptions &options)
    {
        options.curveMarkersAsCrosses = crosses;
    });
    ShowImage(graphicsView);
}

void MainWindow::LockShape()
{
    const bool locked = actionLock_curve_shape->isChecked();
    requireProject()->updateEditingOptions([locked](ProjectEditingOptions &options)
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
    requireProject()->updateEditingOptions([&](ProjectEditingOptions &options)
    {
        options.curveShapeLocked = checked;
    });
}

/**
 * @brief MainWindow::RefreshOneCurveItem
 * Refreshes the visual representation of a single curve item in the curves tree widget.
 * Updates color swatch, open/closed/filled state icon, and associated segment information.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the curve in the Curves array
 */
void MainWindow::RefreshOneCurveItem(QTreeWidgetItem *item, int i)
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Segment *> segments = requireProject()->segments();
    const ProjectSlices slices = requireProject()->slices();
    /// Return early if index is out of range
    if (i < 0) return;
    /// Create color swatch for curve color
    QLabel *test = new ColourSwatchLabel(QColor(curves[i]->Colour[0], curves[i]->Colour[1], curves[i]->Colour[2]));

    CurvesTreeWidget->setItemWidget (item, 1, test);

    item->setText(0, curves[i]->Name);

    //Grey out name if appropriate
    if (actionGrey_out_curves_not_no_current_slice->isChecked())
    {
        if (curves[i]->SplinePoints[requireProject()->currentFile()]->Count == 0)
        {
            item->setForeground(0, QBrush(QColor(Qt::gray)));
        }
        else
        {
            item->setForeground(0, QBrush(QColor(Qt::black)));
        }
    }
    //now my tristate widget
    QLabel *write = new QLabel();
    if (curves[i]->Closed == false) write->setPixmap(QPixmap(":/icons/curve_open.bmp"));
    else if (curves[i]->Closed && curves[i]->Filled == false) write->setPixmap(QPixmap(":/icons/curve_closed.bmp"));
    else write->setPixmap(QPixmap(":/icons/curve_filled.bmp"));
    CurvesTreeWidget->setItemWidget (item, 2, write);

    if (curves[i]->Segment != 0)
    {
        item->setText(3, segments[(curves[i]->Segment - 1)]->Name);
    }
    else
    {
        item->setText(3, "[None]");
    }
    //Now do first and last curve items
    item->setText(4, "n/a");
    item->setText(5, "n/a");
    item->setText(
        6,
        curves[i]->AutomaticallyInterpolated
        ? QStringLiteral("\u2713")
        : QString());
    QString str;
    QTextStream s(&str);
    int temp = -1;
    for (int j = 0; j < slices.fileCount; j++)
    {
        if (curves[i]->SplinePoints[j]->Count > 0)
        {
            s << j + 1;
            item->setText(4, str);
            temp = j;
            break;
        }
    }

    str = "";
    for (int j = slices.fileCount - 1; j > 0; j--)
    {
        if (curves[i]->SplinePoints[j]->Count > 0)
        {
            //if only one slice, just one number will do
            if (temp != j)
            {
                s << j + 1;
                item->setText(5, str);
            }
            break;
        }
    }
}

/**
 * @brief MainWindow::RefreshCurves
 * Completely refreshes the curves tree widget display. Rebuilds all curve items,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MainWindow::RefreshCurves()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    /// An empty curve model must also empty the view.  In particular, this
    /// removes the stale final row after the last curve is deleted.
    if (curveCount <= 0 || curves.empty())
    {
        m_rebuildingLists = true;
        CurvesTreeWidget->clear();
        requireProject()->setSelectedCurve(-1);
        m_rebuildingLists = false;
        return;
    }

    m_rebuildingLists = true;

    QList <bool> selflags;

    /// Disable updates to prevent unnecessary redraws during rebuild
    CurvesTreeWidget->setUpdatesEnabled(false);

    /// Record which items are currently selected
    for (int i = 0; i < curveCount; i++)
    {
        bool sf = false;
        /// Skip if this curve entry is not initialized
        if (!curves[i])
            continue;
        if (curves[i]->widgetitem)
        {
            if ((curves[i]->widgetitem)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    //qDebug()<<"RC3";
    CurvesTreeWidget->clear();
    QTreeWidgetItem *item;

    /// Find lowest listorder...
    QList <bool> usedflags;
    for (int i = 0; i < curveCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < curveCount; kloop++)
    {
        /// Find the curve with the lowest list order that hasn't been processed yet
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < curveCount; j++)
        {
            /// Skip null entries
            if (!curves[j])
                continue;
            if (curves[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = curves[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        QStringList strings;
        for (int j = 0; j < 5; j++) strings.append("");
        item = new QTreeWidgetItem(strings);

        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        CurvesTreeWidget->addTopLevelItem(item);

        RefreshOneCurveItem(item, i);
        //create colours, BG first

        if (selflags[i]) item->setSelected(true);
        curves[i]->widgetitem = item; //store pointer

    }
    //qDebug()<<"RC5";
    CurvesTreeWidget->resizeColumnToContents(0);
    //qDebug()<<"RC5a";
    CurvesTreeWidget->resizeColumnToContents(3);
    //qDebug()<<"RC5b";
    CurvesTreeWidget->setUpdatesEnabled(true);
    //qDebug()<<"RC5c";

    //qDebug()<<"RC5d";
    m_rebuildingLists = false;
    //qDebug()<<"RC5e";
    on_CurvesTreeWidget_itemSelectionChanged();
    //qDebug()<<"RC6f";

    return;
}

void MainWindow::on_CurvesTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    for (int i = 0; i < curveCount; i++)
        if (item == curves[i]->widgetitem)   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Rename curve"), QStringLiteral("Recolour curve"),
                                                    QStringLiteral("Change curve shape"), QStringLiteral("Link curve to segment")
                                                   };
            CommandStep undoStep(this, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change curve"));
            if (column == 2)   //widget
            {
                if (curves[i]->Closed == false)
                {
                    curves[i]->Closed = true;
                    curves[i]->Filled = false;
                }
                else if (curves[i]->Filled == false)
                {
                    curves[i]->Filled = true;
                }
                else
                {
                    curves[i]->Closed = false;
                    curves[i]->Filled = false;
                }
                if (curves[i]->Segment != 0) for (int j = 0; j < slices.files.count(); j++) if (curves[i]->SplinePoints[j * slices.zsparsity]->Count > 0) requireProject()->setFileDirty(j, true);
            }

            if (column == 0)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, curves[i]->Name);

                if (temp != "") curves[i]->Name = temp;
                RefreshOutputObjects();
            }

            if (column == 1)   //colour
            {
                QColor newcol;

                newcol = QColorDialog::getColor(QColor(curves[i]->Colour[0], curves[i]->Colour[1], curves[i]->Colour[2]));
                if (newcol.isValid())
                {
                    curves[i]->Colour[0] = newcol.red();
                    curves[i]->Colour[1] = newcol.green();
                    curves[i]->Colour[2] = newcol.blue();
                }
            }

            if (column == 3)   //segment
            {
                SelectSegmentDialog dialog(curves[i]->Segment);
                dialog.exec();
                if (dialog.Cancelled == false)
                {
                    curves[i]->Segment = dialog.RetValue;
                    for (int j = 0; j < slices.files.count(); j++) if (curves[i]->SplinePoints[j * slices.zsparsity]->Count > 0) requireProject()->setFileDirty(j, true);

                }
            }

            RefreshOneCurveItem(curves[i]->widgetitem, i);
            CurvesTreeWidget->resizeColumnToContents(0);
            ShowImage(graphicsView);
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_CurvesTreeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(current);
    Q_UNUSED(previous);
    return; //now longer used
}

void MainWindow::on_CurvesTreeWidget_itemSelectionChanged()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    //qDebug()<<"ISC1";
    if (m_rebuildingLists) return;
    //qDebug()<<"ISC2";
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems ();
    //qDebug()<<"ISC3";
    if (selitems.count() != 1) requireProject()->setSelectedCurve(-1);
    else
    {
        for (int i = 0; i < curveCount; i++)
            if (selitems[0] == curves[i]->widgetitem)   //found it
            {
                requireProject()->setSelectedCurve(i);
            }
    }

    //qDebug()<<"ISC4";

    //do the underlining trick
    for (int i = 0; i < CurvesTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    CurvesTreeWidget->topLevelItem(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
    }
    //qDebug()<<"ISC5";
    ShowImage(graphicsView);
    //qDebug()<<"ISC6";
}

void MainWindow::on_actionAdd_new_point_triggered()
{
    AddNode();
    ShowImage(graphicsView);
    RefreshCurves();
}

void MainWindow::on_actionRemove_node_under_cursor_triggered()
{
    KillNode(this);
    ShowImage(graphicsView);
    RefreshCurves();
}

void MainWindow::on_actionAutomate_curve_over_selected_slices_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    const QList<QTreeWidgetItem *> selectedCurves =
        CurvesTreeWidget->selectedItems();
    if (selectedCurves.size() != 1)
    {
        Message("Select a single curve to automate");
        return;
    }

    int curveIndex = -1;
    for (int i = 0; i < curves.size(); i++)
    {
        if (curves[i]->widgetitem == selectedCurves.first())
        {
            curveIndex = i;
            break;
        }
    }
    if (curveIndex < 0)
    {
        Message("Could not find the selected curve");
        return;
    }
    if (curves[curveIndex]->AutomaticallyInterpolated)
    {
        Message("The selected curve is already automated");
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
        Message("Select at least two slices for the automatic range");
        return;
    }
    if (sourceCount != 1)
    {
        Message(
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
            Message(
                "The curve already contains data outside its "
                "single selected source slice");
            return;
        }
    }

    CommandStep undoStep(this, QStringLiteral("Automate curve"));
    QString errorMessage;
    if (!AutomateCurve(
                curveIndex,
                firstSlice,
                lastSlice,
                sourceSlice,
                &errorMessage))
    {
        Message(errorMessage);
        return;
    }
    RefreshCurves();
    ShowImage(graphicsView);
}

void MainWindow::on_actionStop_automatic_curve_interpolation_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<QTreeWidgetItem *> selectedItems =
        CurvesTreeWidget->selectedItems();
    QList<int> curveIndices;
    for (int curve = 0; curve < curves.size(); curve++)
    {
        if (selectedItems.contains(curves[curve]->widgetitem)
                && curves[curve]->AutomaticallyInterpolated)
        {
            curveIndices.append(curve);
        }
    }
    if (curveIndices.isEmpty())
    {
        Message("No automated curves are selected");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Stop curve automation"));
    for (int curveIndex : curveIndices)
        DeautomateCurve(curveIndex);
    RefreshCurves();
    ShowImage(graphicsView);
}

void MainWindow::on_actionMake_node_under_cursor_calculated_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (requireProject()->selectedCurve() < 0
            || !curves[requireProject()->selectedCurve()]->AutomaticallyInterpolated)
    {
        Message("Select an automated curve");
        return;
    }
    const int storedSlice = requireProject()->currentFile() * slices.zsparsity;
    const Curve *curve = curves[requireProject()->selectedCurve()];
    if (storedSlice <= curve->AutomaticStartSlice
            || storedSlice >= curve->AutomaticEndSlice)
    {
        Message(
            "Nodes on the first and last automatic slices "
            "must remain fixed");
        return;
    }
    const int node = FindClosestNode(guiState().lastMouseX(), guiState().lastMouseY());
    if (node < 0)
    {
        Message("There is no curve node under the cursor");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Make curve node calculated"));
    QString errorMessage;
    if (!ReleaseAutomatedCurveNode(
                requireProject()->selectedCurve(),
                requireProject()->currentFile(),
                node,
                false,
                &errorMessage))
    {
        Message(errorMessage);
        return;
    }
    RefreshCurves();
    ShowImage(graphicsView);
}

void MainWindow::on_actionMake_current_slice_nodes_calculated_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    if (requireProject()->selectedCurve() < 0
            || !curves[requireProject()->selectedCurve()]->AutomaticallyInterpolated)
    {
        Message("Select an automated curve");
        return;
    }
    const int storedSlice = requireProject()->currentFile() * slices.zsparsity;
    const Curve *curve = curves[requireProject()->selectedCurve()];
    if (storedSlice <= curve->AutomaticStartSlice
            || storedSlice >= curve->AutomaticEndSlice)
    {
        Message(
            "Nodes on the first and last automatic slices "
            "must remain fixed");
        return;
    }

    CommandStep undoStep(this, QStringLiteral("Make slice's curve nodes calculated"));
    QString errorMessage;
    if (!ReleaseAutomatedCurveNode(
                requireProject()->selectedCurve(),
                requireProject()->currentFile(),
                -1,
                true,
                &errorMessage))
    {
        Message(errorMessage);
        return;
    }
    RefreshCurves();
    ShowImage(graphicsView);
}

void MainWindow::on_Curve_Add_pressed()
{
    //New Curve
    //Creates a new curve and adds it to the list
    //Will need to (a) Create  structure and add it to list
    //(b) redraw docker
    CommandStep undoStep(this, QStringLiteral("Add curve"));

    QString s;
    QTextStream(&s) << "Curve " << requireProject()->curveCount() + 1;
    Curve *c = new Curve(s);
    //qDebug()<<"H1";
    requireProject()->addCurve(c);
    QStringList strings;
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    //qDebug()<<"H2";

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable |  Qt::ItemIsEnabled);
    CurvesTreeWidget->addTopLevelItem(item);
    //qDebug()<<"H3";

    requireProject()->adjustCurveCount(1);

    //qDebug()<<"H4";
    requireProject()->curves()[requireProject()->curveCount() - 1]->widgetitem = item; //store pointer
    RefreshOneCurveItem(item, requireProject()->curveCount() - 1);
    //qDebug()<<"H5";
    RefreshCurves();
    //qDebug()<<"H6";
    ShowImage(graphicsView);
    //qDebug()<<"H7";
}

bool MainWindow::ApplyUndoCurveListChanges(const UndoEvent &event, bool after)
{
    const QList<UndoCurveRecord> &toRemove = after ? event.CurvesRemoved : event.CurvesAdded;
    QList<UndoCurveRecord> toInsert = after ? event.CurvesAdded : event.CurvesRemoved;
    if (toRemove.isEmpty() && toInsert.isEmpty() && !event.StoredOutputObjects) return false;
    const QList<UndoOutputObjectRecord> &objectsFrom = after ? event.OutputObjectsBefore : event.OutputObjectsAfter;
    const QList<UndoOutputObjectRecord> &objectsTo = after ? event.OutputObjectsAfter : event.OutputObjectsBefore;
    // The output objects go back as stored only if nothing outside the history has changed them since the step
    const bool objectsAsStored = event.StoredOutputObjects && CurrentOutputObjectRecords() == objectsFrom;
    QList<int> idsBefore;
    for (const Curve *curve : requireProject()->curves()) idsBefore.append(curve->Id);

    // Make the curves to put back first: the Curve constructor reads the project, which withCurves() locks
    std::sort(toInsert.begin(), toInsert.end(), [](const UndoCurveRecord &a, const UndoCurveRecord &b)
    {
        return a.Index < b.Index;
    });
    QList<Curve *> inserted;
    for (const UndoCurveRecord &record : std::as_const(toInsert)) inserted.append(CurveFromRecord(record));
    QSet<int> removeIds;
    for (const UndoCurveRecord &record : toRemove) removeIds.insert(record.Id);
    QList<Curve *> dead;
    requireProject()->withCurves([&](QList<Curve *> &curves)
    {
        for (int i = static_cast<int>(curves.count()) - 1; i >= 0; i--)
        {
            if (removeIds.contains(curves.at(i)->Id)) dead.append(curves.takeAt(i));
        }
        for (int i = 0; i < inserted.count(); i++) curves.insert(qBound(0, toInsert.at(i).Index, static_cast<int>(curves.count())), inserted.at(i));
    });
    qDeleteAll(dead); //outside the lock: the destructor marks a segment-linked curve's slices changed
    const ProjectSlices slices = requireProject()->slices();
    for (const Curve *curve : std::as_const(inserted))
    {
        if (curve->Segment == 0) continue; //as the destructor does: the slices of a segment-linked curve change with it
        for (int slice = 0; slice < slices.files.count(); slice++)
        {
            const int stored = slice * slices.zsparsity;
            if (stored < curve->SplinePoints.count() && curve->SplinePoints[stored]->Count > 0) requireProject()->setFileDirty(slice, true);
        }
    }
    const int curveCount = static_cast<int>(requireProject()->curves().count());
    requireProject()->setCurveCount(curveCount);
    if (requireProject()->selectedCurve() >= curveCount) requireProject()->setSelectedCurve(curveCount - 1);
    requireProject()->setCurvesDirty(true);

    if (objectsAsStored)
    {
        qDeleteAll(requireProject()->takeOutputObjects());
        for (const UndoOutputObjectRecord &record : objectsTo) requireProject()->addOutputObject(OutputObjectFromRecord(record));
        requireProject()->setOutputObjectsCount(static_cast<int>(objectsTo.count()));
        // What is shown on every slice and in the 3D output view follows the output objects, as after the Output panel's commands
        ResetFilesDirty();
        if (previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode) previewWidget3D->rebuildAll();
    }
    else
    {
        if (event.StoredOutputObjects) qWarning("Undo: the output objects changed after this step; they are kept, following the curves' new places");
        // Output objects name curves by index: follow each curve to its new place (a curve no longer there is dropped)
        QHash<int, int> indexNow;
        const QList<Curve *> curves = requireProject()->curves();
        for (int i = 0; i < curves.count(); i++) indexNow.insert(curves.at(i)->Id, i);
        for (OutputObject *object : requireProject()->outputObjects())
        {
            for (int &component : object->CurveComponents)
            {
                component = component >= 0 && component < idsBefore.count() ? indexNow.value(idsBefore.at(component), -1) : -1;
            }
        }
        CleanseOutputObjects();
    }
    RefreshCurves();
    RefreshOutputObjects();
    return true;
}

void MainWindow::on_CurveDelete_pressed()
{
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    QList <int> list;
    for (int i = 0;  i < requireProject()->curveCount(); i++)
    {
        if ((requireProject()->curves()[i]->widgetitem) != nullptr)
            if ((requireProject()->curves()[i]->widgetitem)->isSelected())
            {
                list.append(i);
            }
    }

    if (list.count() == requireProject()->curveCount()) requireProject()->setSelectedCurve(-1);
    if (list.count() > 0)
    {
        QString mstring;
        if (list.count() == 1) mstring = "this curve";
        else mstring = "these curves";
        if (QMessageBox::question(this, "Delete Curves", "This will remove " + mstring + " and delete all associated points - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Ok)
        {
            // One undo step: the curves, their points and the output objects (which may lose objects left empty)
            CommandStep undoStep(this, list.count() == 1 ? QStringLiteral("Delete curve") : QStringLiteral("Delete curves"));
            //now do actual removal. Complex as need to keep indices working properly

            //First - work out a  conversion table.
            QList <int> ToCurves;
            int ToCurvePos = 0;

            //get conversion table
            for (int i = 0; i < requireProject()->curveCount(); i++)
            {
                if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
                    ToCurves.append(ToCurvePos++);
                else
                    ToCurves.append(-1);//means delete
            }

            //OK, should now have correct conversion list

            //fix selectedcurve
            if (requireProject()->selectedCurve() >= 0) if (ToCurves[requireProject()->selectedCurve()] == -1) requireProject()->setSelectedCurve(0);

            //Now hack apart the actual list - move pointers as above

            //Shuffle the list back and drop the dead ones in one step, then delete them
            //(outside the Project lock: Curve's destructor marks slices dirty)
            const int oldCurveCount = requireProject()->curveCount();
            QList<Curve *> deadCurves;
            requireProject()->withCurves([&list, &ToCurves, &deadCurves, oldCurveCount](QList<Curve *> &curves)
            {
                for (int i = 0; i < list.count(); i++) deadCurves.append(curves[list[i]]);

                //shuffle list back
                for (int i = 0; i < oldCurveCount; i++)
                {
                    if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
                        curves[ToCurves[i]] = curves[i];
                }

                for (int i = 0; i < list.count(); i++) curves.removeLast();
            });
            qDeleteAll(deadCurves);

            requireProject()->adjustCurveCount(-list.count());

            //the undo steps find curves by Curve::Id: the deleted curves' changes are skipped
            ShowImage(graphicsView);
            RefreshCurves();

            //sort out output objects
            for (int i = 0; i < outputObjectsCount; i++)
                for (int j = 0; j < outputObjects[i]->CurveComponents.count(); j++)
                    outputObjects[i]->CurveComponents[j] = ToCurves[outputObjects[i]->CurveComponents[j]];

            CleanseOutputObjects();
        }
    }
}

void MainWindow::on_CurveMoveUp_pressed()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    CommandStep undoStep(this, QStringLiteral("Move curve up"));
    //Move selected curve up
    CurvesTreeWidget->setUpdatesEnabled(false);
    if ((CurvesTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE curve");
    else
    {
        for (int i = 0;  i < curveCount; i++)
        {
            if ((curves[i]->widgetitem) != nullptr)
                if ((curves[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = CurvesTreeWidget->itemAbove(curves[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < curveCount; j++)
                            if ((curves[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = curves[i]->ListOrder;
                                QTreeWidgetItem *temp2 = curves[i]->widgetitem;
                                curves[i]->ListOrder = curves[j]->ListOrder;
                                curves[i]->widgetitem = curves[j]->widgetitem;

                                curves[j]->ListOrder = temp;
                                curves[j]->widgetitem = temp2;

                                CurvesTreeWidget->setFocus(Qt::OtherFocusReason);
                                curves[i]->widgetitem->setSelected(true);
                                curves[j]->widgetitem->setSelected(false);
                                CurvesTreeWidget->scrollToItem(curves[j]->widgetitem);
                                RefreshOneCurveItem(curves[i]->widgetitem, i);
                                RefreshOneCurveItem(curves[j]->widgetitem, j);
                                CurvesTreeWidget->setUpdatesEnabled(true);
                                return;

                            }
                }
        }
    }
    CurvesTreeWidget->setUpdatesEnabled(true);
    RefreshCurves(); //added later to get graying to work - possibly some of the above now not needed?
}

void MainWindow::on_CurveMoveDown_pressed()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    CommandStep undoStep(this, QStringLiteral("Move curve down"));
    CurvesTreeWidget->setUpdatesEnabled(false);

    if ((CurvesTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE curve");
    else
    {
        for (int i = 0;  i < curveCount; i++)
        {
            if ((curves[i]->widgetitem) != nullptr)
                if ((curves[i]->widgetitem)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = CurvesTreeWidget->itemBelow(curves[i]->widgetitem);
                    if (search)
                        for (int j = 0;  j < curveCount; j++)
                            if ((curves[j]->widgetitem) == search)
                            {
                                //found it
                                int temp = curves[i]->ListOrder;
                                QTreeWidgetItem *temp2 = curves[i]->widgetitem;
                                curves[i]->ListOrder = curves[j]->ListOrder;
                                curves[i]->widgetitem = curves[j]->widgetitem;

                                curves[j]->ListOrder = temp;
                                curves[j]->widgetitem = temp2;

                                //now do it in the widget
                                CurvesTreeWidget->setFocus(Qt::OtherFocusReason);
                                curves[i]->widgetitem->setSelected(true);
                                curves[j]->widgetitem->setSelected(false);
                                CurvesTreeWidget->scrollToItem(curves[j]->widgetitem);
                                RefreshOneCurveItem(curves[i]->widgetitem, i);
                                RefreshOneCurveItem(curves[j]->widgetitem, j);
                                CurvesTreeWidget->setUpdatesEnabled(true);
                                return;
                            }
                }
        }
    }
    CurvesTreeWidget->setUpdatesEnabled(true);
}

void MainWindow::CurveCopy(int fromfile)
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems();
    if (selitems.count() == 0) Message("No curves selected to copy");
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
            if (selitems.contains(curve->widgetitem)
                    && curve->AutomaticallyInterpolated)
            {
                if (destinationSlices.count() != 1)
                {
                    Message(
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
                    Message(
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
                if ((curves[j]->widgetitem) == selitems[i])   //found a selected curve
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
                                if (!RecalculateAutomatedCurve(j))
                                {
                                    Message(
                                        "Could not recalculate the "
                                        "automatic curve after copying");
                                    return;
                                }
                            }
                            if (curves[j]->Segment != 0) requireProject()->setFileDirty(k, true);

                        }
                }
            }
        }
        ShowImage(graphicsView);
    }
    requireProject()->setCurvesDirty(true);

    RefreshCurves();
}

void MainWindow::on_actionCopyCurvesFromPrevious_triggered()
{
    if (requireProject()->currentFile() == 0) Message("This is the first slice image in the dataset");
    else CurveCopy(requireProject()->currentFile() - 1);
    //ResetUndo();
    RefreshCurves();
}

void MainWindow::on_actionCopyCurvesFromNext_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    if (requireProject()->currentFile() == slices.files.count() - 1) Message("This is the last slice image in the dataset");
    else CurveCopy(requireProject()->currentFile() + 1);
    //ResetUndo();
    RefreshCurves();
}

void MainWindow::on_actionCopyCurvesToCurrent_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems();
    QList <QListWidgetItem *> selslices = SliceSelectorList->selectedItems();
    if (selslices.count() != 1) Message("Select a single slice to copy curves from");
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
            if (!selitems.contains(curve->widgetitem)
                    || !curve->AutomaticallyInterpolated)
            {
                continue;
            }
            const int sourceStored = sourceSlice * slices.zsparsity;
            const int destinationStored = requireProject()->currentFile() * slices.zsparsity;
            if (sourceSlice == requireProject()->currentFile())
            {
                Message("The curve source and destination are the same slice");
                return;
            }
            if (sourceStored < curve->AutomaticStartSlice
                    || sourceStored > curve->AutomaticEndSlice
                    || destinationStored < curve->AutomaticStartSlice
                    || destinationStored > curve->AutomaticEndSlice)
            {
                Message(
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
                if ((curves[j]->widgetitem) == selitems[i])   //found a selected curve
                {
                    for (int k = 0; k < slices.files.count(); k++)
                        if (SliceSelectorList->item(k)->isSelected() && k != requireProject()->currentFile())
                        {
                            //k is slice, c is curve
                            curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.clear();
                            curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.clear();
                            curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Fixed.clear();
                            for (int l = 0; l < curves[j]->SplinePoints[k * slices.zsparsity]->Count; l++)
                            {
                                curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.append(curves[j]->SplinePoints[k * slices.zsparsity]->X[l]);
                                curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Y.append(curves[j]->SplinePoints[k * slices.zsparsity]->Y[l]);
                            }
                            curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->Count = curves[j]->SplinePoints[requireProject()->currentFile() * slices.zsparsity]->X.count();
                            if (curves[j]->AutomaticallyInterpolated)
                            {
                                curves[j]
                                    ->SplinePoints[requireProject()->currentFile() * slices.zsparsity]
                                    ->Fixed.fill(
                                        char(1),
                                        curves[j]
                                        ->SplinePoints[requireProject()->currentFile() * slices.zsparsity]
                                        ->Count);
                                if (!RecalculateAutomatedCurve(j))
                                {
                                    Message(
                                        "Could not recalculate the "
                                        "automatic curve after copying");
                                    return;
                                }
                            }
                        }
                }
            }
        }
        ShowImage(graphicsView);
        requireProject()->setCurvesDirty(true);
        requireProject()->setCurvesUndoDirty(true);
        requireProject()->setFileDirty(requireProject()->currentFile(), true);
        RefreshCurves();
    }
}

void MainWindow::on_actionCopy_from_current_slice_to_selected_triggered()
{
    CurveCopy(requireProject()->currentFile());
    //ResetUndo();
    RefreshCurves();
}

void MainWindow::on_actionRemove_selected_curves_from_selected_slices_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems();
    for (Curve *curve : curves)
    {
        if (selitems.contains(curve->widgetitem)
                && curve->AutomaticallyInterpolated)
        {
            Message(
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
            if ((curves[j]->widgetitem) == selitems[i])   //found a selected curve
            {
                for (int k = 0; k < slices.files.count(); k++)
                    if (SliceSelectorList->item(k)->isSelected())   //and a selected slice
                    {
                        //k is slice, j is curve
                        curves[j]->SplinePoints[k * slices.zsparsity]->X.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Y.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Fixed.clear();
                        curves[j]->SplinePoints[k * slices.zsparsity]->Count = 0;
                        if (curves[j]->Segment != 0) requireProject()->setFileDirty(k, true);
                    }
            }
        }
    }
    //ResetUndo();
    ShowImage(graphicsView);
    RefreshCurves();
}

void MainWindow::on_actionResize_keeping_curve_shape_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();
    //this works on all selected slices
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems();
    if (selitems.count() == 0) Message ("No curves selected");
    else
    {
        for (Curve *curve : curves)
        {
            if (selitems.contains(curve->widgetitem)
                    && curve->AutomaticallyInterpolated)
            {
                Message(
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
                    if ((curves[j]->widgetitem) == selitems[i])   //found a selected curve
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
                                if (curves[j]->Segment != 0) requireProject()->setFileDirty(k, true);
                            }
                    }
                }
            }
            ShowImage(graphicsView);
            //ResetUndo();
        }
    }
}

void MainWindow::on_CurvesTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_CurvesTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

}

void MainWindow::on_actionGrey_out_curves_not_no_current_slice_triggered()
{
    RefreshCurves();
}

void MainWindow::on_actionInterpolate_over_selected_slices_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    const ProjectSlices slices = requireProject()->slices();

    //Interpolate selected curve(s) from first to last selected slice
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems();

    if (selitems.count() != 1) Message ("Select a single curve");
    else
    {
        int c = -1;
        for (int i = 0; i < curveCount; i++)
            if (curves[i]->widgetitem == selitems[0]) c = i;

        qDebug() << "0";
        if (c == -1) Error("Oops, didn't find the selected curve!");
        if (curves[c]->AutomaticallyInterpolated)
        {
            Message(
                "Manual interpolation is disabled for an "
                "automatically interpolated curve");
            return;
        }
        QList <QListWidgetItem *> selitems2 = SliceSelectorList->selectedItems();
        if (selitems2.count() < 2) Message ("Select at least two slices to interpolate between");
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
                Message("Nothing to interpolate!");
                return;
            }
            //loop through selected curves, check all
            if (curves[c]->SplinePoints[FirstFile]->Count != curves[c]->SplinePoints[LastFile]->Count) Message("Curve must have same number of points on first and last slices");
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
                        //qDebug()<<"Dirtying "<<i<<" Files(i) is "<<Files[i];
                        if (curves[c]->Segment != 0) requireProject()->setFileDirty(i / slices.zsparsity, true);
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

    ShowImage(graphicsView);
    RefreshCurves();
}

void MainWindow::on_actionExport_Curves_as_CSV_triggered()
{
    const QList<Curve *> curves = requireProject()->curves();
    QString filen = QFileDialog::getSaveFileName(
                        this,
                        "CSV file for curves output",
                        "",
                        "CSV files (*.csv)");

    if (filen.isNull()) return; //if nothing there, cancel

    QFile file(filen);
    if (!file.open(QIODevice::WriteOnly))
    {
        Message("Warning - can't open");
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
    const QList<Curve *> curves = requireProject()->curves();
    for (Curve *curve : curves)
    {
        if (curve->AutomaticallyInterpolated)
        {
            Message(
                "CSV curve import is disabled while any curve "
                "uses automatic interpolation");
            return;
        }
    }
    Message("This is an experimental bodge. Only use if the curves dataset you are importing has the same number of curves and the same number of tomograms");
    QString filen = QFileDialog::getOpenFileName(
                        this,
                        "CSV curves file",
                        "",
                        "CSV files (*.csv)");

    if (filen.isNull()) return; //if nothing there, cancel

    QFile file(filen);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("Warning - can't open");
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
