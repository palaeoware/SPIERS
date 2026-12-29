/**
 * @file
 * Source: The Curves panel: the list of curves and its buttons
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

#include "gui/panels/curvespanel.h"
#include "gui/mainwindow/commandstep.h"
#include "gui/widgets/namecolumnfitter.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "project/curve.h"
#include "processing/display.h"
#include "gui/views/sliceimage.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "gui/dialogs/selectsegmentdialog.h"
#include "undo/undo.h"

#include <QColorDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextStream>

CurvesPanel::CurvesPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);

    CurvesTreeWidget->headerItem()->setText(0, "Curve Name");
    CurvesTreeWidget->headerItem()->setText(1, "Col.");
    CurvesTreeWidget->headerItem()->setText(2, "Mode");
    CurvesTreeWidget->headerItem()->setText(3, "Segment");
    CurvesTreeWidget->headerItem()->setText(4, "Start");
    CurvesTreeWidget->headerItem()->setText(5, "End");
    CurvesTreeWidget->headerItem()->setText(6, "Auto");
    CurvesTreeWidget->header()->setSectionsMovable(false);
    CurvesTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    NameColumnFitter::install(CurvesTreeWidget, 0); // the names take the spare width
}

void CurvesPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

QTreeWidgetItem *CurvesPanel::item(int index) const
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    if (index < 0 || index >= curves.count()) return nullptr;
    return itemFor(curves[index]);
}

QTreeWidgetItem *CurvesPanel::itemFor(const Curve *curve) const
{
    return m_items.value(curve->Id, nullptr);
}

QList<int> CurvesPanel::selectedCurves() const
{
    const ProjectPtr project = requireProject();
    QList<int> selected;
    const int curveCount = project->curveCount();
    for (int i = 0; i < curveCount; i++)
    {
        QTreeWidgetItem *row = item(i);
        if (row != nullptr && row->isSelected()) selected.append(i);
    }
    return selected;
}

void CurvesPanel::forgetRows()
{
    m_items.clear();
}

void CurvesPanel::refreshCurve(int index)
{
    refreshItem(item(index), index);
}

void CurvesPanel::applyColumnWidths()
{
    CurvesTreeWidget->setColumnWidth(1, 28);
    CurvesTreeWidget->setColumnWidth(2, 20);
    CurvesTreeWidget->setUniformRowHeights(true);
    CurvesTreeWidget->setColumnWidth(4, 30);
    CurvesTreeWidget->setColumnWidth(5, 30);
    CurvesTreeWidget->setColumnWidth(6, CurvesTreeWidget->header()->sectionSizeHint(6)); // a tick: as wide as its heading
}

/**
 * @brief CurvesPanel::refreshItem
 * Refreshes the visual representation of a single curve item in the curves tree widget.
 * Updates color swatch, open/closed/filled state icon, and associated segment information.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the curve in the Curves array
 */
