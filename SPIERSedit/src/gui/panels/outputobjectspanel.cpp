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
#include "app/logging.h"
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

/**
 *
 * The hotkeys an output object can have, as the key lists show them: no key (@p noKeyText) first, then A to Z
 * and 0 to 9.
 *
 **/
static QStringList keyChoices(const QString &noKeyText)
{
    QStringList choices;
    choices << noKeyText;
    for (char letter = 'A'; letter <= 'Z'; letter++) choices << QString(QChar(letter));
    for (char digit = '0'; digit <= '9'; digit++) choices << QString(QChar(digit));
    return choices;
}

/// The key a choice of keyChoices() stands for: OutputObject::NO_KEY for the no-key entry
static uchar keyFromChoice(const QString &choice)
{
    if (choice.length() != 1) return OutputObject::NO_KEY;
    return static_cast<uchar>(choice.at(0).toLatin1());
}

OutputObjectsPanel::OutputObjectsPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUi(this);

    //set up key combo for outputitems
    nextKey->clear();
    nextKey->addItems(keyChoices(QStringLiteral("[-]")));
    nextKey->setCurrentIndex(1);

    outputObjectsTreeWidget->headerItem()->setText(0, "Object Name");
    outputObjectsTreeWidget->headerItem()->setText(1, "Col");
    outputObjectsTreeWidget->headerItem()->setText(2, "Key");
    outputObjectsTreeWidget->headerItem()->setText(3, "Fidelity");
    outputObjectsTreeWidget->headerItem()->setText(4, "");
    outputObjectsTreeWidget->headerItem()->setText(5, "Merge");
    outputObjectsTreeWidget->header()->setSectionsMovable(false);
    outputObjectsTreeWidget->header()->setSectionResizeMode(QHeaderView::Fixed);
    NameColumnFitter::install(outputObjectsTreeWidget, 0); // the names take the spare width
    directCurves->setVisible(false);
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
    return m_items.value(outputObjects[index]->id, nullptr);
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
    outputObjectsTreeWidget->setColumnWidth(1, 28);
    outputObjectsTreeWidget->resizeColumnToContents(0);
    outputObjectsTreeWidget->setColumnWidth(2, 32);
    outputObjectsTreeWidget->setColumnWidth(3, 56);
    outputObjectsTreeWidget->setColumnWidth(4, 20);
    outputObjectsTreeWidget->setColumnWidth(5, 64);
    outputObjectsTreeWidget->setUniformRowHeights(true);
}

