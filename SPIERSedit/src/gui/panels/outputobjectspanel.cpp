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
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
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
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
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
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    QLabel *test = new ColourSwatchLabel(QColor(requireProject()->outputObjects()[i]->Colour[0], requireProject()->outputObjects()[i]->Colour[1], requireProject()->outputObjects()[i]->Colour[2]));

    OutputObjectsTreeWidget->setItemWidget (item, 1, test);

    QString KeySt(QChar(requireProject()->outputObjects()[i]->Key));
    if (requireProject()->outputObjects()[i]->Key == 0) KeySt = "[-]";

    QString ResampleSt;
    QTextStream rs(&ResampleSt);
    //if (OutputObjects[i]->Resample==100) ResampleSt="None"; else
    rs << requireProject()->outputObjects()[i]->Resample << "%";

    item->setText(0, requireProject()->outputObjects()[i]->Name);
    item->setText(2, KeySt);
    item->setText(3, ResampleSt);

    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (requireProject()->outputObjects()[i]->Show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    OutputObjectsTreeWidget->setItemWidget (item, 4, show);

    show = new QLabel();
    if (isMerged(i)) show->setPixmap(QPixmap(":/icons/merged.bmp"));
    else show->setPixmap(QPixmap(":/icons/not_merged.bmp"));
    OutputObjectsTreeWidget->setItemWidget (item, 5, show);

    QString text = requireProject()->outputObjects()[i]->Name + " components:";
    for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentMasks.count(); j++)
        text += "\nMask: " + maskSettings[requireProject()->outputObjects()[i]->ComponentMasks[j]]->Name;
    for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentSegments.count(); j++)
    {
        text += "\nSegment: " + segments[requireProject()->outputObjects()[i]->ComponentSegments[j]]->Name;
    }
    for (int j = 0; j < requireProject()->outputObjects()[i]->CurveComponents.count(); j++)
        text += "\nCurve: " + curves[requireProject()->outputObjects()[i]->CurveComponents[j]]->Name;

    item->setToolTip(0, text);

    if (requireProject()->outputObjects()[i]->IsGroup) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
}