void CurvesPanel::refreshItem(QTreeWidgetItem *item, int i)
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<Segment *> segments = project->segments();
    const ProjectSlices slices = project->slices();
    /// Return early if index is out of range
    if (i < 0) return;
    /// Create color swatch for curve color
    QLabel *test = new ColourSwatchLabel(QColor(curves[i]->Colour[0], curves[i]->Colour[1], curves[i]->Colour[2]));

    CurvesTreeWidget->setItemWidget (item, 1, test);

    item->setText(0, curves[i]->Name);

    //Grey out name if appropriate
    if (m_window->actionGrey_out_curves_not_no_current_slice->isChecked())
    {
        if (curves[i]->SplinePoints[project->currentFile()]->Count == 0)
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
 * @brief CurvesPanel::refresh
 * Completely refreshes the curves tree widget display. Rebuilds all curve items,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void CurvesPanel::refresh()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    /// An empty curve model must also empty the view.  In particular, this
    /// removes the stale final row after the last curve is deleted.
    if (curveCount <= 0 || curves.empty())
    {
        guiState().setRebuildingLists(true);
        CurvesTreeWidget->clear();
        m_items.clear(); //the rows are gone; a fresh project reuses the Ids
        project->setSelectedCurve(-1);
        guiState().setRebuildingLists(false);
        return;
    }

    guiState().setRebuildingLists(true);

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
        if (item(i))
        {
            if (item(i)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    //qDebug()<<"RC3";
    CurvesTreeWidget->clear();
    m_items.clear(); //the rows are gone; a fresh project reuses the Ids
    QTreeWidgetItem *row;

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
        row = new QTreeWidgetItem(strings);

        row->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        CurvesTreeWidget->addTopLevelItem(row);

        refreshItem(row, i);
        //create colours, BG first

        if (selflags[i]) row->setSelected(true);
        m_items[curves[i]->Id] = row; //store pointer

    }
    //qDebug()<<"RC5";
    CurvesTreeWidget->resizeColumnToContents(0);
    //qDebug()<<"RC5a";
    CurvesTreeWidget->resizeColumnToContents(3);
    //qDebug()<<"RC5b";
    CurvesTreeWidget->setUpdatesEnabled(true);
    //qDebug()<<"RC5c";

    //qDebug()<<"RC5d";
    guiState().setRebuildingLists(false);
    //qDebug()<<"RC5e";
    on_CurvesTreeWidget_itemSelectionChanged();
    //qDebug()<<"RC6f";

    return;
}

void CurvesPanel::on_CurvesTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    const ProjectSlices slices = project->slices();
    if (guiState().listDoubleClickTimer().elapsed() < 100) return; //avoid double calls
    for (int i = 0; i < curveCount; i++)
        if (item == this->item(i))   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Rename curve"), QStringLiteral("Recolour curve"),
                                                    QStringLiteral("Change curve shape"), QStringLiteral("Link curve to segment")
                                                   };
            CommandStep undoStep(m_window, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change curve"));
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
                if (curves[i]->Segment != 0) for (int j = 0; j < slices.files.count(); j++) if (curves[i]->SplinePoints[j * slices.zsparsity]->Count > 0) project->setFileDirty(j, true);
            }

            if (column == 0)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, curves[i]->Name);

                if (temp != "") curves[i]->Name = temp;
                m_window->outputObjectsPanel->refresh();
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
                    for (int j = 0; j < slices.files.count(); j++) if (curves[i]->SplinePoints[j * slices.zsparsity]->Count > 0) project->setFileDirty(j, true);

                }
            }

            refreshCurve(i);
            CurvesTreeWidget->resizeColumnToContents(0);
            ShowImage(m_window->graphicsView);
        }
    guiState().listDoubleClickTimer().restart();
}

