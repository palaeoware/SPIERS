/**
 * @file
 * Source: Main Window: output objects panel, output settings and export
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

#include "curve.h"
#include "mainwindow.h"
#include "../../SPIERScommon/src/colourswatchlabel.h"
#include "../../SPIERScommon/src/customstyletheme.h"
#include "display.h"
#include "exportdxf.h"
#include "exportspv.h"
#include "guistate.h"
#include "mask.h"
#include "outputobject.h"
#include "segment.h"
#include "slicewriter.h"
#include "undo.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QSignalBlocker>
#include <QTextStream>
#include <QTime>
#include <QTimer>

void MainWindow::on_Slices_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set slices per mm"), true);
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setSlicePerMM(value);
    if (guiState().active())
        for (int i = 0; i < slices.fileCount; i++)
            SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}

void MainWindow::on_Pixels_Per_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set pixels per mm"), true);
    requireProject()->setPixPerMM(value);
}

void MainWindow::on_Edge_Down_MM_valueChanged(double value)
{
    CommandStep undoStep(this, QStringLiteral("Set edge down"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewDown = value;
    });
}

void MainWindow::on_Edge_Left_MM_valueChanged(double value )
{
    CommandStep undoStep(this, QStringLiteral("Set edge left"), true);
    requireProject()->updateDisplaySettings([value](ProjectDisplaySettings &display)
    {
        display.skewLeft = value;
    });
}

void MainWindow::on_CheckMirror_toggled(bool checked)
{
    CommandStep undoStep(this, QStringLiteral("Mirror output"));
    ResetFilesDirty();
    requireProject()->updateOutputSettings([checked](ProjectOutputSettings &output)
    {
        output.mirroring = checked;
    });
}

void MainWindow::on_FirstFile_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set first output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.firstOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.firstOutputFile > output.lastOutputFile) LastFile->setValue(output.firstOutputFile + 1);
}

void MainWindow::on_LastFile_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set last output slice"), true);
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.lastOutputFile = value - 1;
    });
    const ProjectOutputSettings output = requireProject()->outputSettings();
    if (output.lastOutputFile < output.firstOutputFile) FirstFile->setValue(output.lastOutputFile + 1);
}

void MainWindow::on_DownsampleXY_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set XY downsampling"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.xyDownsample = value;
    });
}

void MainWindow::on_DownsampleZ_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set Z downsampling"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.zDownsample = value;
    });
}

void MainWindow::on_PixelSensitivity_valueChanged(int value)
{
    CommandStep undoStep(this, QStringLiteral("Set pixel sensitivity"), true);
    ResetFilesDirty();
    requireProject()->updateOutputSettings([value](ProjectOutputSettings &output)
    {
        output.pixelSensitivity = value;
    });
}

void MainWindow::ApplyUndoOutputSettings(const UndoEvent &event, bool after)
{
    if (!event.StoredOutputSettings) return;
    const UndoOutputSettings &settings = after ? event.OutputSettingsAfter : event.OutputSettingsBefore;
    const UndoOutputSettings current = CurrentOutputSettings();
    if (settings == current) return;
    requireProject()->setSlicePerMM(settings.slicePerMM);
    requireProject()->setPixPerMM(settings.pixPerMM);
    requireProject()->updateDisplaySettings([&settings](ProjectDisplaySettings &display)
    {
        display.skewDown = settings.skewDown;
        display.skewLeft = settings.skewLeft;
    });
    requireProject()->updateOutputSettings([&settings](ProjectOutputSettings &output)
    {
        output.mirroring = settings.mirroring;
        output.firstOutputFile = settings.firstOutputFile;
        output.lastOutputFile = settings.lastOutputFile;
        output.xyDownsample = settings.xyDownsample;
        output.zDownsample = settings.zDownsample;
        output.pixelSensitivity = settings.pixelSensitivity;
    });
    {
        // The controls show the values; blocked, so they make no step and change nothing more
        const QSignalBlocker slicesBlocker(Slices_Per_MM);
        const QSignalBlocker pixelsBlocker(Pixels_Per_MM);
        const QSignalBlocker downBlocker(Edge_Down_MM);
        const QSignalBlocker leftBlocker(Edge_Left_MM);
        const QSignalBlocker mirrorBlocker(CheckMirror);
        const QSignalBlocker firstBlocker(FirstFile);
        const QSignalBlocker lastBlocker(LastFile);
        const QSignalBlocker xyBlocker(DownsampleXY);
        const QSignalBlocker zBlocker(DownsampleZ);
        const QSignalBlocker sensitivityBlocker(PixelSensitivity);
        Slices_Per_MM->setValue(settings.slicePerMM);
        Pixels_Per_MM->setValue(settings.pixPerMM);
        Edge_Down_MM->setValue(settings.skewDown);
        Edge_Left_MM->setValue(settings.skewLeft);
        CheckMirror->setChecked(settings.mirroring);
        FirstFile->setValue(settings.firstOutputFile + 1);
        LastFile->setValue(settings.lastOutputFile + 1);
        DownsampleXY->setValue(settings.xyDownsample);
        DownsampleZ->setValue(settings.zDownsample);
        PixelSensitivity->setValue(settings.pixelSensitivity);
    }
    // What the controls' own handlers do
    if (settings.slicePerMM != current.slicePerMM && guiState().active())
    {
        const ProjectSlices slices = requireProject()->slices();
        for (int i = 0; i < slices.fileCount; i++) SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
    }
    if (settings.mirroring != current.mirroring || settings.xyDownsample != current.xyDownsample || settings.zDownsample != current.zDownsample
            || settings.pixelSensitivity != current.pixelSensitivity)
    {
        ResetFilesDirty();
    }
}

void MainWindow::EndOutputRegroupMode()
{
    if (!m_outputRegroupMode) return;
    m_outputRegroupMode = false;
    OutputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
}

void MainWindow::on_actionNew_Output_Object_triggered()
{
    on_OutputObjectNew_clicked();
}

void MainWindow::on_actionNew_Output_Object_Group_triggered()
{
    on_OutputObjectGroup_clicked();
}

void MainWindow::on_actionDelete_Output_Object_triggered()
{
    on_OutputObjectDelete_clicked();
}

/**
 * @brief MainWindow::AmIMerged
 * Recursively checks if an output object is marked as merged or has a merged parent.
 * @param i  Index of the output object in the OutputObjects array
 * @return   True if the object or any of its parents is marked as merged
 */