void OutputObjectsPanel::beginRegroupMode()
{
    m_regroupMode = true;
    outputObjectsTreeWidget->setCursor(Qt::PointingHandCursor);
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
    if (outputObjects[i]->merge) return true;
    if (outputObjects[i]->parent == -1) return false;
    else return isMerged(outputObjects[i]->parent);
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
    QLabel *test = new ColourSwatchLabel(QColor(project->outputObjects()[i]->colour[0], project->outputObjects()[i]->colour[1], project->outputObjects()[i]->colour[2]));

    outputObjectsTreeWidget->setItemWidget (item, 1, test);

    QString keyString(QChar(project->outputObjects()[i]->key));
    if (project->outputObjects()[i]->key == OutputObject::NO_KEY) keyString = "[-]";

    QString resampleString;
    QTextStream rs(&resampleString);
    //if (OutputObjects[i]->Resample==100) ResampleSt="None"; else
    rs << project->outputObjects()[i]->resample << "%";

    item->setText(0, project->outputObjects()[i]->name);
    item->setText(2, keyString);
    item->setText(3, resampleString);

    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (project->outputObjects()[i]->show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    outputObjectsTreeWidget->setItemWidget (item, 4, show);

    show = new QLabel();
    if (isMerged(i)) show->setPixmap(QPixmap(":/icons/merged.bmp"));
    else show->setPixmap(QPixmap(":/icons/not_merged.bmp"));
    outputObjectsTreeWidget->setItemWidget (item, 5, show);

    // A component the project does not have (a damaged or hand-edited .spe) is named by its number, not looked up
    auto componentName = [](const auto &list, int index) -> QString
    {
        if (index < 0 || index >= list.count()) return QStringLiteral("%1 (not in this project)").arg(index);
        return list[index]->name;
    };
    QString text = project->outputObjects()[i]->name + " components:";
    for (int j = 0; j < project->outputObjects()[i]->componentMasks.count(); j++)
        text += "\nMask: " + componentName(maskSettings, project->outputObjects()[i]->componentMasks[j]);
    for (int j = 0; j < project->outputObjects()[i]->componentSegments.count(); j++)
    {
        text += "\nSegment: " + componentName(segments, project->outputObjects()[i]->componentSegments[j]);
    }
    for (int j = 0; j < project->outputObjects()[i]->curveComponents.count(); j++)
        text += "\nCurve: " + componentName(curves, project->outputObjects()[i]->curveComponents[j]);

    item->setToolTip(0, text);

    if (project->outputObjects()[i]->isGroup) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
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
            if (project->outputObjects()[j]->listOrder < lowestval && usedflags[j] == false && project->outputObjects()[j]->parent == parent)
            {
                lowestval = project->outputObjects()[j]->listOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;

        if (lowestindex >= 0)
        {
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
            if (parent == -1) outputObjectsTreeWidget->addTopLevelItem(item);
            else this->item(parent)->addChild(item);

            refreshItem(item, i);
            if (selflags[i]) item->setSelected(true);
            m_items[project->outputObjects()[i]->id] = item; //store pointer
            if (project->outputObjects()[i]->isGroup) drawChildren(selflags, i);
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
        outputObjectsTreeWidget->clear();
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
            if (project->outputObjects()[i]->parent != -1)
            {
                if (project->outputObjects()[i]->parent < 0 || project->outputObjects()[i]->parent >= project->outputObjectsCount() ) flag = true;
                else
                {
                    if (project->outputObjects()[project->outputObjects()[i]->parent]->isGroup == false) flag = true;
                }
            }
            //flag is true - delete object
            if (flag)
            {
                qCDebug(lcGui) << "Output Object " << i << " (" << project->outputObjects()[i]->name << ") is incorrectly parented, and will be deleted";

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {

                    if (project->outputObjects()[j]->parent == i) project->outputObjects()[j]->parent = -1; //if anything has THIS as parent, put in root
                    if (project->outputObjects()[j]->parent > i) project->outputObjects()[j]->parent--; //reduce parent ID by 1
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

    outputObjectsTreeWidget->setUpdatesEnabled(false);
    //first record selected
    for (int i = 0; i < project->outputObjectsCount(); i++)
    {

        bool sf;
        sf = false;
        if (item(i))
        {

            if (item(i)->isSelected()) sf = true;
            if (item(i)->isExpanded()) project->outputObjects()[i]->expanded = true;
            else project->outputObjects()[i]->expanded = false;
        }
        selflags.append(sf);
    }
    outputObjectsTreeWidget->clear();
    m_items.clear(); //the rows are gone
    drawChildren(selflags, -1); //start by drawing root children

    for (int i = 0; i < project->outputObjectsCount(); i++)
    {
        if (item(i))
        {
            if (project->outputObjects()[i]->expanded) item(i)->setExpanded(true);
            else item(i)->setExpanded(false);
        }
    }

    outputObjectsTreeWidget->resizeColumnToContents(0);
    outputObjectsTreeWidget->setUpdatesEnabled(true);
    guiState().setRebuildingLists(false);
    on_outputObjectsTreeWidget_itemSelectionChanged();

    return;
}

void OutputObjectsPanel::on_outputObjectsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    if (guiState().listPressIsDoubleClick(item, column))
    {
        on_outputObjectsTreeWidget_itemDoubleClicked(item, column);
        return;
    }

}

void OutputObjectsPanel::on_outputObjectsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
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
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, project->outputObjects()[i]->name);

                if (temp != "") project->outputObjects()[i]->name = temp;
                refreshObject(i);
                outputObjectsTreeWidget->resizeColumnToContents(0);
            }

            if (column == 1)   //Colour
            {
                QColor newcol;
                newcol = QColorDialog::getColor(QColor(project->outputObjects()[i]->colour[0], project->outputObjects()[i]->colour[1], project->outputObjects()[i]->colour[2]));
                if (newcol.isValid())
                {
                    project->outputObjects()[i]->colour[0] = newcol.red();
                    project->outputObjects()[i]->colour[1] = newcol.green();
                    project->outputObjects()[i]->colour[2] = newcol.blue();
                }
                refreshObject(i);
            }

            if (column == 3)   //resample
            {
                bool ok;
                int newresample = QInputDialog::getInt(this, tr("Resample value"),
                                                       "", project->outputObjects()[i]->resample, 0, 100, 1, &ok);
                if (ok) project->outputObjects()[i]->resample = newresample;
                refreshObject(i);
            }

            if (column == 2)   //Key
            {
                const QStringList items = keyChoices(QStringLiteral("[None]"));

                bool ok;

                const int current = qMax(0, items.indexOf(QString(QChar(project->outputObjects()[i]->key))));

                QString chosenKey = QInputDialog::getItem(this, tr("Shortcut Key"),
                                                          "", items, current, false, &ok);
                if (ok && !chosenKey.isEmpty()) project->outputObjects()[i]->key = keyFromChoice(chosenKey);
                refreshObject(i);

            }

            if (column == 4)   //show
            {
                project->outputObjects()[i]->show = !project->outputObjects()[i]->show;

                //Complex filedirty issue
                if (project->outputObjects()[i]->show == true)
                    for (int x = 0; x < slices.files.count(); x++)
                        if (project->outputObjects()[i]->exportedSlices.isEmpty()) project->setFileDirty(x, true);

                refreshObject(i);

                // Rebuild 3D preview if in Output mode
                if (m_window->previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode)
                    m_window->previewWidget3D->rebuildAll();
            }

            if (column == 5)   //merge
            {
                if (project->outputObjects()[i]->isGroup)
                {
                    project->outputObjects()[i]->merge = !project->outputObjects()[i]->merge;
                    project->resetFilesDirty();
                }
                else
                {
                    if (project->outputObjects()[i]->parent != -1)
                    {
                        QString message = "Merge this group together?";
                        if (project->outputObjects()[project->outputObjects()[i]->parent]->merge) message = "Un-merge this group?";
                        if (QMessageBox::question(this, "Merge Output Objects", message, QMessageBox::Yes | QMessageBox::No)
                                == QMessageBox::Yes)
                        {
                            project->outputObjects()[project->outputObjects()[i]->parent]->merge = !project->outputObjects()[project->outputObjects()[i]->parent]->merge;
                            project->resetFilesDirty();
                        }
                    }
                    else showMessageBox("You can only merge a group");
                }
                refresh(); //refresh the whole thing
            }
        }
    guiState().listDoubleClickTimer().restart();
}