void CurvesPanel::on_CurvesTreeWidget_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    //qDebug()<<"ISC1";
    if (guiState().rebuildingLists()) return;
    //qDebug()<<"ISC2";
    QList <QTreeWidgetItem *> selitems = CurvesTreeWidget->selectedItems ();
    //qDebug()<<"ISC3";
    if (selitems.count() != 1) project->setSelectedCurve(-1);
    else
    {
        for (int i = 0; i < curveCount; i++)
            if (selitems[0] == item(i))   //found it
            {
                project->setSelectedCurve(i);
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
    ShowImage(m_window->graphicsView);
    //qDebug()<<"ISC6";
}

void CurvesPanel::on_Curve_Add_pressed()
{
    const ProjectPtr project = requireProject();
    //New Curve
    //Creates a new curve and adds it to the list
    //Will need to (a) Create  structure and add it to list
    //(b) redraw docker
    CommandStep undoStep(m_window, QStringLiteral("Add curve"));

    QString s;
    QTextStream(&s) << "Curve " << project->curveCount() + 1;
    Curve *c = new Curve(*project, s);
    //qDebug()<<"H1";
    project->addCurve(c);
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

    project->adjustCurveCount(1);

    //qDebug()<<"H4";
    m_items[c->Id] = item; //store pointer
    refreshItem(item, project->curveCount() - 1);
    //qDebug()<<"H5";
    refresh();
    //qDebug()<<"H6";
    ShowImage(m_window->graphicsView);
    //qDebug()<<"H7";
}

void CurvesPanel::on_CurveDelete_pressed()
{
    const ProjectPtr project = requireProject();
    const QList<OutputObject *> outputObjects = project->outputObjects();
    const int outputObjectsCount = project->outputObjectsCount();
    const QList<int> list = selectedCurves();

    if (list.count() == project->curveCount()) project->setSelectedCurve(-1);
    if (list.count() > 0)
    {
        QString mstring;
        if (list.count() == 1) mstring = "this curve";
        else mstring = "these curves";
        if (QMessageBox::question(this, "Delete Curves", "This will remove " + mstring + " and delete all associated points - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Ok)
        {
            // One undo step: the curves, their points and the output objects (which may lose objects left empty)
            CommandStep undoStep(m_window, list.count() == 1 ? QStringLiteral("Delete curve") : QStringLiteral("Delete curves"));
            //now do actual removal. Complex as need to keep indices working properly

            //First - work out a  conversion table.
            QList <int> ToCurves;
            int ToCurvePos = 0;

            //get conversion table
            for (int i = 0; i < project->curveCount(); i++)
            {
                if (list.indexOf(i) < 0) //this is NOT one of the deleting ones
                    ToCurves.append(ToCurvePos++);
                else
                    ToCurves.append(-1);//means delete
            }

            //OK, should now have correct conversion list

            //fix selectedcurve
            if (project->selectedCurve() >= 0) if (ToCurves[project->selectedCurve()] == -1) project->setSelectedCurve(0);

            //Now hack apart the actual list - move pointers as above

            //Shuffle the list back and drop the dead ones in one step, then delete them
            //(outside the Project lock: a segment-linked curve marks its slices changed)
            const int oldCurveCount = project->curveCount();
            QList<Curve *> deadCurves;
            project->withCurves([&list, &ToCurves, &deadCurves, oldCurveCount](QList<Curve *> &curves)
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
            for (const Curve *curve : std::as_const(deadCurves)) curve->markSegmentSlicesChanged(project.data());
            qDeleteAll(deadCurves);

            project->adjustCurveCount(-list.count());

            //the undo steps find curves by Curve::Id: the deleted curves' changes are skipped
            ShowImage(m_window->graphicsView);
            refresh();

            //sort out output objects
            for (int i = 0; i < outputObjectsCount; i++)
                for (int j = 0; j < outputObjects[i]->CurveComponents.count(); j++)
                    outputObjects[i]->CurveComponents[j] = ToCurves[outputObjects[i]->CurveComponents[j]];

            m_window->CleanseOutputObjects();
        }
    }
}

void CurvesPanel::on_CurveMoveUp_pressed()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    CommandStep undoStep(m_window, QStringLiteral("Move curve up"));
    //Move selected curve up
    CurvesTreeWidget->setUpdatesEnabled(false);
    if ((CurvesTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE curve");
    else
    {
        for (int i = 0;  i < curveCount; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = CurvesTreeWidget->itemAbove(item(i));
                    if (search)
                        for (int j = 0;  j < curveCount; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = curves[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                curves[i]->ListOrder = curves[j]->ListOrder;
                                m_items[curves[i]->Id] = item(j);

                                curves[j]->ListOrder = temp;
                                m_items[curves[j]->Id] = temp2;

                                CurvesTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                CurvesTreeWidget->scrollToItem(item(j));
                                refreshCurve(i);
                                refreshCurve(j);
                                CurvesTreeWidget->setUpdatesEnabled(true);
                                return;

                            }
                }
        }
    }
    CurvesTreeWidget->setUpdatesEnabled(true);
    refresh(); //added later to get graying to work - possibly some of the above now not needed?
}

void CurvesPanel::on_CurveMoveDown_pressed()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const int curveCount = project->curveCount();
    CommandStep undoStep(m_window, QStringLiteral("Move curve down"));
    CurvesTreeWidget->setUpdatesEnabled(false);

    if ((CurvesTreeWidget->selectedItems()).count() != 1)
        Message("Select a SINGLE curve");
    else
    {
        for (int i = 0;  i < curveCount; i++)
        {
            if (item(i) != nullptr)
                if (item(i)->isSelected())
                {
                    //found selected
                    //swap with one above in list
                    QTreeWidgetItem *search = CurvesTreeWidget->itemBelow(item(i));
                    if (search)
                        for (int j = 0;  j < curveCount; j++)
                            if (item(j) == search)
                            {
                                //found it
                                int temp = curves[i]->ListOrder;
                                QTreeWidgetItem *temp2 = item(i);
                                curves[i]->ListOrder = curves[j]->ListOrder;
                                m_items[curves[i]->Id] = item(j);

                                curves[j]->ListOrder = temp;
                                m_items[curves[j]->Id] = temp2;

                                //now do it in the widget
                                CurvesTreeWidget->setFocus(Qt::OtherFocusReason);
                                item(i)->setSelected(true);
                                item(j)->setSelected(false);
                                CurvesTreeWidget->scrollToItem(item(j));
                                refreshCurve(i);
                                refreshCurve(j);
                                CurvesTreeWidget->setUpdatesEnabled(true);
                                return;
                            }
                }
        }
    }
    CurvesTreeWidget->setUpdatesEnabled(true);
}

void CurvesPanel::on_CurvesTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_CurvesTreeWidget_itemDoubleClicked(item, column);
        return;
    }

}