void OutputObjectsPanel::drawChildren( QList <bool> selflags, int parent)
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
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
            if (requireProject()->outputObjects()[j]->ListOrder < lowestval && usedflags[j] == false && requireProject()->outputObjects()[j]->Parent == parent)
            {
                lowestval = requireProject()->outputObjects()[j]->ListOrder;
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
            m_items[requireProject()->outputObjects()[i]->Id] = item; //store pointer
            if (requireProject()->outputObjects()[i]->IsGroup) drawChildren(selflags, i);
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
    /// Guard against calls with no active dataset
    if (requireProject()->outputObjectsCount() <= 0 || requireProject()->outputObjects().empty())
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
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
        {
            /// Skip null entries
            if (!requireProject()->outputObjects()[i])
                continue;
            if (requireProject()->outputObjects()[i]->Parent != -1)
            {
                if (requireProject()->outputObjects()[i]->Parent < 0 || requireProject()->outputObjects()[i]->Parent >= requireProject()->outputObjectsCount() ) flag = true;
                else
                {
                    if (requireProject()->outputObjects()[requireProject()->outputObjects()[i]->Parent]->IsGroup == false) flag = true;
                }
            }
            //flag is true - delete object
            if (flag)
            {
                qDebug() << "Output Object " << i << " (" << requireProject()->outputObjects()[i]->Name << ") is incorrectly parented, and will be deleted";

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                {

                    if (requireProject()->outputObjects()[j]->Parent == i) requireProject()->outputObjects()[j]->Parent = -1; //if anything has THIS as parent, put in root
                    if (requireProject()->outputObjects()[j]->Parent > i) requireProject()->outputObjects()[j]->Parent--; //reduce parent ID by 1
                }

                delete requireProject()->takeOutputObjectAt(i); //will be deleted
                requireProject()->adjustOutputObjectsCount(-1);
                break;
            }
        }
    }
    while (flag == true);   //Restart loop if we found one!


    guiState().setRebuildingLists(true);
    QList <bool> selflags;

    OutputObjectsTreeWidget->setUpdatesEnabled(false);
    //first record selected
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {

        bool sf;
        sf = false;
        if (item(i))
        {

            if (item(i)->isSelected()) sf = true;
            if (item(i)->isExpanded()) requireProject()->outputObjects()[i]->Expanded = true;
            else requireProject()->outputObjects()[i]->Expanded = false;
        }
        selflags.append(sf);
    }
    OutputObjectsTreeWidget->clear();
    m_items.clear(); //the rows are gone
    drawChildren(selflags, -1); //start by drawing root children

    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (item(i))
        {
            if (requireProject()->outputObjects()[i]->Expanded) item(i)->setExpanded(true);
            else item(i)->setExpanded(false);
        }
    }

    OutputObjectsTreeWidget->resizeColumnToContents(0);
    OutputObjectsTreeWidget->setUpdatesEnabled(true);
    guiState().setRebuildingLists(false);
    on_OutputObjectsTreeWidget_itemSelectionChanged();

    /*
     for (int i=0; i<requireProject()->outputObjectsCount(); i++)
    {   qDebug()<<"Output object"<<i<<" WI="<<item(i)<<" Name"<<requireProject()->outputObjects()[i]->Name;
        //if (OutputObjects[i]->widgetitem==0)
        {
            qDebug()<<requireProject()->outputObjects()[i]->Resample;
            qDebug()<<requireProject()->outputObjects()[i]->ListOrder;
            qDebug()<<requireProject()->outputObjects()[i]->IsGroup;
            qDebug()<<requireProject()->outputObjects()[i]->Parent;
            qDebug()<<requireProject()->outputObjects()[i]->Key;
            qDebug()<<requireProject()->outputObjects()[i]->Show;
            qDebug()<<requireProject()->outputObjects()[i]->Merge;
            qDebug()<<requireProject()->outputObjects()[i]->Expanded;
            qDebug()<<requireProject()->outputObjects()[i]->ComponentMasks.count();
            qDebug()<<requireProject()->outputObjects()[i]->ComponentSegments.count();
            qDebug()<<requireProject()->outputObjects()[i]->CurveComponents.count();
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
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const ProjectSlices slices = requireProject()->slices();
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
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, requireProject()->outputObjects()[i]->Name);

                if (temp != "") requireProject()->outputObjects()[i]->Name = temp;
                refreshObject(i);
                OutputObjectsTreeWidget->resizeColumnToContents(0);
            }

            if (column == 1)   //Colour
            {
                QColor newcol;
                newcol = QColorDialog::getColor(QColor(requireProject()->outputObjects()[i]->Colour[0], requireProject()->outputObjects()[i]->Colour[1], requireProject()->outputObjects()[i]->Colour[2]));
                if (newcol.isValid())
                {
                    requireProject()->outputObjects()[i]->Colour[0] = newcol.red();
                    requireProject()->outputObjects()[i]->Colour[1] = newcol.green();
                    requireProject()->outputObjects()[i]->Colour[2] = newcol.blue();
                }
                refreshObject(i);
            }

            if (column == 3)   //resample
            {
                bool ok;
                int newresample = QInputDialog::getInt(this, tr("Resample value"),
                                                       "", requireProject()->outputObjects()[i]->Resample, 0, 100, 1, &ok);
                if (ok) requireProject()->outputObjects()[i]->Resample = newresample;
                refreshObject(i);
            }

            if (column == 2)   //Key
            {
                QStringList items;
                items << "[None]" << "A" << "B" << "C" << "D" << "E" << "F" << "G" << "H" << "I" << "J" << "K" << "L" << "M" << "N" << "O" << "P" << "Q" << "R" << "S" << "T" << "U" << "V" << "W" << "X" << "Y" << "Z";
                items << "0" << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";

                bool ok;

                int asc = requireProject()->outputObjects()[i]->Key;
                if (asc >= 65 && asc <= 90) asc -= 64;
                else if (asc >= 48 && asc <= 57) asc -= 21;

                QString item = QInputDialog::getItem(this, tr("Shortcut Key"),
                                                     "", items, asc, false, &ok);
                if (ok && !item.isEmpty())
                {
                    if (item == "[None]") requireProject()->outputObjects()[i]->Key = 0;
                    else requireProject()->outputObjects()[i]->Key = static_cast<int>(item.toLatin1()[0]);
                }
                refreshObject(i);

            }

            if (column == 4)   //show
            {
                requireProject()->outputObjects()[i]->Show = !requireProject()->outputObjects()[i]->Show;

                //Complex filedirty issue
                if (requireProject()->outputObjects()[i]->Show == true)
                    for (int x = 0; x < slices.files.count(); x++)
                        if (requireProject()->outputObjects()[i]->Outputarray.isEmpty()) requireProject()->setFileDirty(x, true);

                refreshObject(i);

                // Rebuild 3D preview if in Output mode
                if (m_window->previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode)
                    m_window->previewWidget3D->rebuildAll();
            }

            if (column == 5)   //merge
            {
                if (requireProject()->outputObjects()[i]->IsGroup)
                {
                    requireProject()->outputObjects()[i]->Merge = !requireProject()->outputObjects()[i]->Merge;
                    ResetFilesDirty(*requireProject());
                }
                else
                {
                    if (requireProject()->outputObjects()[i]->Parent != -1)
                    {
                        QString message = "Merge this group together?";
                        if (requireProject()->outputObjects()[requireProject()->outputObjects()[i]->Parent]->Merge) message = "Un-merge this group?";
                        if (QMessageBox::question(this, "Merge Output Objects", message, QMessageBox::Yes | QMessageBox::No)
                                == QMessageBox::Yes)
                        {
                            requireProject()->outputObjects()[requireProject()->outputObjects()[i]->Parent]->Merge = !requireProject()->outputObjects()[requireProject()->outputObjects()[i]->Parent]->Merge;
                            ResetFilesDirty(*requireProject());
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
    CommandStep undoStep(m_window, QStringLiteral("New output object"));
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    //OK, add based on all the stuff selected

    //first - is this going in a group
    int parent = -1;

    QList <QTreeWidgetItem *> selitems = OutputObjectsTreeWidget->selectedItems();
    if (selitems.count() == 1)
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
            if (item(i) == selitems[0])
                if (requireProject()->outputObjects()[i]->IsGroup) parent = i;

    OutputObject *o = new OutputObject(*requireProject(), "");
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
        t << requireProject()->outputObjects().count();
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
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
        if (requireProject()->outputObjects()[i]->ListOrder > max) max = requireProject()->outputObjects()[i]->ListOrder;

    o->ListOrder = max + 1;
    requireProject()->addOutputObject(o);
    requireProject()->adjustOutputObjectsCount(1);

    ResetFilesDirty(*requireProject());

    refresh();
    if (NextKey->currentIndex() != 0) NextKey->setCurrentIndex(NextKey->currentIndex() + 1);

}

void OutputObjectsPanel::on_OutputObjectGroup_clicked()
{
    CommandStep undoStep(m_window, QStringLiteral("Group output objects"));
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    int oldparent = -2;
    bool flag = false;
    if (selected.count() == 0) Message("Select objects to group");
    else
    {
        //OK, do grouping
        for (int i = 0; i < selected.count(); i++)
            for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                if (item(j) == selected[i])
                {
                    if (oldparent == -2) oldparent = requireProject()->outputObjects()[j]->Parent;
                    if (oldparent != requireProject()->outputObjects()[j]->Parent) flag = true; //this will have to be root level
                    requireProject()->outputObjects()[j]->Parent = requireProject()->outputObjectsCount(); //reparents if necessary of course
                }

        OutputObject *o = new OutputObject(*requireProject(), "Group");
        o->Key = static_cast<int>(NextKey->currentText().toLatin1()[0]);
        if (o->Key == 91) o->Key = 0;
        o->Resample = OutputObjectResample->value();
        o->IsGroup = true;
        if (flag) o->Parent = -1;
        else o->Parent = oldparent;
        int max = -1;
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
            if (requireProject()->outputObjects()[i]->ListOrder > max) max = requireProject()->outputObjects()[i]->ListOrder;

        o->ListOrder = max + 1;
        requireProject()->addOutputObject(o);
        requireProject()->adjustOutputObjectsCount(1);

        ResetFilesDirty(*requireProject()); //need in case one of objects in group was in a merged group previously
        refresh();
    }

}

void OutputObjectsPanel::on_OutputObjectDelete_clicked()
{
    CommandStep undoStep(m_window, QStringLiteral("Delete output objects"));
    QList <int> list;
restart:
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (item(i))
            if (item(i)->isSelected())
            {
                bool flag = false;
                if (requireProject()->outputObjects()[i]->IsGroup == true && item(i)->isExpanded() == false)
                {
                    //unexpanded group - if there are any unselected in here we want to ask if they should be deleted too
                    for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                        if (requireProject()->outputObjects()[j]->Parent == i)
                        {
                            if (item(j))
                                if (item(j)->isSelected() == false)
                                    flag = true;
                        }
                }

                if (flag)
                {
                    if (QMessageBox::question(this, "Delete Output Objects", "Delete objects within group " + requireProject()->outputObjects()[i]->Name + "?", QMessageBox::Yes | QMessageBox::No)
                            == QMessageBox::Yes)
                        //Yes, delete them - simply select them
                        for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                            if (requireProject()->outputObjects()[j]->Parent == i)
                                if (item(j)) item(j)->setSelected(true);
                }

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                {

                    if (requireProject()->outputObjects()[j]->Parent == i) requireProject()->outputObjects()[j]->Parent = requireProject()->outputObjects()[i]->Parent;
                    if (requireProject()->outputObjects()[j]->Parent > i) requireProject()->outputObjects()[j]->Parent--;
                }

                delete requireProject()->takeOutputObjectAt(i); //will be deleted
                requireProject()->adjustOutputObjectsCount(-1);

                goto restart;
            }
    }

    refresh();
}

void OutputObjectsPanel::on_OutputObjectUp_clicked()
{
    CommandStep undoStep(m_window, QStringLiteral("Move output object up"));
    const int outputObjectsCount = requireProject()->outputObjectsCount();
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
                    if ((requireProject()->outputObjects()[j]->ListOrder) > highestval && (requireProject()->outputObjects()[j]->ListOrder) < requireProject()->outputObjects()[i]->ListOrder
                            && (requireProject()->outputObjects()[j]->Parent) == (requireProject()->outputObjects()[i]->Parent))
                    {
                        highestval = requireProject()->outputObjects()[j]->ListOrder;
                        highindex = j;
                    }
                }

                if (highindex >= 0)
                {
                    //do the swap
                    int temp = requireProject()->outputObjects()[highindex]->ListOrder;
                    requireProject()->outputObjects()[highindex]->ListOrder = requireProject()->outputObjects()[i]->ListOrder;
                    requireProject()->outputObjects()[i]->ListOrder = temp;
                }
            }
        }
    }
    refresh();
}

void OutputObjectsPanel::on_OutputObjectDown_clicked()
{
    CommandStep undoStep(m_window, QStringLiteral("Move output object down"));
    const int outputObjectsCount = requireProject()->outputObjectsCount();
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
                    if ((requireProject()->outputObjects()[j]->ListOrder) < lowestval && (requireProject()->outputObjects()[j]->ListOrder) > requireProject()->outputObjects()[i]->ListOrder
                            && (requireProject()->outputObjects()[j]->Parent) == (requireProject()->outputObjects()[i]->Parent))
                    {
                        lowestval = requireProject()->outputObjects()[j]->ListOrder;
                        lowestindex = j;
                    }
                }

                if (lowestindex >= 0)
                {
                    //do the swap
                    int temp = requireProject()->outputObjects()[lowestindex]->ListOrder;
                    requireProject()->outputObjects()[lowestindex]->ListOrder = requireProject()->outputObjects()[i]->ListOrder;
                    requireProject()->outputObjects()[i]->ListOrder = temp;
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
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    if (guiState().rebuildingLists()) return;
    //are we in the odd select mode?
    if (m_regroupMode)
    {
        CommandStep undoStep(m_window, QStringLiteral("Move output objects to group"));
        int count = 0;
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
        {
            if (item(i)->isSelected() && requireProject()->outputObjects()[i]->IsGroup && !requireProject()->outputObjects()[i]->TempSelected)
            {
                //move all to this group
                for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                {
                    if  (requireProject()->outputObjects()[j]->TempSelected)
                    {
                        requireProject()->outputObjects()[j]->Parent = i;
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
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
            if (item(i) == t[0])
            {
                //single selection - alter selections of other stuff
                guiState().setNoSelectionUpdate(true); //stops selections changing the working mask

                for (int j = 0; j <= maxUsedMask; j++) if (m_window->masksPanel->item(j)) m_window->masksPanel->item(j)->setSelected(false);
                for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentMasks.count(); j++)
                    m_window->masksPanel->item(requireProject()->outputObjects()[i]->ComponentMasks[j])->setSelected(true);

                for (int j = 0; j < segmentCount; j++) if (m_window->segmentsPanel->item(j)) m_window->segmentsPanel->item(j)->setSelected(false);
                for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentSegments.count(); j++)
                    m_window->segmentsPanel->item(requireProject()->outputObjects()[i]->ComponentSegments[j])->setSelected(true);


                for (int j = 0; j < curveCount; j++)
                {
                    if (m_window->curvesPanel->item(j)) m_window->curvesPanel->item(j)->setSelected(false);
                }
                for (int j = 0; j < requireProject()->outputObjects()[i]->CurveComponents.count(); j++)
                    m_window->curvesPanel->item(requireProject()->outputObjects()[i]->CurveComponents[j])->setSelected(true);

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