bool MainWindow::AmIMerged(int i)
{
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    if (outputObjects[i]->Merge) return true;
    if (outputObjects[i]->Parent == -1) return false;
    else return AmIMerged(outputObjects[i]->Parent);
}

/**
 * @brief MainWindow::RefreshOneOutputObjectItem
 * Refreshes the visual representation of a single output object item in the tree widget.
 * Updates color swatch, key display, resample percentage, visibility icon, and merge state.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the output object in the OutputObjects array
 */
void MainWindow::RefreshOneOutputObjectItem(QTreeWidgetItem *item, int i)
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
    if (AmIMerged(i)) show->setPixmap(QPixmap(":/icons/merged.bmp"));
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

void MainWindow::DrawOutputObjectChildren( QList <bool> selflags, int parent)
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
            else requireProject()->outputObjects()[parent]->widgetitem->addChild(item);

            RefreshOneOutputObjectItem(item, i);
            if (selflags[i]) item->setSelected(true);
            requireProject()->outputObjects()[i]->widgetitem = item; //store pointer
            if (requireProject()->outputObjects()[i]->IsGroup) DrawOutputObjectChildren(selflags, i);
        }
    }
}

/**
 * @brief MainWindow::RefreshOutputObjects
 * Completely refreshes the output objects tree widget display. Rebuilds all output objects
 * including hierarchical parent-child relationships and groups. Preserves selection state.
 */