void OutputObjectsPanel::on_outputObjectsTreeWidget_expanded(QModelIndex index)
{
    Q_UNUSED(index);
    outputObjectsTreeWidget->resizeColumnToContents(0);
}

void OutputObjectsPanel::on_outputObjectNew_clicked()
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

    QList <QTreeWidgetItem *> selitems = outputObjectsTreeWidget->selectedItems();
    if (selitems.count() == 1)
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (item(i) == selitems[0])
                if (project->outputObjects()[i]->isGroup) parent = i;

    OutputObject *o = new OutputObject(*project, "");
    int count = 0;
    QString qname = "";
    QString name;
    int cflag = false;
    // do the curves
    if (directCurves->isChecked())
    {
        for (int i = 0; i < curveCount; i++)
        {
            if (m_window->curvesPanel->item(i)->isSelected())
            {
                o->curveComponents.append(i);
                qname = curves[i]->name + " ";
                count++;
                cflag = true;
            }
        }
    }

    QString sname = "";
    for (int i = 0; i < segmentCount; i++)
        if (m_window->segmentsPanel->item(i)->isSelected() || (segmentCount == 1 && cflag == false))
        {
            o->componentSegments.append(i);
            count++;
            if (sname == "") sname = " (" + segments[i]->name + ")";
            else sname = " (Multiple Segs)";
        }

    if (count == 0)
    {
        showMessageBox("Select one or more segments");
        delete o;
        return;
    }


    count = 0;
    for (int j = 0; j <= maxUsedMask; j++)
    {
        if (m_window->masksPanel->item(j)->isSelected())
        {
            //this combo is in
            o->componentMasks.append(j);
            if (segmentCount == 1) name = maskSettings[j]->name;
            else name = maskSettings[j]->name + sname;
            count++;
        }
    }

    if (count == 0 && cflag == false)
    {
        showMessageBox("Select one or more masks");
        delete o;
        return;
    }

    if (count > 1)
    {
        name = "Object ";
        QTextStream t(&name);
        t << project->outputObjects().count();
    }
    o->name = qname + name;
    o->key = keyFromChoice(nextKey->currentText());
    o->resample = outputObjectResample->value();
    o->parent = parent;

    //work out a colour
    int r = 0, g = 0, b = 0, countc = 0;

    //average of all curves and masks
    for (int i = 0; i < o->componentMasks.count(); i++)
    {
        r += maskSettings[o->componentMasks[i]]->foreColour[0];
        g += maskSettings[o->componentMasks[i]]->foreColour[1];
        b += maskSettings[o->componentMasks[i]]->foreColour[2];
        countc++;
    }
    for (int i = 0; i < o->curveComponents.count(); i++)
    {
        r += curves[o->curveComponents[i]]->colour[0];
        g += curves[o->curveComponents[i]]->colour[1];
        b += curves[o->curveComponents[i]]->colour[2];
        countc++;
    }

    if (o->componentSegments.count() > 1)   //also include segs if more than one
    {
        for (int i = 0; i < o->componentSegments.count(); i++)
        {
            r += segments[o->componentSegments[i]]->colour[0];
            g += segments[o->componentSegments[i]]->colour[1];
            b += segments[o->componentSegments[i]]->colour[2];
            countc++;
        }
    }
    r /= countc;
    g /= countc;
    b /= countc;

    o->colour[0] = r;
    o->colour[1] = g;
    o->colour[2] = b;

    int max = -1;
    for (int i = 0; i < project->outputObjectsCount(); i++)
        if (project->outputObjects()[i]->listOrder > max) max = project->outputObjects()[i]->listOrder;

    o->listOrder = max + 1;
    project->addOutputObject(o);
    project->adjustOutputObjectsCount(1);

    project->resetFilesDirty();

    refresh();
    if (nextKey->currentIndex() != 0) nextKey->setCurrentIndex(nextKey->currentIndex() + 1);

}

