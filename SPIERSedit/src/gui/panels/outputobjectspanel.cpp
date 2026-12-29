/**
 * @file
 * Source: The Output panel's Objects tab: the list of output objects and its buttons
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

#include "gui/panels/outputobjectspanel.h"
#include "gui/mainwindow/commandstep.h"
#include "gui/widgets/namecolumnfitter.h"
#include "../../../../SPIERScommon/src/colourswatchlabel.h"
#include "../../../../SPIERScommon/src/customstyletheme.h"
#include "project/curve.h"
#include "gui/panels/curvespanel.h"
#include "processing/display.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/mask.h"
#include "gui/panels/maskspanel.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "gui/panels/segmentspanel.h"
#include "undo/undo.h"

#include <QColorDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QTimer>

OutputObjectsPanel::OutputObjectsPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);

    //set up key combo for outputitems
    QStringList items;
    items << "[-]" << "A" << "B" << "C" << "D" << "E" << "F" << "G" << "H" << "I" << "J" << "K" << "L" << "M" << "N" << "O" << "P" << "Q" << "R" << "S" << "T" << "U" << "V" << "W" << "X" << "Y" << "Z";
    items << "0" << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";

    NextKey->clear();
    NextKey->addItems(items);
    NextKey->setCurrentIndex(1);

    OutputObjectsTreeWidget->headerItem()->setText(0, "Object Name");
    OutputObjectsTreeWidget->headerItem()->setText(1, "Col");
    OutputObjectsTreeWidget->headerItem()->setText(2, "Key");
    OutputObjectsTreeWidget->headerItem()->setText(3, "Fidelity");
    OutputObjectsTreeWidget->headerItem()->setText(4, "");
    OutputObjectsTreeWidget->headerItem()->setText(5, "Merge");
    OutputObjectsTreeWidget->header()->setSectionsMovable(false);
    OutputObjectsTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    NameColumnFitter::install(OutputObjectsTreeWidget, 0); // the names take the spare width
    DirectCurves->setVisible(false);
}

void OutputObjectsPanel::setMainWindow(MainWindow *window)
{
    m_window = window;
}

QTreeWidgetItem *OutputObjectsPanel::item(int index) const
{
    const ProjectPtr project = requireProject();
    const QList<OutputObject *> outputObjects = project->outputObjects();
    if (index < 0 || index >= outputObjects.count()) return nullptr;
    return m_items.value(outputObjects[index]->Id, nullptr);
}

void OutputObjectsPanel::forgetRows()
{
    m_items.clear();
}

void OutputObjectsPanel::refreshObject(int index)
{
    refreshItem(item(index), index);
}

void OutputObjectsPanel::applyColumnWidths()
{
    OutputObjectsTreeWidget->setColumnWidth(1, 28);
    OutputObjectsTreeWidget->resizeColumnToContents(0);
    OutputObjectsTreeWidget->setColumnWidth(2, 32);
    OutputObjectsTreeWidget->setColumnWidth(3, 56);
    OutputObjectsTreeWidget->setColumnWidth(4, 20);
    OutputObjectsTreeWidget->setColumnWidth(5, 64);
    OutputObjectsTreeWidget->setUniformRowHeights(true);
}

void OutputObjectsPanel::beginRegroupMode()
{
    m_regroupMode = true;
    OutputObjectsTreeWidget->setCursor(Qt::PointingHandCursor);
}

/**
 * @brief OutputObjectsPanel::isMerged
 * Recursively checks if an output object is marked as merged or has a merged parent.
 * @param i  Index of the output object in the OutputObjects array
 * @return   True if the object or any of its parents is marked as merged
 */
bool OutputObjectsPanel::isMerged(int i)
{
    const ProjectPtr project = requireProject();
    const QList<OutputObject *> outputObjects = project->outputObjects();
    if (outputObjects[i]->Merge) return true;
    if (outputObjects[i]->Parent == -1) return false;
    else return isMerged(outputObjects[i]->Parent);
}

/**
 * @brief OutputObjectsPanel::refreshItem
 * Refreshes the visual representation of a single output object item in the tree widget.
 * Updates color swatch, key display, resample percentage, visibility icon, and merge state.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the output object in the OutputObjects array
 */