void MainWindow::RefreshOutputObjects()
{
    /// Guard against calls with no active dataset
    if (requireProject()->outputObjectsCount() <= 0 || requireProject()->outputObjects().empty())
    {
        OutputObjectsTreeWidget->clear();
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


    m_rebuildingLists = true;
    QList <bool> selflags;

    OutputObjectsTreeWidget->setUpdatesEnabled(false);
    //first record selected
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {

        bool sf;
        sf = false;
        if (requireProject()->outputObjects()[i]->widgetitem)
        {

            if ((requireProject()->outputObjects()[i]->widgetitem)->isSelected()) sf = true;
            if ((requireProject()->outputObjects()[i]->widgetitem)->isExpanded()) requireProject()->outputObjects()[i]->Expanded = true;
            else requireProject()->outputObjects()[i]->Expanded = false;
        }
        selflags.append(sf);
    }
    OutputObjectsTreeWidget->clear();
    DrawOutputObjectChildren(selflags, -1); //start by drawing root children

    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (requireProject()->outputObjects()[i]->widgetitem)
        {
            if (requireProject()->outputObjects()[i]->Expanded) requireProject()->outputObjects()[i]->widgetitem->setExpanded(true);
            else requireProject()->outputObjects()[i]->widgetitem->setExpanded(false);
        }
    }

    OutputObjectsTreeWidget->resizeColumnToContents(0);
    OutputObjectsTreeWidget->setUpdatesEnabled(true);
    m_rebuildingLists = false;
    on_OutputObjectsTreeWidget_itemSelectionChanged();

    /*
     for (int i=0; i<requireProject()->outputObjectsCount(); i++)
    {   qDebug()<<"Output object"<<i<<" WI="<<requireProject()->outputObjects()[i]->widgetitem<<" Name"<<requireProject()->outputObjects()[i]->Name;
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

void MainWindow::on_OutputObjectsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_OutputObjectsTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

}

void MainWindow::on_OutputObjectsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const ProjectSlices slices = requireProject()->slices();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    for (int i = 0; i < outputObjectsCount; i++)
        if (item == requireProject()->outputObjects()[i]->widgetitem)   //found it
        {
            // One undo step (none if the dialog is cancelled or nothing changes)
            static const QStringList STEP_LABELS = {QStringLiteral("Rename output object"), QStringLiteral("Recolour output object"),
                                                    QStringLiteral("Set output object key"), QStringLiteral("Set output object resample"),
                                                    QStringLiteral("Show or hide output object"), QStringLiteral("Merge output objects")
                                                   };
            CommandStep undoStep(this, column >= 0 && column < STEP_LABELS.count() ? STEP_LABELS.at(column) : QStringLiteral("Change output object"));
            if (column == 0)   //Name
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, requireProject()->outputObjects()[i]->Name);

                if (temp != "") requireProject()->outputObjects()[i]->Name = temp;
                RefreshOneOutputObjectItem(requireProject()->outputObjects()[i]->widgetitem, i);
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
                RefreshOneOutputObjectItem(requireProject()->outputObjects()[i]->widgetitem, i);
            }

            if (column == 3)   //resample
            {
                bool ok;
                int newresample = QInputDialog::getInt(this, tr("Resample value"),
                                                       "", requireProject()->outputObjects()[i]->Resample, 0, 100, 1, &ok);
                if (ok) requireProject()->outputObjects()[i]->Resample = newresample;
                RefreshOneOutputObjectItem(requireProject()->outputObjects()[i]->widgetitem, i);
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
                RefreshOneOutputObjectItem(requireProject()->outputObjects()[i]->widgetitem, i);

            }

            if (column == 4)   //show
            {
                requireProject()->outputObjects()[i]->Show = !requireProject()->outputObjects()[i]->Show;

                //Complex filedirty issue
                if (requireProject()->outputObjects()[i]->Show == true)
                    for (int x = 0; x < slices.files.count(); x++)
                        if (requireProject()->outputObjects()[i]->Outputarray.isEmpty()) requireProject()->setFileDirty(x, true);

                RefreshOneOutputObjectItem(requireProject()->outputObjects()[i]->widgetitem, i);

                // Rebuild 3D preview if in Output mode
                if (previewWidget3D->renderMode() == PreviewWidget::RenderMode::OutputMode)
                    previewWidget3D->rebuildAll();
            }

            if (column == 5)   //merge
            {
                if (requireProject()->outputObjects()[i]->IsGroup)
                {
                    requireProject()->outputObjects()[i]->Merge = !requireProject()->outputObjects()[i]->Merge;
                    ResetFilesDirty();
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
                            ResetFilesDirty();
                        }
                    }
                    else Message("You can only merge a group");
                }
                RefreshOutputObjects(); //refresh the whole thing
            }
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_OutputObjectsTreeWidget_expanded(QModelIndex index)
{
    Q_UNUSED(index);
    OutputObjectsTreeWidget->resizeColumnToContents(0);
}

void MainWindow::on_OutputObjectNew_clicked()
{
    CommandStep undoStep(this, QStringLiteral("New output object"));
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
            if (requireProject()->outputObjects()[i]->widgetitem == selitems[0])
                if (requireProject()->outputObjects()[i]->IsGroup) parent = i;

    OutputObject *o = new OutputObject("");
    int count = 0;
    QString qname = "";
    QString name;
    int cflag = false;
    // do the curves
    if (DirectCurves->isChecked())
    {
        for (int i = 0; i < curveCount; i++)
        {
            if (curves[i]->widgetitem->isSelected())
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
        if (segments[i]->widgetitem->isSelected() || (segmentCount == 1 && cflag == false))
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
        if (maskSettings[j]->widgetitem->isSelected())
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

    ResetFilesDirty();

    RefreshOutputObjects();
    if (NextKey->currentIndex() != 0) NextKey->setCurrentIndex(NextKey->currentIndex() + 1);

}

void MainWindow::on_OutputObjectGroup_clicked()
{
    CommandStep undoStep(this, QStringLiteral("Group output objects"));
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    int oldparent = -2;
    bool flag = false;
    if (selected.count() == 0) Message("Select objects to group");
    else
    {
        //OK, do grouping
        for (int i = 0; i < selected.count(); i++)
            for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                if (requireProject()->outputObjects()[j]->widgetitem == selected[i])
                {
                    if (oldparent == -2) oldparent = requireProject()->outputObjects()[j]->Parent;
                    if (oldparent != requireProject()->outputObjects()[j]->Parent) flag = true; //this will have to be root level
                    requireProject()->outputObjects()[j]->Parent = requireProject()->outputObjectsCount(); //reparents if necessary of course
                }

        OutputObject *o = new OutputObject("Group");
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

        ResetFilesDirty(); //need in case one of objects in group was in a merged group previously
        RefreshOutputObjects();
    }

}

void MainWindow::on_OutputObjectDelete_clicked()
{
    CommandStep undoStep(this, QStringLiteral("Delete output objects"));
    QList <int> list;
restart:
    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (requireProject()->outputObjects()[i]->widgetitem)
            if (requireProject()->outputObjects()[i]->widgetitem->isSelected())
            {
                bool flag = false;
                if (requireProject()->outputObjects()[i]->IsGroup == true && requireProject()->outputObjects()[i]->widgetitem->isExpanded() == false)
                {
                    //unexpanded group - if there are any unselected in here we want to ask if they should be deleted too
                    for (int j = 0; j < requireProject()->outputObjectsCount(); j++)
                        if (requireProject()->outputObjects()[j]->Parent == i)
                        {
                            if (requireProject()->outputObjects()[j]->widgetitem)
                                if (requireProject()->outputObjects()[j]->widgetitem->isSelected() == false)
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
                                if (requireProject()->outputObjects()[j]->widgetitem) requireProject()->outputObjects()[j]->widgetitem->setSelected(true);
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

    RefreshOutputObjects();
}

void MainWindow::on_OutputObjectUp_clicked()
{
    CommandStep undoStep(this, QStringLiteral("Move output object up"));
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) Message("Select a single item to move up");
    else
    {
        for (int i = 0; i < outputObjectsCount; i++)
        {
            if (requireProject()->outputObjects()[i]->widgetitem == selected[0])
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
    RefreshOutputObjects();
}

void MainWindow::on_OutputObjectDown_clicked()
{
    CommandStep undoStep(this, QStringLiteral("Move output object down"));
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OutputObjectsTreeWidget->selectedItems();
    if (selected.count() != 1) Message("Select a single item to move down");
    else
    {
        for (int i = 0; i < outputObjectsCount; i++)
        {
            if (requireProject()->outputObjects()[i]->widgetitem == selected[0])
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
    RefreshOutputObjects();
}

void MainWindow::UnderlineOutputObjectChildren(QTreeWidgetItem *par)
{
    //do the underlining trick
    for (int i = 0; i < par->childCount(); i++)
    {
        QTreeWidgetItem *t =    par->child(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        UnderlineOutputObjectChildren(t);
    }
}

void MainWindow::on_OutputObjectsTreeWidget_itemSelectionChanged()
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    if (m_rebuildingLists) return;
    //are we in the odd select mode?
    if (m_outputRegroupMode)
    {
        CommandStep undoStep(this, QStringLiteral("Move output objects to group"));
        int count = 0;
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
        {
            if (requireProject()->outputObjects()[i]->widgetitem->isSelected() && requireProject()->outputObjects()[i]->IsGroup && !requireProject()->outputObjects()[i]->TempSelected)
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
            m_outputRegroupMode = false;
            OutputObjectsTreeWidget->setCursor(Qt::ArrowCursor);
            // Not now: rebuilding the tree inside its own selection change deletes the items (and their cell widgets)
            // Qt is still working on, which crashed now and then
            QTimer::singleShot(0, this, &MainWindow::RefreshOutputObjects);
        }
        else
        {
            if (QMessageBox::question(this, "Move Object to Group", "Select a group to move selected objects to, or click Cancel to abort", QMessageBox::Ok | QMessageBox::Cancel)
                    == QMessageBox::Cancel)
            {
                m_outputRegroupMode = false;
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
        UnderlineOutputObjectChildren(t);
    }

    //and the selection stuff
    QList <QTreeWidgetItem *> t = OutputObjectsTreeWidget->selectedItems();
    if (t.count() == 1)
    {
        for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
            if (requireProject()->outputObjects()[i]->widgetitem == t[0])
            {
                //single selection - alter selections of other stuff
                m_noSelectionUpdate = true; //stops selections changing the working mask

                for (int j = 0; j <= maxUsedMask; j++) if (maskSettings[j]->widgetitem) maskSettings[j]->widgetitem->setSelected(false);
                for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentMasks.count(); j++)
                    maskSettings[requireProject()->outputObjects()[i]->ComponentMasks[j]]->widgetitem->setSelected(true);

                for (int j = 0; j < segmentCount; j++) if (segments[j]->widgetitem) segments[j]->widgetitem->setSelected(false);
                for (int j = 0; j < requireProject()->outputObjects()[i]->ComponentSegments.count(); j++)
                    segments[requireProject()->outputObjects()[i]->ComponentSegments[j]]->widgetitem->setSelected(true);


                for (int j = 0; j < curveCount; j++)
                {
                    if (curves[j]->widgetitem) curves[j]->widgetitem->setSelected(false);
                }
                for (int j = 0; j < requireProject()->outputObjects()[i]->CurveComponents.count(); j++)
                    curves[requireProject()->outputObjects()[i]->CurveComponents[j]]->widgetitem->setSelected(true);

                m_noSelectionUpdate = false;

            }
    }
}

void MainWindow::on_actionUngroup_triggered()
{
    CommandStep undoStep(this, QStringLiteral("Ungroup output objects"));
    const QList<OutputObject *> outputObjects = requireProject()->outputObjects();
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    //Ungroup command
    //For all selected objects:
    //QMessageBox::information(this,"","About to try ungrouping");
    bool flag = true;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (outputObjects[i]->widgetitem->isSelected())
        {
            if (outputObjects[i]->Parent != -1)
            {
                //QMessageBox::information(this,"","About to reparent");

                outputObjects[i]->Parent = outputObjects[outputObjects[i]->Parent]->Parent;
                //QMessageBox::information(this,"","reparented");
                flag = false;
            }
        }
    }
    //if (flag) QMessageBox::information(this,"","Flag is true"); else   QMessageBox::information(this,"","Flag is false");

    if (flag) Message ("No objects selected that can be removed from groups!");
    else
    {
        RefreshOutputObjects();
        ResetFilesDirty();
    }
    //QMessageBox::information(this,"","returning");

}

void MainWindow::on_actionMove_item_to_Group_triggered()
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    int count = 0;
    for (int i = 0; i < outputObjectsCount; i++)
    {
        if (requireProject()->outputObjects()[i]->widgetitem->isSelected())
        {
            requireProject()->outputObjects()[i]->TempSelected = true;
            count++;
        }
        else  requireProject()->outputObjects()[i]->TempSelected = false;
        if (count != 0)
        {
            m_outputRegroupMode = true;
            OutputObjectsTreeWidget->setCursor(Qt::PointingHandCursor);
        }
    }
}

void MainWindow::CleanseOutputObjects()
{
    //need to go through all the lists and remove anything that's -1

    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (!(requireProject()->outputObjects()[i]->IsGroup))
        {
            QList <int> NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->ComponentMasks)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->ComponentMasks = NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->ComponentSegments)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->ComponentSegments = NewList;

            NewList.clear();
            foreach (int v, requireProject()->outputObjects()[i]->CurveComponents)
            {
                if (v != -1) if (NewList.indexOf(v) == -1) //if not already there
                        NewList.append(v);
            }
            requireProject()->outputObjects()[i]->CurveComponents = NewList;

            if ((requireProject()->outputObjects()[i]->CurveComponents.count() +  requireProject()->outputObjects()[i]->ComponentSegments.count() +  requireProject()->outputObjects()[i]->ComponentMasks.count())
                    == 0)
            {
                //item now empty
                delete requireProject()->takeOutputObjectAt(i);
                i--;
                requireProject()->adjustOutputObjectsCount(-1);
            }
            else
            {
                if (requireProject()->outputObjects()[i]->ComponentMasks.count() == 0 || requireProject()->outputObjects()[i]->ComponentSegments.count() == 0)
                {
                    if (requireProject()->outputObjects()[i]->CurveComponents.count() == 0)
                    {
                        // if only one mask OR segment and no curves - can delete the whole object
                        delete requireProject()->takeOutputObjectAt(i);
                        i--;
                        requireProject()->adjustOutputObjectsCount(-1);
                    }
                    else     //there are curves - so delete the remaining seg/mask - just clear both lists - but leave object
                    {
                        requireProject()->outputObjects()[i]->ComponentMasks.clear();
                        requireProject()->outputObjects()[i]->ComponentSegments.clear();
                    }
                }
            }
        }
    }
    RefreshOutputObjects();
}

void MainWindow::on_actionOutput_SPIERSview_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(0);
    else exp.Run(0);
}

void MainWindow::on_actionExport_SPIERSview_and_Launch_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(1);
    else exp.Run(1);
}

void MainWindow::on_actionView_in_SPIERSview_triggered()
{
    ExportSPV exp;
    if (actionUse_Old_Exporting_Code->isChecked()) exp.RunLegacy(2);
    else exp.Run(2);
}

void MainWindow::on_actionExport_DXF_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    ExportDXF dialog(this);
    dialog.exec();
}

void MainWindow::on_actionMeasure_Volumes_triggered()
{
    ExportSPV exp;
    exp.MeasureVols();
}

void MainWindow::on_actionOutput_visible_image_set_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    const ProjectSlices slices = requireProject()->slices();
    requireProject()->setCurrentFile(SliderPos->value());
    int SaveCurrentFile = requireProject()->currentFile();
    if (ExportingImages == true)
    {
        ExportingImages = false;
        return;
    }

    if (slices.fullFiles.length() == 0) return;
    //Get current dir
    int lastsep = qMax(slices.fullFiles.at(0).lastIndexOf("\\"), slices.fullFiles.at(0).lastIndexOf("/")); //this is last separator in path
    QString workingdir = slices.fullFiles.at(0).left(lastsep);

    QString targetdir = QFileDialog::getExistingDirectory(nullptr, "Select output directory", workingdir);

    //loop through all files

    ExportingImages = true;
    for (int i = 0; i < slices.fileCount; i++)
    {
        Moveimage(i + 1);
        int percentcomplete = (i * 100) / slices.fileCount;

        statusBar()->showMessage(QString("Exporting images... %1%. Select menu item again to abort.").arg(percentcomplete));
        qApp->processEvents();

        QString outstring;
        QTextStream out(&outstring);

        QString formattedi = QString::asprintf("%05i", i);
        out << targetdir << "/" << formattedi << ".png";
        SaveMainImage(outstring);

        if (ExportingImages == false) break;

    }
    SliderPos->setValue(SaveCurrentFile);
    statusBar()->showMessage("Done.");
}