void OutputObjectsPanel::on_outputObjectGroup_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Group output objects"));
    QList <QTreeWidgetItem *> selected = outputObjectsTreeWidget->selectedItems();
    int oldparent = -2;
    bool flag = false;
    if (selected.count() == 0) showMessageBox("Select objects to group");
    else
    {
        //OK, do grouping
        for (int i = 0; i < selected.count(); i++)
            for (int j = 0; j < project->outputObjectsCount(); j++)
                if (item(j) == selected[i])
                {
                    if (oldparent == -2) oldparent = project->outputObjects()[j]->parent;
                    if (oldparent != project->outputObjects()[j]->parent) flag = true; //this will have to be root level
                    project->outputObjects()[j]->parent = project->outputObjectsCount(); //reparents if necessary of course
                }

        OutputObject *o = new OutputObject(*project, "Group");
        o->key = keyFromChoice(nextKey->currentText());
        o->resample = outputObjectResample->value();
        o->isGroup = true;
        if (flag) o->parent = -1;
        else o->parent = oldparent;
        int max = -1;
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (project->outputObjects()[i]->listOrder > max) max = project->outputObjects()[i]->listOrder;

        o->listOrder = max + 1;
        project->addOutputObject(o);
        project->adjustOutputObjectsCount(1);

        project->resetFilesDirty(); //need in case one of objects in group was in a merged group previously
        refresh();
    }

}

void OutputObjectsPanel::on_outputObjectDelete_clicked()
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
                if (project->outputObjects()[i]->isGroup == true && item(i)->isExpanded() == false)
                {
                    //unexpanded group - if there are any unselected in here we want to ask if they should be deleted too
                    for (int j = 0; j < project->outputObjectsCount(); j++)
                        if (project->outputObjects()[j]->parent == i)
                        {
                            if (item(j))
                                if (item(j)->isSelected() == false)
                                    flag = true;
                        }
                }

                if (flag)
                {
                    if (QMessageBox::question(this, "Delete Output Objects", "Delete objects within group " + project->outputObjects()[i]->name + "?", QMessageBox::Yes | QMessageBox::No)
                            == QMessageBox::Yes)
                        //Yes, delete them - simply select them
                        for (int j = 0; j < project->outputObjectsCount(); j++)
                            if (project->outputObjects()[j]->parent == i)
                                if (item(j)) item(j)->setSelected(true);
                }

                //will be deleting this one, so reduce all parents indices that will be affected by 1
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {

                    if (project->outputObjects()[j]->parent == i) project->outputObjects()[j]->parent = project->outputObjects()[i]->parent;
                    if (project->outputObjects()[j]->parent > i) project->outputObjects()[j]->parent--;
                }

                delete project->takeOutputObjectAt(i); //will be deleted
                project->adjustOutputObjectsCount(-1);

                goto restart;
            }
    }

    refresh();
}