void OutputObjectsPanel::refreshItem(QTreeWidgetItem *item, int i)
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<Mask *> maskSettings = project->maskSettings();
    const QList<Segment *> segments = project->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    QLabel *test = new ColourSwatchLabel(QColor(project->outputObjects()[i]->Colour[0], project->outputObjects()[i]->Colour[1], project->outputObjects()[i]->Colour[2]));

    OutputObjectsTreeWidget->setItemWidget (item, 1, test);

    QString KeySt(QChar(project->outputObjects()[i]->Key));
    if (project->outputObjects()[i]->Key == 0) KeySt = "[-]";

    QString ResampleSt;
    QTextStream rs(&ResampleSt);
    //if (OutputObjects[i]->Resample==100) ResampleSt="None"; else
    rs << project->outputObjects()[i]->Resample << "%";

    item->setText(0, project->outputObjects()[i]->Name);
    item->setText(2, KeySt);
    item->setText(3, ResampleSt);

    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (project->outputObjects()[i]->Show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    OutputObjectsTreeWidget->setItemWidget (item, 4, show);

    show = new QLabel();
    if (isMerged(i)) show->setPixmap(QPixmap(":/icons/merged.bmp"));
    else show->setPixmap(QPixmap(":/icons/not_merged.bmp"));
    OutputObjectsTreeWidget->setItemWidget (item, 5, show);

    QString text = project->outputObjects()[i]->Name + " components:";
    for (int j = 0; j < project->outputObjects()[i]->ComponentMasks.count(); j++)
        text += "\nMask: " + maskSettings[project->outputObjects()[i]->ComponentMasks[j]]->Name;
    for (int j = 0; j < project->outputObjects()[i]->ComponentSegments.count(); j++)
    {
        text += "\nSegment: " + segments[project->outputObjects()[i]->ComponentSegments[j]]->Name;
    }
    for (int j = 0; j < project->outputObjects()[i]->CurveComponents.count(); j++)
        text += "\nCurve: " + curves[project->outputObjects()[i]->CurveComponents[j]]->Name;

    item->setToolTip(0, text);

    if (project->outputObjects()[i]->IsGroup) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
}