void OutputObjectsPanel::on_outputObjectUp_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move output object up"));
    const int outputObjectsCount = project->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = outputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) showMessageBox("Select a single item to move up");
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
                    if ((project->outputObjects()[j]->listOrder) > highestval && (project->outputObjects()[j]->listOrder) < project->outputObjects()[i]->listOrder
                            && (project->outputObjects()[j]->parent) == (project->outputObjects()[i]->parent))
                    {
                        highestval = project->outputObjects()[j]->listOrder;
                        highindex = j;
                    }
                }

                if (highindex >= 0)
                {
                    //do the swap
                    int temp = project->outputObjects()[highindex]->listOrder;
                    project->outputObjects()[highindex]->listOrder = project->outputObjects()[i]->listOrder;
                    project->outputObjects()[i]->listOrder = temp;
                }
            }
        }
    }
    refresh();
}

void OutputObjectsPanel::on_outputObjectDown_clicked()
{
    const ProjectPtr project = requireProject();
    CommandStep undoStep(m_window, QStringLiteral("Move output object down"));
    const int outputObjectsCount = project->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = outputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) showMessageBox("Select a single item to move down");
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
                    if ((project->outputObjects()[j]->listOrder) < lowestval && (project->outputObjects()[j]->listOrder) > project->outputObjects()[i]->listOrder
                            && (project->outputObjects()[j]->parent) == (project->outputObjects()[i]->parent))
                    {
                        lowestval = project->outputObjects()[j]->listOrder;
                        lowestindex = j;
                    }
                }

                if (lowestindex >= 0)
                {
                    //do the swap
                    int temp = project->outputObjects()[lowestindex]->listOrder;
                    project->outputObjects()[lowestindex]->listOrder = project->outputObjects()[i]->listOrder;
                    project->outputObjects()[i]->listOrder = temp;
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

void OutputObjectsPanel::on_outputObjectsTreeWidget_itemSelectionChanged()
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
            if (item(i)->isSelected() && project->outputObjects()[i]->isGroup && !project->outputObjects()[i]->tempSelected)
            {
                //move all to this group
                for (int j = 0; j < project->outputObjectsCount(); j++)
                {
                    if  (project->outputObjects()[j]->tempSelected)
                    {
                        project->outputObjects()[j]->parent = i;
                        count++;
                    }
                }

            }
        }
        if (count > 0)
        {
            m_regroupMode = false;
            outputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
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
                outputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
            }
        }
    }

    //do the underlining trick
    for (int i = 0; i < outputObjectsTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    outputObjectsTreeWidget->topLevelItem(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        underlineChildren(t);
    }

    //and the selection stuff
    QList <QTreeWidgetItem *> t = outputObjectsTreeWidget->selectedItems();
    if (t.count() == 1)
    {
        for (int i = 0; i < project->outputObjectsCount(); i++)
            if (item(i) == t[0])
            {
                //single selection - alter selections of other stuff
                guiState().setNoSelectionUpdate(true); //stops selections changing the working mask

                // A component the project does not have has no row (item() gives null): it is skipped
                auto select = [](QTreeWidgetItem *row)
                {
                    if (row) row->setSelected(true);
                };
                for (int j = 0; j <= maxUsedMask; j++) if (m_window->masksPanel->item(j)) m_window->masksPanel->item(j)->setSelected(false);
                for (int j = 0; j < project->outputObjects()[i]->componentMasks.count(); j++)
                    select(m_window->masksPanel->item(project->outputObjects()[i]->componentMasks[j]));

                for (int j = 0; j < segmentCount; j++) if (m_window->segmentsPanel->item(j)) m_window->segmentsPanel->item(j)->setSelected(false);
                for (int j = 0; j < project->outputObjects()[i]->componentSegments.count(); j++)
                    select(m_window->segmentsPanel->item(project->outputObjects()[i]->componentSegments[j]));


                for (int j = 0; j < curveCount; j++)
                {
                    if (m_window->curvesPanel->item(j)) m_window->curvesPanel->item(j)->setSelected(false);
                }
                for (int j = 0; j < project->outputObjects()[i]->curveComponents.count(); j++)
                    select(m_window->curvesPanel->item(project->outputObjects()[i]->curveComponents[j]));

                guiState().setNoSelectionUpdate(false);

            }
    }
}

void OutputObjectsPanel::endRegroupMode()
{
    if (!m_regroupMode) return;
    m_regroupMode = false;
    outputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
}