void OutputObjectsPanel::drawChildren( QList <bool> selflags, int parent)
{
    const ProjectPtr project = requireProject();
    const int outputObjectsCount = project->outputObjectsCount();
    QTreeWidgetItem *item;


    //first find lowest listorder...
    QList <bool> usedflags;
    for (int i = 0; i < outputObjectsCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < outputObjectsCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < outputObjectsCount; j++)
        {
            if (project->outputObjects()[j]->ListOrder < lowestval && usedflags[j] == false && project->outputObjects()[j]->Parent == parent)
            {
                lowestval = project->outputObjects()[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;

        if (lowestindex >= 0)
        {
            //qDebug()<<"Adding for index"<<i<<" Name "<<OutputObjects[i]->Name;
            usedflags[i] = true;


            QStringList strings;
            strings.append("");
            strings.append("");
            strings.append("");
            strings.append("");
            strings.append("");
            strings.append("");
            item = new QTreeWidgetItem(strings);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            if (parent == -1) OutputObjectsTreeWidget->addTopLevelItem(item);
            else this->item(parent)->addChild(item);

            refreshItem(item, i);
            if (selflags[i]) item->setSelected(true);
            m_items[project->outputObjects()[i]->Id] = item; //store pointer
            if (project->outputObjects()[i]->IsGroup) drawChildren(selflags, i);
        }
    }
}

/**
 * @brief OutputObjectsPanel::refresh
 * Completely refreshes the output objects tree widget display. Rebuilds all output objects
 * including hierarchical parent-child relationships and groups. Preserves selection state.
 */
void OutputObjectsPanel::refresh()
{
    const ProjectPtr project = requireProject();
    /// Guard against calls with no active dataset
    if (project->outputObjectsCount() <= 0 || project->outputObjects().empty())
    {
        OutputObjectsTreeWidget->clear();
        m_items.clear(); //the rows are gone
        return;
    }

    /// Look for objects whose parent is not a group. They are spurious - delete them
    bool flag;

    do
    {
        flag = false;
        for (int i = 0; i < project->outputObjectsCount(); i++)
        {
            /// Skip null entries
            if (!project->outputObjects()[i])
                continue;
            if (project->outputObjects()[i]->Parent != -1)
            {
                if (project->outputObjects()[i]->Parent < 0 || project->outputObjects()[i]->Parent >= project->outputObjectsCount() ) flag = true;
                else
                {
                    if (project->outputObjects()[project->outputObjects()[i]->Parent]->IsGroup == false) flag = true;
                }
            }
            //flag is true - delete object
            if (flag)
            {
                qDebug() << "Output Object " << i << " (" << project->outputObjects()[i]->Name << ") is incorrectly parented, and will be deleted";

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {

                    if (project->outputObjects()[j]->Parent == i) project->outputObjects()[j]->Parent = -1; //if anything has THIS as parent, put in root
                    if (project->outputObjects()[j]->Parent > i) project->outputObjects()[j]->Parent--; //reduce parent ID by 1
                }

                delete project->takeOutputObjectAt(i); //will be deleted
                project->adjustOutputObjectsCount(-1);
                break;
            }
        }
    }
    while (flag == true);   //Restart loop if we found one!


    guiState().setRebuildingLists(true);
    QList <bool> selflags;

    OutputObjectsTreeWidget->setUpdatesEnabled(false);
    //first record selected
    for (int i = 0; i < project->outputObjectsCount(); i++)
    {

        bool sf;
        sf = false;
        if (item(i))
        {

            if (item(i)->isSelected()) sf = true;
            if (item(i)->isExpanded()) project->outputObjects()[i]->Expanded = true;
            else project->outputObjects()[i]->Expanded = false;
        }
        selflags.append(sf);
    }
    OutputObjectsTreeWidget->clear();
    m_items.clear(); //the rows are gone
    drawChildren(selflags, -1); //start by drawing root children

    for (int i = 0; i < project->outputObjectsCount(); i++)
    {
        if (item(i))
        {
            if (project->outputObjects()[i]->Expanded) item(i)->setExpanded(true);
            else item(i)->setExpanded(false);
        }
    }

    OutputObjectsTreeWidget->resizeColumnToContents(0);
    OutputObjectsTreeWidget->setUpdatesEnabled(true);
    guiState().setRebuildingLists(false);
    on_OutputObjectsTreeWidget_itemSelectionChanged();

    /*
     for (int i=0; i<project->outputObjectsCount(); i++)
    {   qDebug()<<"Output object"<<i<<" WI="<<item(i)<<" Name"<<project->outputObjects()[i]->Name;
        //if (OutputObjects[i]->widgetitem==0)
        {
            qDebug()<<project->outputObjects()[i]->Resample;
            qDebug()<<project->outputObjects()[i]->ListOrder;
            qDebug()<<project->outputObjects()[i]->IsGroup;
            qDebug()<<project->outputObjects()[i]->Parent;
            qDebug()<<project->outputObjects()[i]->Key;
            qDebug()<<project->outputObjects()[i]->Show;
            qDebug()<<project->outputObjects()[i]->Merge;
            qDebug()<<project->outputObjects()[i]->Expanded;
            qDebug()<<project->outputObjects()[i]->ComponentMasks.count();
            qDebug()<<project->outputObjects()[i]->ComponentSegments.count();
            qDebug()<<project->outputObjects()[i]->CurveComponents.count();
        }
    }
    */
    return;
}

void OutputObjectsPanel::on_OutputObjectsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_OutputObjectsTreeWidget_itemDoubleClicked(item, column);
        return;
    }

}

void OutputObjectsPanel::on_OutputObjectsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const ProjectPtr project = requireProject();
    const int outputObjectsCount = project->outputObjectsCount();
    const ProjectSlices slices = project->slices();
    if (guiState().listDoubleClickTimer().elapsed() < 100) return; //avoid double calls
    for (int i = 0; i < outputObjectsCount; i++)
        if (item == this->item(i))   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Rename output object"), QStringLiteral("Recolour output object"),
                                                    QStringLiteral("Set output object key"), QStringLiteral("Set output object resample"),
                                                    QStringLiteral("Show or hide output object"), QStringLiteral("Merge output objects")
                                                   };
            CommandStep undoStep(m_window, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change output object"));
            if (column == 0)   //Name
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, project->outputObjects()[i]->Name);

                if (temp != "") project->outputObjects()[i]->Name = temp;
                refreshObject(i);
                OutputObjectsTreeWidget->resizeColumnToContents(0);
            }

            if (column == 1)   //Colour
            {
                QColor newcol;
                newcol = QColorDialog::getColor(QColor(project->outputObjects()[i]->Colour[0], project->outputObjects()[i]->Colour[1], project->outputObjects()[i]->Colour[2]));
                if (newcol.isValid())
                {
                    project->outputObjects()[i]->Colour[0] = newcol.red();
                    project->outputObjects()[i]->Colour[1] = newcol.green();
                    project->outputObjects()[i]->Colour[2] = newcol.blue();
                }
                refreshObject(i);
            }

            if (column == 3)   //resample
            {
                bool ok;
                int newresample = QInputDialog::getInt(this, tr("Resample value"),
                                                       "", project->outputObjects()[i]->Resample, 0, 100, 1, &ok);
                if (ok) project->outputObjects()[i]->Resample = newresample;
                refreshObject(i);
            }

            if (column == 2)   //Key
            {
                QStringList items;
                items << "[None]" << "A" << "B" << "C" << "D" << "E" << "F" << "G" << "H" << "I" << "J" << "K" << "L" << "M" << "N" << "O" << "P" << "Q" << "R" << "S" << "T" << "U" << "V" << "W" << "X" << "Y" << "Z";
                items << "0" << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";

                bool ok;

                int asc = project->outputObjects()[i]->Key;
                if (asc >= 65 && asc <= 90) asc -= 64;
                else if (asc >= 48 && asc <= 57) asc -= 21;

                QString item = QInputDialog::getItem(this, tr("Shortcut Key"),
                                                     "", items, asc, false, &ok);
                if (ok && !item.isEmpty())
                {
                    if (item == "[None]") project->outputObjects()[i]->Key = 0;
                    else project->outputObjects()[i]->Key = static_cast<int>(item.toLatin1()[0]);
                }
                refreshObject(i);

            }

            if (column == 4)   //show
            {
                project->outputObjects()[i]->Show = !project->outputObjects()[i]->Show;

                //Complex filedirty issue
                if (project->outputObjects()[i]->Show == true)
                    for (int x = 0; x < slices.files.count(); x++)
                        if (project->outputObjects()[i]->Outputarray.isEmpty()) project->setFileDirty(x, true);

                refreshObject(i);

                // Rebuild 3D preview if in Output mode
                if (m_window->previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode)
                    m_window->previewWidget3D->rebuildAll();
            }

            if (column == 5)   //merge
            {
                if (project->outputObjects()[i]->IsGroup)
                {
                    project->outputObjects()[i]->Merge = !project->outputObjects()[i]->Merge;
                    ResetFilesDirty(*project);
                }
                else
                {
                    if (project->outputObjects()[i]->Parent != -1)
                    {
                        QString message = "Merge this group together?";
                        if (project->outputObjects()[project->outputObjects()[i]->Parent]->Merge) message = "Un-merge this group?";
                        if (QMessageBox::question(this, "Merge Output Objects", message, QMessageBox::Yes | QMessageBox::No)
                                == QMessageBox::Yes)
                        {
                            project->outputObjects()[project->outputObjects()[i]->Parent]->Merge = !project->outputObjects()[project->outputObjects()[i]->Parent]->Merge;
                            ResetFilesDirty(*project);
                        }
                    }
                    else Message("You can only merge a group");
                }
                refresh(); //refresh the whole thing
            }
        }
    guiState().listDoubleClickTimer().restart();
}

void OutputObjectsPanel::on_OutputObjectsTreeWidget_expanded(QModelIndex index)
{
    Q_UNUSED(index);
    OutputObjectsTreeWidget->resizeColumnToContents(0);
}

void OutputObjectsPanel::on_OutputObjectNew_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("New output object"));
    const QList<Curve *> curves = project->curves();
    const QList<Mask *> maskSettings = project->maskSettings();
    const QList<Segment *> segments = project->segments();
    const int maxUsedMask = project->maxUsedMask();
    const int curveCount = project->curveCount();
    const int segmentCount = project->segmentCount();
    //OK, add based on all the stuff selected

    //first - is this going in a group
    int parent = -1;

    QList <QTreeWidgetItem *> selitems = OutputObjectsTreeWidget->selectedItems();
    if (selitems.count() == 1)
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (item(i) == selitems[0])
                if (project->outputObjects()[i]->IsGroup) parent = i;

    OutputObject *o = new OutputObject(*project, "");
    int count = 0;
    QString qname = "";
    QString name;
    int cflag = false;
    // do the curves
    if (DirectCurves->isChecked())
    {
        for (int i = 0; i < curveCount; i++)
        {
            if (m_window->curvesPanel->item(i)->isSelected())
            {
                o->CurveComponents.append(i);
                qname = curves[i]->Name + " ";
                count++;
                cflag = true;
            }
        }
    }

    QString sname = "";
    for (int i = 0; i < segmentCount; i++)
        if (m_window->segmentsPanel->item(i)->isSelected() || (segmentCount == 1 && cflag == false))
        {
            o->ComponentSegments.append(i);
            count++;
            if (sname == "") sname = " (" + segments[i]->Name + ")";
            else sname = " (Multiple Segs)";
        }

    if (count == 0)
    {
        Message("Select one or more segments");
        delete o;
        return;
    }


    count = 0;
    for (int j = 0; j <= maxUsedMask; j++)
    {
        if (m_window->masksPanel->item(j)->isSelected())
        {
            //this combo is in
            o->ComponentMasks.append(j);
            if (segmentCount == 1) name = maskSettings[j]->Name;
            else name = maskSettings[j]->Name + sname;
            count++;
        }
    }

    if (count == 0 && cflag == false)
    {
        Message("Select one or more masks");
        delete o;
        return;
    }

    if (count > 1)
    {
        name = "Object ";
        QTextStream t(&name);
        t << project->outputObjects().count();
    }
    o->Name = qname + name;
    o->Key = static_cast<int>(NextKey->currentText().toLatin1()[0]);
    if (o->Key == 91) o->Key = 0;
    o->Resample = OutputObjectResample->value();
    o->Parent = parent;

    //work out a colour
    int r = 0, g = 0, b = 0, countc = 0;

    //average of all curves and masks
    for (int i = 0; i < o->ComponentMasks.count(); i++)
    {
        r += maskSettings[o->ComponentMasks[i]]->ForeColour[0];
        g += maskSettings[o->ComponentMasks[i]]->ForeColour[1];
        b += maskSettings[o->ComponentMasks[i]]->ForeColour[2];
        countc++;
    }
    for (int i = 0; i < o->CurveComponents.count(); i++)
    {
        r += curves[o->CurveComponents[i]]->Colour[0];
        g += curves[o->CurveComponents[i]]->Colour[1];
        b += curves[o->CurveComponents[i]]->Colour[2];
        countc++;
    }

    if (o->ComponentSegments.count() > 1)   //also include segs if more than one
    {
        for (int i = 0; i < o->ComponentSegments.count(); i++)
        {
            r += segments[o->ComponentSegments[i]]->Colour[0];
            g += segments[o->ComponentSegments[i]]->Colour[1];
            b += segments[o->ComponentSegments[i]]->Colour[2];
            countc++;
        }
    }
    r /= countc;
    g /= countc;
    b /= countc;

    o->Colour[0] = r;
    o->Colour[1] = g;
    o->Colour[2] = b;

    int max = -1;
    for (int i = 0; i < project->outputObjectsCount(); i++)
        if (project->outputObjects()[i]->ListOrder > max) max = project->outputObjects()[i]->ListOrder;

    o->ListOrder = max + 1;
    project->addOutputObject(o);
    project->adjustOutputObjectsCount(1);

    ResetFilesDirty(*project);

    refresh();
    if (NextKey->currentIndex() != 0) NextKey->setCurrentIndex(NextKey->currentIndex() + 1);

}

void OutputObjectsPanel::on_OutputObjectGroup_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Group output objects"));
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    int oldparent = -2;
    bool flag = false;
    if (selected.count() == 0) Message("Select objects to group");
    else
    {
        //OK, do grouping
        for (int i = 0; i < selected.count(); i++)
            for (int j = 0; j < project->outputObjectsCount(); j++)
                if (item(j) == selected[i])
                {
                    if (oldparent == -2) oldparent = project->outputObjects()[j]->Parent;
                    if (oldparent != project->outputObjects()[j]->Parent) flag = true; //this will have to be root level
                    project->outputObjects()[j]->Parent = project->outputObjectsCount(); //reparents if necessary of course
                }

        OutputObject *o = new OutputObject(*project, "Group");
        o->Key = static_cast<int>(NextKey->currentText().toLatin1()[0]);
        if (o->Key == 91) o->Key = 0;
        o->Resample = OutputObjectResample->value();
        o->IsGroup = true;
        if (flag) o->Parent = -1;
        else o->Parent = oldparent;
        int max = -1;
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (project->outputObjects()[i]->ListOrder > max) max = project->outputObjects()[i]->ListOrder;

        o->ListOrder = max + 1;
        project->addOutputObject(o);
        project->adjustOutputObjectsCount(1);

        ResetFilesDirty(*project); //need in case one of objects in group was in a merged group previously
        refresh();
    }

}

void OutputObjectsPanel::on_OutputObjectDelete_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Delete output objects"));
    QList <int> list;
restart:
    for (int i = 0; i < project->outputObjectsCount(); i++)
    {
        if (item(i))
            if (item(i)->isSelected())
            {
                bool flag = false;
                if (project->outputObjects()[i]->IsGroup == true && item(i)->isExpanded() == false)
                {
                    //unexpanded group - if there are any unselected in here we want to ask if they should be deleted too
                    for (int j = 0; j < project->outputObjectsCount(); j++)
                        if (project->outputObjects()[j]->Parent == i)
                        {
                            if (item(j))
                                if (item(j)->isSelected() == false)
                                    flag = true;
                        }
                }

                if (flag)
                {
                    if (QMessageBox::question(this, "Delete Output Objects", "Delete objects within group " + project->outputObjects()[i]->Name + "?", QMessageBox::Yes | QMessageBox::No)
                            == QMessageBox::Yes)
                        //Yes, delete them - simply select them
                        for (int j = 0; j < project->outputObjectsCount(); j++)
                            if (project->outputObjects()[j]->Parent == i)
                                if (item(j)) item(j)->setSelected(true);
                }

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {

                    if (project->outputObjects()[j]->Parent == i) project->outputObjects()[j]->Parent = project->outputObjects()[i]->Parent;
                    if (project->outputObjects()[j]->Parent > i) project->outputObjects()[j]->Parent--;
                }

                delete project->takeOutputObjectAt(i); //will be deleted
                project->adjustOutputObjectsCount(-1);

                goto restart;
            }
    }

    refresh();
}

void OutputObjectsPanel::on_OutputObjectUp_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move output object up"));
    const int outputObjectsCount = project->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) Message("Select a single item to move up");
    else
    {
        for (int i = 0; i < outputObjectsCount; i++)
        {
            if (item(i) == selected[0])
            {
                //i is now the correct index
                //find  one to swap with
                int highestval = -1;
                int highindex = -1;
                for (int j = 0; j < outputObjectsCount; j++)
                {
                    if ((project->outputObjects()[j]->ListOrder) > highestval && (project->outputObjects()[j]->ListOrder) < project->outputObjects()[i]->ListOrder
                            && (project->outputObjects()[j]->Parent) == (project->outputObjects()[i]->Parent))
                    {
                        highestval = project->outputObjects()[j]->ListOrder;
                        highindex = j;
                    }
                }

                if (highindex >= 0)
                {
                    //do the swap
                    int temp = project->outputObjects()[highindex]->ListOrder;
                    project->outputObjects()[highindex]->ListOrder = project->outputObjects()[i]->ListOrder;
                    project->outputObjects()[i]->ListOrder = temp;
                }
            }
        }
    }
    refresh();
}

void OutputObjectsPanel::on_OutputObjectDown_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move output object down"));
    const int outputObjectsCount = project->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) Message("Select a single item to move down");
    else
    {
        for (int i = 0; i < outputObjectsCount; i++)
        {
            if (item(i) == selected[0])
            {
                //i is now the correct index
                //find  one to swap with
                int lowestval = 9999999;
                int lowestindex = -1;
                for (int j = 0; j < outputObjectsCount; j++)
                {
                    if ((project->outputObjects()[j]->ListOrder) < lowestval && (project->outputObjects()[j]->ListOrder) > project->outputObjects()[i]->ListOrder
                            && (project->outputObjects()[j]->Parent) == (project->outputObjects()[i]->Parent))
                    {
                        lowestval = project->outputObjects()[j]->ListOrder;
                        lowestindex = j;
                    }
                }

                if (lowestindex >= 0)
                {
                    //do the swap
                    int temp = project->outputObjects()[lowestindex]->ListOrder;
                    project->outputObjects()[lowestindex]->ListOrder = project->outputObjects()[i]->ListOrder;
                    project->outputObjects()[i]->ListOrder = temp;
                }
            }
        }
    }
    refresh();
}

void OutputObjectsPanel::underlineChildren(QTreeWidgetItem *par)
{
    //do the underlining trick
    for (int i = 0; i < par->childCount(); i++)
    {
        QTreeWidgetItem *t =    par->child(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        underlineChildren(t);
    }
}

void OutputObjectsPanel::on_OutputObjectsTreeWidget_itemSelectionChanged()
{
    const ProjectPtr project = requireProject();
    const QList<Curve *> curves = project->curves();
    const QList<Mask *> maskSettings = project->maskSettings();
    const QList<Segment *> segments = project->segments();
    const int maxUsedMask = project->maxUsedMask();
    const int curveCount = project->curveCount();
    const int segmentCount = project->segmentCount();
    if (guiState().rebuildingLists()) return;
    //are we in the odd select mode?
    if (m_regroupMode)
    {
        CommandStep undoStep(m_window, QStringLiteral("Move output objects to group"));
        int count = 0;
        for (int i = 0; i < project->outputObjectsCount(); i++)
        {
            if (item(i)->isSelected() && project->outputObjects()[i]->IsGroup && !project->outputObjects()[i]->TempSelected)
            {
                //move all to this group
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {
                    if  (project->outputObjects()[j]->TempSelected)
                    {
                        project->outputObjects()[j]->Parent = i;
                        count++;
                    }
                }

            }
        }
        if (count > 0)
        {
            m_regroupMode = false;
            OutputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
            // Not now: rebuilding the tree inside its own selection change deletes the items (and their cell widgets)
            // Qt is still working on, which crashed now and then
            QTimer::singleShot(0, this, &OutputObjectsPanel::refresh);
        }
        else
        {
            if (QMessageBox::question(this, "Move Object to Group", "Select a group to move selected objects to, or click Cancel to abort", QMessageBox::Ok | QMessageBox::Cancel)
                    == QMessageBox::Cancel)
            {
                m_regroupMode = false;
                OutputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
            }
        }
    }

    //do the underlining trick
    for (int i = 0; i < OutputObjectsTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    OutputObjectsTreeWidget->topLevelItem(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        underlineChildren(t);
    }

    //and the selection stuff
    QList <QTreeWidgetItem *> t = OutputObjectsTreeWidget->selectedItems();
    if (t.count() == 1)
    {
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (item(i) == t[0])
            {
                //single selection - alter selections of other stuff
                guiState().setNoSelectionUpdate(true); //stops selections changing the working mask

                for (int j = 0; j <= maxUsedMask; j++) if (m_window->masksPanel->item(j)) m_window->masksPanel->item(j)->setSelected(false);
                for (int j = 0; j < project->outputObjects()[i]->ComponentMasks.count(); j++)
                    m_window->masksPanel->item(project->outputObjects()[i]->ComponentMasks[j])->setSelected(true);

                for (int j = 0; j < segmentCount; j++) if (m_window->segmentsPanel->item(j)) m_window->segmentsPanel->item(j)->setSelected(false);
                for (int j = 0; j < project->outputObjects()[i]->ComponentSegments.count(); j++)
                    m_window->segmentsPanel->item(project->outputObjects()[i]->ComponentSegments[j])->setSelected(true);


                for (int j = 0; j < curveCount; j++)
                {
                    if (m_window->curvesPanel->item(j)) m_window->curvesPanel->item(j)->setSelected(false);
                }
                for (int j = 0; j < project->outputObjects()[i]->CurveComponents.count(); j++)
                    m_window->curvesPanel->item(project->outputObjects()[i]->CurveComponents[j])->setSelected(true);

                guiState().setNoSelectionUpdate(false);

            }
    }
}

void OutputObjectsPanel::endRegroupMode()
{
    if (!m_regroupMode) return;
    m_regroupMode = false;
    OutputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
}
