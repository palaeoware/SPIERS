/**
 * @file
 * Source: Main Window
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include <math.h>
#include "guistate.h"
#include "appsettings.h"
#include "../../SPIERScommon/src/colourswatchlabel.h"
#include "../../SPIERScommon/src/customstyletheme.h"
#include "keysafespinbox.h"
#include "distributedialogimpl.h"
#include "exportdxf.h"
#include "mainwindow.h"
#include "copyingimpl.h"
#include "exportspv.h"
#include "selectsegmentimpl.h"
#include "globals.h"
#include "projectmanager.h"
#include "slicewriter.h"
#include "display.h"
#include "fileio.h"
#include "slicespacingdialogimpl.h"
#include "resizedialogimpl.h"
#include "curves.h"
#include "undo.h"
#include "myrangescene.h"
#include "beamhardening.h"
#include "previewwidget.h"

#include <QTimer>
#include <QTime>
#include <QPaintEvent>
#include <QPicture>
#include <QPainter>
#include <QInputDialog>
#include <QColorDialog>
#include <QImageReader>
#include <QImageWriter>


/**
 * @brief MainWindow::RefreshOneMaskItem
 * Refreshes the visual representation of a single mask item in the masks tree widget.
 * Updates the color swatches, visibility and lock icons, and mask name display.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the mask in the MasksSettings array
 */
void MainWindow::RefreshOneMaskItem(QTreeWidgetItem *item, int i)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    /// Create color swatch for background color
    QLabel *test = new ColourSwatchLabel(QColor(maskSettings[i]->BackColour[0], maskSettings[i]->BackColour[1], maskSettings[i]->BackColour[2]));

    /// Create color swatch for foreground color
    QLabel *test2 = new ColourSwatchLabel(QColor(maskSettings[i]->ForeColour[0], maskSettings[i]->ForeColour[1], maskSettings[i]->ForeColour[2]));

    item->setText(0, " ");
    if (requireProject()->selectedMask() == i && requireProject()->selectedRightMask() != i) item->setText(0, "L");
    if (requireProject()->selectedRightMask() == i && requireProject()->selectedMask() != i) item->setText(0, "R");
    if (requireProject()->selectedRightMask() == i && requireProject()->selectedMask() == i) item->setText(0, "B");

    MasksTreeWidget->setItemWidget (item, 2, test);
    MasksTreeWidget->setItemWidget (item, 3, test2);

    item->setText(1, maskSettings[i]->Name);

    //now my write, show, lock widgets
    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *show = new QLabel();
    if (maskSettings[i]->Show)
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        show->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    MasksTreeWidget->setItemWidget (item, 4, show);

    QLabel *lock = new QLabel();
    if (maskSettings[i]->Lock)
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_closed.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    else
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_open.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    MasksTreeWidget->setItemWidget (item, 5, lock);
}

/**
 * @brief MainWindow::RefreshMasks
 * Completely refreshes the masks tree widget display. Rebuilds all mask items in the tree,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MainWindow::RefreshMasks()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    // Guard against calls with no active dataset
    if (maxUsedMask < 0 || maskSettings.isEmpty())
        return;

    bodgeflag = true;
    QElapsedTimer t;
    t.start();

    QList <bool> selflags;

    /// Save current selection state before clearing tree
    MasksTreeWidget->setUpdatesEnabled(false);
    /// Record which items are currently selected
    for (int i = 0; i <= maxUsedMask; i++)
    {
        bool sf = false;
        /// Skip if this mask entry is not initialized
        if (!maskSettings[i])
            continue;
        if (maskSettings[i]->widgetitem)
        {
            if ((maskSettings[i]->widgetitem)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    MasksTreeWidget->clear();
    QTreeWidgetItem *item;

    /// Find lowest listorder...
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        /// Find the mask with the lowest list order that hasn't been processed yet
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            /// Skip null entries
            if (!maskSettings[j])
                continue;
            if (maskSettings[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        QStringList strings;
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        QString m;
        strings.append(m);
        item = new QTreeWidgetItem(strings);
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        MasksTreeWidget->addTopLevelItem(item);

        RefreshOneMaskItem(item, i);
        //create colours, BG first


        if (selflags[i]) item->setSelected(true);
        maskSettings[i]->widgetitem = item; //store pointer
    }
    MasksTreeWidget->resizeColumnToContents(1); //resize text column
    MasksTreeWidget->setUpdatesEnabled(true);
    bodgeflag = false;
    on_MasksTreeWidget_itemSelectionChanged();

}

/**
 * @brief MainWindow::RefreshOneSegmentItem
 * Refreshes the visual representation of a single segment item in the segments tree widget.
 * Updates the color swatch, activation state icon, and lock icon. Similar to RefreshOneMaskItem.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the segment in the Segments array
 */
void MainWindow::RefreshOneSegmentItem(QTreeWidgetItem *item, int i)
{
    const QList<Segment *> segments = requireProject()->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    /// Create color swatch for segment color
    QLabel *test = new ColourSwatchLabel(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));

    item->setText(0, " ");
    if (requireProject()->currentSegment() == i && requireProject()->currentRightSegment() != i) item->setText(0, "L");
    if (requireProject()->currentRightSegment() == i && requireProject()->currentSegment() != i) item->setText(0, "R");
    if (requireProject()->currentRightSegment() == i && requireProject()->currentSegment() == i) item->setText(0, "B");

    SegmentsTreeWidget->setItemWidget (item, 2, test);

    item->setText(1, segments[i]->Name);

    //now my write, show, lock widgets
    auto themedPixmap = [](const QString &iconName) -> QPixmap
    {
        return QPixmap(CustomStyleTheme::themedIconPath(iconName));
    };

    QLabel *write = new QLabel();
    if (segments[i]->Activated)
        write->setPixmap(themedPixmap(QStringLiteral("icon_eye_open.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    else
        write->setPixmap(themedPixmap(QStringLiteral("icon_eye_closed.svg")).scaled(18, 18, Qt::KeepAspectRatio));
    SegmentsTreeWidget->setItemWidget (item, 3, write);

    QLabel *lock = new QLabel();
    if (segments[i]->Locked)
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_closed.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    else
        lock->setPixmap(themedPixmap(QStringLiteral("icon_padlock_open.svg")).scaled(14, 14, Qt::KeepAspectRatio));
    SegmentsTreeWidget->setItemWidget (item, 4, lock);
}

/**
 * @brief MainWindow::RefreshSegments
 * Completely refreshes the segments tree widget display. Rebuilds all segment items,
 * preserving selection state and list order. Disables updates during refresh for performance.
 */
void MainWindow::RefreshSegments()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    /// Guard against calls with no active dataset
    if (segmentCount <= 0 || segments.empty())
        return;

    QList <bool> selflags;
    bodgeflag = true;

    /// Disable updates to prevent selection chaining event cascades
    SegmentsTreeWidget->setUpdatesEnabled(false);
    /// Record which items are currently selected
    for (int i = 0; i < segmentCount; i++)
    {
        bool sf = false;
        /// Skip if this segment entry is not initialized
        if (!segments[i])
            continue;
        if (segments[i]->widgetitem)
        {
            if ((segments[i]->widgetitem)->isSelected()) sf = true;
        }
        selflags.append(sf);
    }

    SegmentsTreeWidget->clear();
    QTreeWidgetItem *item;

    //first find lowest listorder...


    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        QStringList strings;
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        strings.append("");
        QString m;
        strings.append(m);


        item = new QTreeWidgetItem(strings);
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        SegmentsTreeWidget->addTopLevelItem(item);

        RefreshOneSegmentItem(item, i);
        //create colours, BG first



        segments[i]->widgetitem = item; //store pointer
        if (selflags[i])
        {
            item->setSelected(true);
        }

    }

    SegmentsTreeWidget->resizeColumnToContents(1);
    SegmentsTreeWidget->setUpdatesEnabled(true);

    bodgeflag = false;
    on_SegmentsTreeWidget_itemSelectionChanged();

    rangescene->Refresh();
    return;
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
 * @brief MainWindow::RefreshOneOOItem
 * Refreshes the visual representation of a single output object item in the tree widget.
 * Updates color swatch, key display, resample percentage, visibility icon, and merge state.
 * @param item  The QTreeWidgetItem to refresh
 * @param i     Index of the output object in the OutputObjects array
 */
void MainWindow::RefreshOneOOItem(QTreeWidgetItem *item, int i)
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    /// Return early if index is out of range
    if (i < 0) return;
    QLabel *test = new ColourSwatchLabel(QColor(requireProject()->outputObjects()[i]->Colour[0], requireProject()->outputObjects()[i]->Colour[1], requireProject()->outputObjects()[i]->Colour[2]));

    OOTreeWidget->setItemWidget (item, 1, test);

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
    OOTreeWidget->setItemWidget (item, 4, show);

    show = new QLabel();
    if (AmIMerged(i)) show->setPixmap(QPixmap(":/icons/merged.bmp"));
    else show->setPixmap(QPixmap(":/icons/not_merged.bmp"));
    OOTreeWidget->setItemWidget (item, 5, show);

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


void MainWindow::OODrawChildren( QList <bool> selflags, int parent)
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
            if (parent == -1) OOTreeWidget->addTopLevelItem(item);
            else requireProject()->outputObjects()[parent]->widgetitem->addChild(item);

            RefreshOneOOItem(item, i);
            if (selflags[i]) item->setSelected(true);
            requireProject()->outputObjects()[i]->widgetitem = item; //store pointer
            if (requireProject()->outputObjects()[i]->IsGroup) OODrawChildren(selflags, i);
        }
    }
}

/**
 * @brief MainWindow::RefreshOO
 * Completely refreshes the output objects tree widget display. Rebuilds all output objects
 * including hierarchical parent-child relationships and groups. Preserves selection state.
 */
void MainWindow::RefreshOO()
{
    /// Guard against calls with no active dataset
    if (requireProject()->outputObjectsCount() <= 0 || requireProject()->outputObjects().empty())
    {
        OOTreeWidget->clear();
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


    bodgeflag = true;
    QList <bool> selflags;

    OOTreeWidget->setUpdatesEnabled(false);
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
    OOTreeWidget->clear();
    OODrawChildren(selflags, -1); //start by drawing root children

    for (int i = 0; i < requireProject()->outputObjectsCount(); i++)
    {
        if (requireProject()->outputObjects()[i]->widgetitem)
        {
            if (requireProject()->outputObjects()[i]->Expanded) requireProject()->outputObjects()[i]->widgetitem->setExpanded(true);
            else requireProject()->outputObjects()[i]->widgetitem->setExpanded(false);
        }
    }

    OOTreeWidget->resizeColumnToContents(0);
    OOTreeWidget->setUpdatesEnabled(true);
    bodgeflag = false;
    on_OOTreeWidget_itemSelectionChanged();

    /*
     for (int i=0; i<requireProject()->outputObjectsCount(); i++)
    {   qDebug()<<"OO"<<i<<" WI="<<requireProject()->outputObjects()[i]->widgetitem<<" Name"<<requireProject()->outputObjects()[i]->Name;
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
        bodgeflag = true;
        CurvesTreeWidget->clear();
        requireProject()->setSelectedCurve(-1);
        bodgeflag = false;
        return;
    }

    bodgeflag = true;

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
    bodgeflag = false;
    //qDebug()<<"RC5e";
    on_CurvesTreeWidget_itemSelectionChanged();
    //qDebug()<<"RC6f";

    return;
}


void MainWindow::RefreshSegmentsBoxes()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();

    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    SegBoxLeft->clear();
    SegBoxRight->clear();
    SegBoxRight->addItem("[Delete All]", -2);

    QList <bool> usedflags;
    for (int i = 0; i < segmentCount; i++) usedflags.append(false);
    for (int kloop = 0; kloop < segmentCount; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j < segmentCount; j++)
        {
            if (segments[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = segments[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        SegBoxLeft->addItem(segments[i]->Name, QVariant(i));
        SegBoxRight->addItem(segments[i]->Name, QVariant(i));
    }

    int found = SegBoxLeft->findData(requireProject()->currentSegment());
    if (found == -1) SegBoxLeft->setCurrentIndex(0);
    else SegBoxLeft->setCurrentIndex(found);

    found = SegBoxRight->findData(requireProject()->currentRightSegment());
    if (found == -1) SegBoxRight->setCurrentIndex(0);
    else SegBoxRight->setCurrentIndex(found);

    m_refillingBoxes = false;

}

void MainWindow::RefreshMasksBoxes()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    m_refillingBoxes = true; //flag to control maskbox change event and stop it triggering
    MaskBoxLeft->clear();
    MaskBoxRight->clear();
    QList <bool> usedflags;
    for (int i = 0; i <= maxUsedMask; i++) usedflags.append(false);
    for (int kloop = 0; kloop <= maxUsedMask; kloop++)
    {
        //find lowest
        int lowestval = 999999;
        int lowestindex = -1;
        for (int j = 0; j <= maxUsedMask; j++)
        {
            if (maskSettings[j]->ListOrder < lowestval && usedflags[j] == false)
            {
                lowestval = maskSettings[j]->ListOrder;
                lowestindex = j;
            }
        }
        int i = lowestindex;
        usedflags[i] = true;

        MaskBoxLeft->addItem(maskSettings[i]->Name, QVariant(i));
        MaskBoxRight->addItem(maskSettings[i]->Name, QVariant(i));
    }


    int found = MaskBoxLeft->findData(requireProject()->selectedMask());
    if (found == -1) MaskBoxLeft->setCurrentIndex(0);
    else MaskBoxLeft->setCurrentIndex(found);

    found = MaskBoxLeft->findData(requireProject()->selectedRightMask());
    if (found == -1) MaskBoxRight->setCurrentIndex(0);
    else MaskBoxRight->setCurrentIndex(found);
    m_refillingBoxes = false;
}

QString MainWindow::TextForSliceSelectorBox(int i)
{
    const ProjectSlices slices = requireProject()->slices();
    //qDebug()<<"in TTFSSB";
    int chars = 1;
    if (slices.files.count() > 9) chars = 2;
    if (slices.files.count() > 99) chars = 3;
    if (slices.files.count() > 999) chars = 4;
    if (slices.files.count() > 9999) chars = 5;
    if (slices.files.count() > 99999) chars = 6;


    //qDebug()<<"in TTFSSB1"<<i;
    QString Fname = slices.files.at(i);

    //qDebug()<<"TTFSSB-"<<Fname;
    int lastsep = qMax(Fname.lastIndexOf("\\"), Fname.lastIndexOf("/")); //this is last separator in path

    QString sfname = Fname.mid(lastsep + 1);

    QString s = QString ("%1").arg(i + 1, chars, 10, QChar('0'));

    QString pos = QString ("%1").arg(static_cast<double>(slices.stretches[i]) * (1. / requireProject()->slicePerMM()), 0, 'f', 3);

    if (requireProject()->displaySettings().showSlicePosition)  s += " - " + pos + "mm";
    else s += " (" + sfname + ")";


    //qDebug()<<"out TTFSSB";
    return s;
}

void MainWindow::SetUpGUIFromSettings()
{
    const QList<Curve *> curves = requireProject()->curves();
    const ProjectSlices slices = requireProject()->slices();
    // The curve selected in the .spe. Rebuilding the curve list below starts
    // with no row selected and records that, so keep the saved value to select
    // its row afterwards.
    const int savedCurve = requireProject()->selectedCurve();
    //qDebug()<<QImageReader::supportedImageFormats ();
    //qDebug()<<QImageWriter::supportedImageFormats ();
    ClearCache(); //make sure cache is empty
    bool t = guiState().active();
    guiState().setActive(false); //turn off updates while I do this

    plainTextEdit->setPlainText(requireProject()->notes());
    //set up stretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.fullStretches.count() != slices.fullFiles.count())
        {
            slices.fullStretches.clear();
            for (int i = 0; i < slices.fullFiles.count(); i++)
                slices.fullStretches.append(i + 1);
        }
    });

    //do similar for stretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else slices.stretches = slices.fullStretches;
    });

    SliderPos->setMaximum(slices.fileCount);
    PosSpinBox->setMaximum(slices.fileCount);
    SliderPos->setMinimum(1);
    PosSpinBox->setMinimum(1);
    SliderPos->setValue(requireProject()->currentFile() + 1);
    PosSpinBox->setValue(requireProject()->currentFile() + 1);

    //SliderPos->setValue(CurrentFile);
    //work out slider etc settings from currentzoom

    DontRedoZoom = true; //avoid cascades on updating controls
    const double zoom = requireProject()->displaySettings().zoom;
    double t2 = log10(zoom * 100);
    int slider = static_cast<int>((t2 - 1.0) * 500.00);
    ZoomSpinBox->setValue(static_cast<int>(zoom * 100));
    ZoomSlider->setValue(slider);
    DontRedoZoom = false;

    // Setting a control can change the settings (its slot), so each value is read just before
    MinSlider->setValue(requireProject()->displaySettings().contrastMin);
    MaxSlider->setValue(requireProject()->displaySettings().contrastMax);

    if (timer2) timer2->start(appSettings().undoTimerSeconds() * 1000);

    //Set from mode
    //0=bright, 1=masks, 2=curves, 3=lock, 4=segment, 5=recalc
    if (requireProject()->currentMode() == 0) actionBright->setChecked(true);
    if (requireProject()->currentMode() == 1) actionMask->setChecked(true);
    if (requireProject()->currentMode() == 2) actionCurve->setChecked(true);
    if (requireProject()->currentMode() == 3) actionLock->setChecked(true);
    if (requireProject()->currentMode() == 4) actionSegment->setChecked(true);
    if (requireProject()->currentMode() == 5) actionRecalc->setChecked(true);


    BrushSize->setValue(requireProject()->brushSettings().size);

    SpinUp->setValue(requireProject()->brushSettings().brightenUp);
    SpinDown->setValue(requireProject()->brushSettings().brightenDown);
    SpinSoft->setValue(requireProject()->brushSettings().brightenSoft);

    BoostRadiusSpinBox->setValue(requireProject()->generationSettings().lceRadius);
    BoostSpinBox->setValue(requireProject()->generationSettings().lceBoost);
    BoostAdjustSpinBox->setValue(requireProject()->generationSettings().lceAdjust);
    TransSlider->setValue(requireProject()->displaySettings().transparency);

    actionThreshold->setChecked(requireProject()->displaySettings().showThreshold);
    actionShowMasks->setChecked(requireProject()->displaySettings().showMasks);
    actionShowSegs->setChecked(requireProject()->displaySettings().showSegments);
    actionSquare->setChecked(requireProject()->brushSettings().square);

    actionHidden_masks_locked_for_generation->setChecked(requireProject()->generationSettings().hiddenMasksLocked);
    actionSegment_brush_applies_masks->setChecked(requireProject()->brushSettings().segmentAppliesMasks);

    actionSquare->setChecked(requireProject()->brushSettings().square);
    actionCurve_markers_as_crosses->setChecked(requireProject()->editingOptions().curveMarkersAsCrosses);
    actionLock_curve_shape->setChecked(requireProject()->editingOptions().curveShapeLocked);
    action3D_Brush->setChecked(requireProject()->brushSettings().threeD);
    RefreshMasksBoxes();
    RefreshSegmentsBoxes();
    RefreshMasks();
//  MasksTreeWidget->resizeColumnToContents(0); //do once only - user on their own after that
//  MasksTreeWidget->resizeColumnToContents(1); //do once only - user on their own after that
    MasksTreeWidget->setColumnWidth(0, 14);
    MasksTreeWidget->setColumnWidth(2, 10);
    MasksTreeWidget->setColumnWidth(3, 10);
    MasksTreeWidget->setColumnWidth(4, 16);
    MasksTreeWidget->setColumnWidth(5, 16);
    //MasksTreeWidget->resizeColumnToContents(4);
    //MasksTreeWidget->resizeColumnToContents(5);
    //MasksTreeWidget->resizeColumnToContents(6);
    MasksTreeWidget->setUniformRowHeights(true);
    //MasksTreeWidget->setUniformItemSizes(true);

    RefreshSegments();
    SegmentsTreeWidget->setColumnWidth(0, 14);
    SegmentsTreeWidget->setColumnWidth(2, 28);
    SegmentsTreeWidget->setColumnWidth(3, 20);
    SegmentsTreeWidget->setColumnWidth(4, 20);
    SegmentsTreeWidget->setUniformRowHeights(true);

    RefreshCurves();

    CurvesTreeWidget->setColumnWidth(1, 28);
    CurvesTreeWidget->setColumnWidth(2, 20);
    CurvesTreeWidget->setUniformRowHeights(true);
    CurvesTreeWidget->setColumnWidth(4, 30);
    CurvesTreeWidget->setColumnWidth(5, 30);


    RefreshOO();
    OOTreeWidget->setColumnWidth(1, 28);
    OOTreeWidget->resizeColumnToContents(0);
    OOTreeWidget->setColumnWidth(2, 32);
    OOTreeWidget->setColumnWidth(3, 56);
    OOTreeWidget->setColumnWidth(4, 20);
    OOTreeWidget->setColumnWidth(5, 64);
    OOTreeWidget->setUniformRowHeights(true);

    //GUI elements for generation toolbox
    Slices_Per_MM->setValue(requireProject()->slicePerMM());
    Pixels_Per_MM->setValue(requireProject()->pixPerMM());
    Edge_Down_MM->setValue(requireProject()->displaySettings().skewDown);
    Edge_Left_MM->setValue(requireProject()->displaySettings().skewLeft);
    FirstFile->setMaximum(slices.fileCount);
    LastFile->setMaximum(slices.fileCount);
    // Setting a spin box can change the settings (its slot), so each value is read just before
    FirstFile->setValue(requireProject()->outputSettings().firstOutputFile + 1);
    LastFile->setValue(requireProject()->outputSettings().lastOutputFile + 1);
    PixelSensitivity->setValue(requireProject()->outputSettings().pixelSensitivity);
    DownsampleZ->setValue(requireProject()->outputSettings().zDownsample);
    DownsampleXY->setValue(requireProject()->outputSettings().xyDownsample);

    //Enable Everything
    CheckMirror->setChecked(requireProject()->outputSettings().mirroring);
    actionSave_Settings->setEnabled(true);
    actionChange_downsampling->setEnabled(true);
    actionSave_As->setEnabled(true);
    actionOutput_and_Render->setEnabled(true);
    menuMode->setEnabled(true);
    menuSlice_Spacing->setEnabled(true);
    menuOutput->setEnabled(true);
    menuUndo->setEnabled(true);
    menuBrush->setEnabled(true);
    menuMasks->setEnabled(true);
    menuSegments->setEnabled(true);
    menuCurves->setEnabled(true);
    menuWindow->setEnabled(true);
    SetWindowMenuState(true);  // Enable window menu items when project is opened
    dockWidget_Main->setEnabled(true);
    dockWidget_Generate->setEnabled(true);
    SliceSelector->setEnabled(true);
    DockMasksSettings->setEnabled(true);
    DockCurvesSettings->setEnabled(true);
    DockOutputSettings->setEnabled(true);
    DockSegmentsSettings->setEnabled(true);
    menuML->setEnabled(true);

    //qDebug()<<"MG3";
    SliceSelector->setVisible(requireProject()->panelSettings().showSliceSelector);
    actionSlice_Selector->setChecked(requireProject()->panelSettings().showSliceSelector);
    DockMasksSettings->setVisible(requireProject()->panelSettings().showMasks);
    actionMasks->setChecked(requireProject()->panelSettings().showMasks);
    DockCurvesSettings->setVisible(requireProject()->panelSettings().showCurves);
    actionCurves->setChecked(requireProject()->panelSettings().showCurves);
    DockSegmentsSettings->setVisible(requireProject()->panelSettings().showSegments);
    actionSegments->setChecked(requireProject()->panelSettings().showSegments);
    dockWidget_Generate->setVisible(requireProject()->panelSettings().showGeneration);
    actionGeneration->setChecked(requireProject()->panelSettings().showGeneration);
    DockOutputSettings->setVisible(requireProject()->panelSettings().showOutput);
    actionOutput->setChecked(requireProject()->panelSettings().showOutput);
    dockWidget_Main->setVisible(requireProject()->panelSettings().showToolbox);
    actionMain_Toolbox->setChecked(requireProject()->panelSettings().showToolbox);
    DockHist->setVisible(requireProject()->panelSettings().showHistogram);
    actionHistorgram->setChecked(requireProject()->panelSettings().showHistogram);
    DockInfo->setVisible(requireProject()->panelSettings().showInfo);
    actionInfo->setChecked(requireProject()->panelSettings().showInfo);
    DockPreview3D->setVisible(requireProject()->panelSettings().show3DPreview);
    action3DPreview->setChecked(requireProject()->panelSettings().show3DPreview);
    actionHistogram_shows_selected->setChecked(requireProject()->panelSettings().histogramSelectedOnly);

    //Do the generation stuff
    SetUpGenerationToolbox(requireProject()->currentSegment());

    SliderPos->setEnabled(true);
    PosSpinBox->setEnabled(true);
    toolBar->setEnabled(true);

    //qDebug()<<"MG4";

    SliceSelectorList->clear();
    //Now populate the slice list
    //qDebug()<<"MG5"<<Files.count();
    for (int i = 0; i < slices.files.count(); i++)
    {

        QString Fname = TextForSliceSelectorBox(i);

        QListWidgetItem *item = new QListWidgetItem;

        QFont f;
        item->setText(Fname);

        f.setBold(true);
        if ((i + 1) % 10 == 0) item->setFont(f); // font.setBold(true);
        if ((i + 1) % 50 == 0)
        {
            item->setForeground(QColor(100, 149, 237));
        }
        if ((i + 1) % 100 == 0)
        {
            item->setForeground(QColor("blue"));
        }

        SliceSelectorList->addItem(item);


    }
    //qDebug()<<"MG6";

    SliceSelectorList->item(requireProject()->currentFile())->setSelected(true);
    //qDebug()<<"MG7";

    //set the selected curve (if there is one)
    //qDebug()<<"MG5";
    if (savedCurve >= 0 && savedCurve < curves.count() && curves[savedCurve]->widgetitem != nullptr)
    {
        // Selecting the row records the selection (on_CurvesTreeWidget_itemSelectionChanged)
        CurvesTreeWidget->clearSelection();
        curves[savedCurve]->widgetitem->setSelected(true);
    }

    //qDebug()<<"MG6";
    guiState().setActive(t);
    //work out cwidth and cheight and fwidth, fheight
    QImage f(slices.files[0]);
    const int sourceWidth = f.width();
    const int sourceHeight = f.height();

    requireProject()->updateGeometry([sourceWidth, sourceHeight](ProjectGeometry &geometry)
    {
        geometry.cwidth = sourceWidth;
        geometry.cheight = sourceHeight;
        geometry.fwidth = sourceWidth / geometry.colMonoScale;
        geometry.fwidth4 = ProjectGeometry::paddedWidth(geometry.fwidth);
        geometry.fheight = sourceHeight / geometry.colMonoScale;
    });
    //qDebug()<<"MG7";

    requireProject()->updateGeometry([sourceWidth](ProjectGeometry &geometry)
    {
        geometry.cwidth4 = geometry.greyImage ? ProjectGeometry::paddedWidth(sourceWidth) : sourceWidth;
    });

    actionMask_Advance_slice_after_copy_operation->setChecked(requireProject()->editingOptions().masksMoveForward);
    actionMaskGo_back_one_slice_after_copy->setChecked(requireProject()->editingOptions().masksMoveBack);

    InfoLabel->setText("");

    actionShow_position_slice_selector->setChecked(requireProject()->displaySettings().showSlicePosition);

    CheckBoxRangeSelectedOnly->setChecked(requireProject()->generationSettings().rangeSelectedOnly);
    CheckBoxRangeHardFill->setChecked(requireProject()->generationSettings().rangeHardFill);
//  BrushSizeY->setValue(BrushY);
//  BrushSizeZ->setValue(BrushZ);
//  Yaw->setValue(yaw);
//  Pitch->setValue(pitch);
//  Roll->setValue(roll);
    SetUpBrushEnabling();

    //qDebug()<<"Done mgui";
}

void MainWindow::on_SegmentAdd_pressed()
{
    PixelBuffersLocker pixelsLocker;
    QList<QImage *> &greyArrays = requireProject()->greyArrays();
    //New Segment
    //Creates a new segment and adds it to the list
    //Will need to (a) Create segment structure and add it to segments
    //(b) redraw boxes and docker
    // (c) create files with appropriate indices - all with 0's for now
    if (QMessageBox::question(this, "Create Segments", "This will create a new segments and associated files - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
            != QMessageBox::Ok) return;

    // The cache is emptied and the slice reloaded from disk below: save this
    // slice's unsaved painting first, as segment delete does.
    WriteAllData(requireProject()->currentFile());

    QString s;
    QTextStream(&s) << "Segment " << requireProject()->segmentCount() + 1;
    Segment *m = new Segment(s);
    requireProject()->addSegment(m);
    QStringList strings;
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");
    strings.append("");

    QTreeWidgetItem *item = new QTreeWidgetItem(strings);
    item->setFlags(Qt::ItemIsSelectable |  Qt::ItemIsEnabled);
    SegmentsTreeWidget->addTopLevelItem(item);

    CopyingImpl cop;
    cop.MakeNewSegFiles(requireProject()->segmentCount());

    greyArrays.append(nullptr);

    // Hold the slice cache's lock while the cache is emptied and the segment
    // count grows: the 3D preview build reads the cache under it.
    QRecursiveMutex &cacheMutex = requireProject()->sliceCache().mutex();
    cacheMutex.lock();
    ClearCache();
    requireProject()->adjustSegmentCount(1);
    LoadAllData(requireProject()->currentFile());

    requireProject()->segments()[requireProject()->segmentCount() - 1]->widgetitem = item; //store pointer
    RefreshOneSegmentItem(item, requireProject()->segmentCount() - 1);
    RefreshSegments();
    RefreshSegmentsBoxes();
    ShowImage(graphicsView);
    cacheMutex.unlock();
    //no need to do a showimage - am creating these files empty
    //DumpSettings();
    ResetFilesDirty();
    mlInterface->ResetRFAndSample();
}

void MainWindow::on_SegmentDelete_pressed()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();
    WriteAllData(requireProject()->currentFile());
    QList <int> list;
    for (int i = 0;  i < segmentCount; i++)
    {
        if ((segments[i]->widgetitem) != nullptr)
            if ((segments[i]->widgetitem)->isSelected())
            {
                list.append(i);
            }
    }
    if (list.count() == segmentCount)
    {
        Message("Can't delete the last segment");
        return;
    }
    if (list.count() > 0)
    {
        QString mess = "";
        if (slices.zsparsity > 1) mess = ", even where excluded from the current dataset by your Z sparsity setting";
        if (QMessageBox::question(this, "Delete Segments", "This will remove these segments and delete all their associated files" + mess + " - are you sure?", QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Ok)
        {
            // Hold the slice cache's lock while the segment files are deleted and
            // renamed: the 3D preview build reads the cache, and the files, under it.
            QMutexLocker<QRecursiveMutex> locker(&requireProject()->sliceCache().mutex());
            ClearCache();
            CopyingImpl dialog;
            dialog.DeleteSegments(list);

            CleanseOO();
            RefreshSegments();
            RefreshCurves();
            RefreshSegmentsBoxes();
            InvalidateAllGreyCaches();
            LoadAllData(requireProject()->currentFile());
            ShowImage(graphicsView);
            ResetUndo();
            mlInterface->ResetRFAndSample();
        }
    }
    ResetFilesDirty();
}

void MainWindow::SetUpGenerationToolbox(int s)
//takes segment and puts all values in
{
    const QList<Segment *> segments = requireProject()->segments();
    LinearRedSpinBox->setValue(segments[s]->LinPercent[0]);
    LinearGreenSpinBox->setValue(segments[s]->LinPercent[1]);
    LinearBlueSpinBox->setValue(segments[s]->LinPercent[2]);
    LinearGlobalSpinBox->setValue(segments[s]->LinGlobal);
    GenInvert->setChecked(segments[s]->LinInvert);

    //SpinBoxSparsity->setValue(Segments[s]->PolySparse);
    //SpinBoxOrder->setValue(static_cast<int>(Segments[s]->PolyOrder));
    //SpinBoxRetries->setValue(Segments[s]->PolyRetries);
    //SpinBoxConverge->setValue(Segments[s]->PolyConverge);
    //SpinBoxContrast->setValue(Segments[s]->PolyContrast);
}

void MainWindow::on_GenInvert_toggled(bool checked)
{
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinInvert = checked;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_GenerateAuto_toggled(bool checked)
{
    Q_UNUSED(checked);
    //don't actually need to do anything here!
}

void MainWindow::on_GenerateButton_clicked()
{
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;

    //save all my data
    CopyingImpl dialog;
    if (tabwidget->currentIndex() == 0) dialog.GenerateLinear(SliceSelectorList);
    if (tabwidget->currentIndex() == 1) mlInterface->Generate(SliceSelectorList);
    if (tabwidget->currentIndex() == 2) dialog.GenerateRange(SliceSelectorList);
    if (tabwidget->currentIndex() == 3) dialog.GenerateLCE(SliceSelectorList);
    if (tabwidget->currentIndex() == 4) dialog.GenerateRadial(SliceSelectorList, bh);
    if (tabwidget->currentIndex() == 5)
    {
        dialog.GenerateGradient(SliceSelectorList);
        chkGradientsPreview->setChecked(false); //always turn off preview after a generate
    }
    ShowImage(graphicsView);
}

void MainWindow::on_LinearRedSpinBox_valueChanged(int value)
{
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[0] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::GenButton()
{
    //public interface to private slot
    on_GenerateButton_clicked();
}
void MainWindow::on_LinearGreenSpinBox_valueChanged(int value)
{
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[1] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_LinearGreenSpinBox_editingFinished()
{
}

void MainWindow::on_LinearBlueSpinBox_valueChanged(int value)
{
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinPercent[2] = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
}

void MainWindow::on_LinearGlobalSpinBox_valueChanged(int value )
{
    const QList<Segment *> segments = requireProject()->segments();
    segments[requireProject()->currentSegment()]->LinGlobal = value;
    if (GenerateAuto->checkState()) on_GenerateButton_clicked();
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
                RefreshOO();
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
                SelectSegmentImpl dialog(curves[i]->Segment);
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

//Slice selector underlining
void MainWindow::on_SliceSelectorList_itemSelectionChanged()
{
    const ProjectSlices slices = requireProject()->slices();
    //do the underlining trick
    if (SliceSelectorList->count() == slices.fileCount) //if not it's just been cleared - avoids crash on reload!
        for (int i = 0; i < slices.fileCount; i++)
        {
            QListWidgetItem *t =    SliceSelectorList->item(i);
            QFont f = t->font();
            if (t->isSelected())    f.setUnderline(true);
            else  f.setUnderline(false);
            t->setFont(f);
        }
}

void MainWindow::on_CurvesTreeWidget_itemSelectionChanged()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
    //qDebug()<<"ISC1";
    if (bodgeflag) return;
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

    MakeUndo("automate curve");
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

    MakeUndo("stop automatic curve interpolation");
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

    MakeUndo("release automatic curve node");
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

    MakeUndo("release automatic curve slice");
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

            //handle Undo's
            const QList<ProjectUndoHistory::Step> &undoSteps = requireProject()->undoHistory().undoSteps();
            for (int i = 0; i < undoSteps.count(); i++)
                for (int j = 0; j < undoSteps[i]->DataObjects.count(); j++)
                {
                    //for every data object
                    if  (undoSteps[i]->DataObjects[j]->Type == -1)
                    {
                        undoSteps[i]->DataObjects[j]->CurveNumber = ToCurves[undoSteps[i]->DataObjects[j]->CurveNumber];
                    }
                }

            const QList<ProjectUndoHistory::Step> &redoSteps = requireProject()->undoHistory().redoSteps();
            for (int i = 0; i < redoSteps.count(); i++)
                for (int j = 0; j < redoSteps[i]->DataObjects.count(); j++)
                {
                    //for every data object
                    if  (redoSteps[i]->DataObjects[j]->Type == -1)
                    {
                        redoSteps[i]->DataObjects[j]->CurveNumber = ToCurves[redoSteps[i]->DataObjects[j]->CurveNumber];
                    }
                }
            ShowImage(graphicsView);
            RefreshCurves();

            //sort out output objects
            for (int i = 0; i < outputObjectsCount; i++)
                for (int j = 0; j < outputObjects[i]->CurveComponents.count(); j++)
                    outputObjects[i]->CurveComponents[j] = ToCurves[outputObjects[i]->CurveComponents[j]];

            CleanseOO();
        }
    }
}

void MainWindow::on_CurveMoveUp_pressed()
{
    const QList<Curve *> curves = requireProject()->curves();
    const int curveCount = requireProject()->curveCount();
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
        MakeUndo("copy curves");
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

        bool copiesAutomaticCurve = false;
        for (Curve *curve : curves)
        {
            if (!selitems.contains(curve->widgetitem)
                    || !curve->AutomaticallyInterpolated)
            {
                continue;
            }
            copiesAutomaticCurve = true;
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

        if (copiesAutomaticCurve)
            MakeUndo("copy curves");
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
    MakeUndo("delete curves");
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
        ResizeDialogImpl dialog;
        dialog.exec();
        if (dialog.Cancelled == false)
        {
            double percentsize = dialog.doubleSpinBox->value();
            MakeUndo("resize curves");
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

void MainWindow::ResetUndo()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    //clear the undo buffer - done something that invalidates it!

    requireProject()->undoHistory().clear();

    //make a 'start' event
    requireProject()->setMasksUndoDirty(true);
    requireProject()->setLocksUndoDirty(true);
    requireProject()->setCurvesUndoDirty(true);
    for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;
    StoreUndoEvent(new UndoEvent(-1, -1));

    actionRedo->setEnabled(false);
    actionUndo->setEnabled(false);

    return;
}


void MainWindow::on_OOTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_OOTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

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

void MainWindow::on_MasksTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_MasksTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

    if (column > 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if ((maskSettings[i]->widgetitem) == item)
                {

                    int o = requireProject()->selectedRightMask();
                    requireProject()->setSelectedRightMask(i);
                    RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                    RefreshOneMaskItem(item, i);
                    RefreshMasksBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i <= maxUsedMask; i++)
            {
                if ((maskSettings[i]->widgetitem) == item)
                {
                    int o = requireProject()->selectedMask();
                    requireProject()->setSelectedMask(i);
                    RefreshOneMaskItem(item, i);
                    RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                    RefreshMasksBoxes();
                }
            }
        }
    }
}

void MainWindow::on_SegmentsTreeWidget_itemPressed(QTreeWidgetItem *item, int column)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();

    //Double click bodge - not always being picked up for some reason, so manually look for close clicks
    QTime now = QTime::currentTime();
    if (m_lastColumnClicked == column && m_lastItemClicked == item)
    {
        if (m_lastTimeClicked.msecsTo(now) < 500)   //double click
        {
            on_SegmentsTreeWidget_itemDoubleClicked(item, column);
            return;
        }
    }

    m_lastItemClicked = item;
    m_lastTimeClicked = now;
    m_lastColumnClicked = column;

    if (column != 0) return;
    {
        if ((QApplication::mouseButtons().testFlag(Qt::RightButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if ((segments[i]->widgetitem) == item)
                {
                    int o = requireProject()->currentRightSegment();
                    requireProject()->setCurrentRightSegment(i);
                    if (o >= 0) RefreshOneSegmentItem(segments[o]->widgetitem, o); //not if delete all!
                    RefreshOneSegmentItem(item, i);
                    RefreshSegmentsBoxes();
                }
            }
        }
        if ((QApplication::mouseButtons().testFlag(Qt::LeftButton)))
        {
            for (int i = 0;  i < segmentCount; i++)
            {
                if ((segments[i]->widgetitem) == item)
                {
                    int o = requireProject()->currentSegment();
                    requireProject()->setCurrentSegment(i);
                    RefreshOneSegmentItem(item, i);
                    RefreshOneSegmentItem(segments[o]->widgetitem, o);
                    RefreshSegmentsBoxes();
                    SetUpGenerationToolbox(requireProject()->currentSegment());
                    ShowImage(graphicsView);
                }
            }
        }
    }
}

void MainWindow::on_SegmentsTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    //invert a yes/no etc - code largely from masks version
    for (int i = 0; i < segmentCount; i++)
        if (item == segments[i]->widgetitem)   //found it
        {
            if (column == 4)  segments[i]->Locked = !(segments[i]->Locked);
            if (column == 3)
            {
                segments[i]->Activated = !(segments[i]->Activated);
                ResetFilesDirty();
                rangescene->Refresh();
            }

            if (column == 1)
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, segments[i]->Name);

                if (temp != "") segments[i]->Name = temp;
                RefreshOO();
                RefreshCurves();
            }

            if (column == 2)   //colour
            {
                QColor newcol = QColorDialog::getColor(QColor(segments[i]->Colour[0], segments[i]->Colour[1], segments[i]->Colour[2]));
                if (newcol.isValid())
                {
                    segments[i]->Colour[0] = newcol.red();
                    segments[i]->Colour[1] = newcol.green();
                    segments[i]->Colour[2] = newcol.blue();
                }
            }

            RefreshOneSegmentItem(segments[i]->widgetitem, i);
            SegmentsTreeWidget->resizeColumnToContents(1);

            ShowImage(graphicsView);
            previewWidget3D->rebuildAll(); // colour is baked into texture
        }
    DoubleClickTimer.restart();
}



void MainWindow::on_OOTreeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column)
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    const ProjectSlices slices = requireProject()->slices();
    if (DoubleClickTimer.elapsed() < 100) return; //avoid double calls
    for (int i = 0; i < outputObjectsCount; i++)
        if (item == requireProject()->outputObjects()[i]->widgetitem)   //found it
        {
            if (column == 0)   //Name
            {
                QString temp =
                    QInputDialog::getText (this, "", "", QLineEdit::Normal, requireProject()->outputObjects()[i]->Name);

                if (temp != "") requireProject()->outputObjects()[i]->Name = temp;
                RefreshOneOOItem(requireProject()->outputObjects()[i]->widgetitem, i);
                OOTreeWidget->resizeColumnToContents(0);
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
                RefreshOneOOItem(requireProject()->outputObjects()[i]->widgetitem, i);
            }

            if (column == 3)   //resample
            {
                bool ok;
                int newresample = QInputDialog::getInt(this, tr("Resample value"),
                                                       "", requireProject()->outputObjects()[i]->Resample, 0, 100, 1, &ok);
                if (ok) requireProject()->outputObjects()[i]->Resample = newresample;
                RefreshOneOOItem(requireProject()->outputObjects()[i]->widgetitem, i);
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
                RefreshOneOOItem(requireProject()->outputObjects()[i]->widgetitem, i);

            }

            if (column == 4)   //show
            {
                requireProject()->outputObjects()[i]->Show = !requireProject()->outputObjects()[i]->Show;

                //Complex filedirty issue
                if (requireProject()->outputObjects()[i]->Show == true)
                    for (int x = 0; x < slices.files.count(); x++)
                        if (requireProject()->outputObjects()[i]->Outputarray.isEmpty()) requireProject()->setFileDirty(x, true);

                RefreshOneOOItem(requireProject()->outputObjects()[i]->widgetitem, i);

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
                RefreshOO(); //refresh the whole thing
            }
        }
    DoubleClickTimer.restart();
}

void MainWindow::on_OOTreeWidget_expanded(QModelIndex index)
{
    Q_UNUSED(index);
    OOTreeWidget->resizeColumnToContents(0);
}

void MainWindow::on_OONew_clicked()
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    //OK, add based on all the stuff selected

    //first - is this going in a group
    int parent = -1;

    QList <QTreeWidgetItem *> selitems = OOTreeWidget->selectedItems();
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
    o->Resample = OOResample->value();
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

    RefreshOO();
    if (NextKey->currentIndex() != 0) NextKey->setCurrentIndex(NextKey->currentIndex() + 1);

}

void MainWindow::on_OOGroup_clicked()
{
    QList <QTreeWidgetItem *> selected = OOTreeWidget->selectedItems();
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
        o->Resample = OOResample->value();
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
        RefreshOO();
    }

}

void MainWindow::on_OODelete_clicked()
{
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

    RefreshOO();
}

void MainWindow::on_OOUp_clicked()
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OOTreeWidget->selectedItems();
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
    RefreshOO();
}

void MainWindow::on_OODown_clicked()
{
    const int outputObjectsCount = requireProject()->outputObjectsCount();
    QList <QTreeWidgetItem *> selected = OOTreeWidget->selectedItems();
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
    RefreshOO();
}

void MainWindow::on_MasksTreeWidget_itemSelectionChanged()
{
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const int maxUsedMask = requireProject()->maxUsedMask();
    if (bodgeflag) return;


    //do the underlining trick
    for (int i = 0; i < MasksTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    MasksTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(1, f);
    }

    if (MasksTreeWidget->selectedItems().count() == 1 && m_noSelectionUpdate == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i <= maxUsedMask; i++)
        {
            if (maskSettings[i]->widgetitem->isSelected())
            {
                int o = requireProject()->selectedMask();
                requireProject()->setSelectedMask(i);
                RefreshOneMaskItem(maskSettings[i]->widgetitem, i);
                RefreshOneMaskItem(maskSettings[o]->widgetitem, o);
                RefreshMasksBoxes();
            }
        }
    }
}



void MainWindow::on_SegmentsTreeWidget_itemSelectionChanged()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    if (bodgeflag) return; //do the underlining trick
    for (int i = 0; i < SegmentsTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t = SegmentsTreeWidget->topLevelItem(i);
        QFont f = t->font(1);
        if (t->isSelected()) f.setUnderline(true);
        else     f.setUnderline(false);
        t->setFont(1, f);
    }

    //if only one item selected, change the primary selection!

    if (SegmentsTreeWidget->selectedItems().count() == 1 && m_noSelectionUpdate == false && (QApplication::mouseButtons().testFlag(Qt::RightButton)) == false)
    {
        for (int i = 0;  i < segmentCount; i++)
        {
            if (segments[i]->widgetitem->isSelected())
            {
                int o = requireProject()->currentSegment();
                requireProject()->setCurrentSegment(i);
                RefreshOneSegmentItem(segments[i]->widgetitem, i);
                RefreshOneSegmentItem(segments[o]->widgetitem, o);
                RefreshSegmentsBoxes();
                SetUpGenerationToolbox(requireProject()->currentSegment());
                ShowImage(graphicsView);
                rangescene->Refresh();
            }
        }
    }
}

void MainWindow::OOunderlineChildren(QTreeWidgetItem *par)
{
    //do the underlining trick
    for (int i = 0; i < par->childCount(); i++)
    {
        QTreeWidgetItem *t =    par->child(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        OOunderlineChildren(t);
    }
}

void MainWindow::on_OOTreeWidget_itemSelectionChanged()
{
    const QList<Curve *> curves = requireProject()->curves();
    const QList<Mask *> maskSettings = requireProject()->maskSettings();
    const QList<Segment *> segments = requireProject()->segments();
    const int maxUsedMask = requireProject()->maxUsedMask();
    const int curveCount = requireProject()->curveCount();
    const int segmentCount = requireProject()->segmentCount();
    if (bodgeflag) return;
    //are we in the odd select mode?
    if (m_outputRegroupMode)
    {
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
            OOTreeWidget->setCursor(Qt::ArrowCursor);
            RefreshOO();
        }
        else
        {
            if (QMessageBox::question(this, "Move Object to Group", "Select a group to move selected objects to, or click Cancel to abort", QMessageBox::Ok | QMessageBox::Cancel)
                    == QMessageBox::Cancel)
            {
                m_outputRegroupMode = false;
                OOTreeWidget->setCursor(Qt::ArrowCursor);
            }
        }
    }

    //do the underlining trick
    for (int i = 0; i < OOTreeWidget->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *t =    OOTreeWidget->topLevelItem(i);
        QFont f = t->font(0);
        if (t->isSelected())    f.setUnderline(true);
        else  f.setUnderline(false);
        t->setFont(0, f);
        OOunderlineChildren(t);
    }

    //and the selection stuff
    QList <QTreeWidgetItem *> t = OOTreeWidget->selectedItems();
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
        RefreshOO();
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
            OOTreeWidget->setCursor(Qt::PointingHandCursor);
        }
    }
}

void MainWindow::CleanseOO()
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
    RefreshOO();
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

/*Now mask copying stuff*/

void MainWindow::on_actionMaskCopy_selected_from_Previous_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    CopyingImpl cop;
    if (requireProject()->currentFile() == 0) Message("This is the first slice image in the dataset");
    else
    {
        cop.MaskCopy(requireProject()->currentFile() - 1, this);
        ResetUndo();
        //do advance/back
        if (requireProject()->editingOptions().masksMoveForward)
        {
            if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
            else SliderPos->setValue(requireProject()->currentFile() + 2);
        }
        else if (requireProject()->editingOptions().masksMoveBack)
        {
            if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
            else SliderPos->setValue(requireProject()->currentFile());
        }
    }
}

void MainWindow::on_actionMaskCopy_all_from_previous_triggered() //from current actually
{
    const ProjectSlices slices = requireProject()->slices();
    CopyingImpl cop;
    cop.MaskCopy(requireProject()->currentFile(), this);
    ResetUndo();
    //do advance/back
    if (requireProject()->editingOptions().masksMoveForward)
    {
        if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
        else SliderPos->setValue(requireProject()->currentFile() + 2);
    }
    else if (requireProject()->editingOptions().masksMoveBack)
    {
        if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
        else SliderPos->setValue(requireProject()->currentFile());
    }
}

void MainWindow::on_actionMaskCopy_selected_from_next_triggered() //from next actually
{
    const ProjectSlices slices = requireProject()->slices();
    CopyingImpl cop;
    if (requireProject()->currentFile() == slices.fileCount - 1) Message("This is the last slice image in the dataset");
    else
    {
        cop.MaskCopy(requireProject()->currentFile() + 1, this);

        //do advance/back
        if (requireProject()->editingOptions().masksMoveForward)
        {
            if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
            else SliderPos->setValue(requireProject()->currentFile() + 2);
        }
        else if (requireProject()->editingOptions().masksMoveBack)
        {
            if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
            else SliderPos->setValue(requireProject()->currentFile());
        }

        ResetUndo();
    }
}

void MainWindow::on_actionMaskCopy_all_from_next_triggered() //actually copy from selected to current
{
    const ProjectSlices slices = requireProject()->slices();
    CopyingImpl cop;
    if (SliceSelectorList->selectedItems().count() == 0 || SliceSelectorList->selectedItems().count() > 1 || (SliceSelectorList->selectedItems().count() == 1
                                                                                                              && SliceSelectorList->item(requireProject()->currentFile())->isSelected()))
        Message("Select ONE other slice to copy from");
    else
        for (int i = 0; i < slices.fileCount; i++)
            if (SliceSelectorList->item(i)->isSelected())
            {
                cop.MaskCopy2(i, this);

                //do advance/back
                if (requireProject()->editingOptions().masksMoveForward)
                {
                    if (requireProject()->currentFile() == slices.fileCount - 1) Message ("This is the last file - can't move forward!");
                    else SliderPos->setValue(requireProject()->currentFile() + 2);
                }
                else if (requireProject()->editingOptions().masksMoveBack)
                {
                    if (requireProject()->currentFile() == 0) Message ("This is the first file - can't move back!");
                    else SliderPos->setValue(requireProject()->currentFile());
                }
                ResetUndo();
            }
}

void MainWindow::on_actionMask_Advance_slice_after_copy_operation_toggled(bool )
{
    if (actionMask_Advance_slice_after_copy_operation->isChecked() )
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
            options.masksMoveForward = true;
        });
        actionMaskGo_back_one_slice_after_copy->setChecked(false);
    }
    else
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
        });
    }
}

void MainWindow::on_actionMaskGo_back_one_slice_after_copy_toggled(bool )
{
    if (actionMaskGo_back_one_slice_after_copy->isChecked() )
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveForward = false;
            options.masksMoveBack = true;
        });
        actionMask_Advance_slice_after_copy_operation->setChecked(false);
    }
    else
    {
        requireProject()->updateEditingOptions([](ProjectEditingOptions &options)
        {
            options.masksMoveBack = false;
        });
    }
}




void MainWindow::on_actionCreate_mask_from_curve_triggered()
{
    CopyingImpl cop;
    cop.CurvesToMasks(this);
}



void MainWindow::on_actionExport_DXF_triggered()
{
    // Reads the whole stack: queued writes first
    requireProject()->sliceWriter().flush();
    ExportDXF dialog(this);
    dialog.exec();
}


extern bool temptestflag;

void MainWindow::on_PosSpinBox_valueChanged(int val)
{
    SliderPos->setValue(val);
}

void MainWindow::Moveimage(int imageno)
//scroll bar moved - change the current image
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    const ProjectSlices slices = requireProject()->slices();

    if (!guiState().active()) return;
    if (requireProject()->currentFile() == imageno - 1) return; //can happen if moved by direct call to Moved_Image

    PosSpinBox->setValue(imageno);
    temptestflag = true;
    WriteAllData(requireProject()->currentFile());  //store before we move
    UndoTimer(); //write if any changes

    const bool storeUndo = !requireProject()->undoHistory().storingSuppressed(); //is Undo or Redo moving the slice? if not..
    if (storeUndo)
        StoreUndoEvent(new UndoEvent(requireProject()->currentFile(), imageno - 1)); //add the move event to undo list - store move FROM not to!
    requireProject()->setCurrentFile(imageno - 1);
    LoadAllData(-10000 + requireProject()->currentFile());
    if (previewWidget3D->isShowingPositionIndicator())
        previewWidget3D->update();

    //set my 'blank' starting point for undo
    if (storeUndo)
    {
        requireProject()->setMasksUndoDirty(true);
        requireProject()->setLocksUndoDirty(true);
        requireProject()->setCurvesUndoDirty(true);
        for (int i = 0; i < segmentCount; i++) segments[i]->UndoDirty = true;

        StoreUndoEvent(new UndoEvent(-1, -1));
        requireProject()->undoHistory().clearRedo(); //wipe the redo
        if (requireProject()->undoHistory().redoSteps().count() > 0) actionRedo->setEnabled(true);
        else actionRedo->setEnabled(false);
    }

    ShowImage(graphicsView);

    setWindowTitle("SPIERSEdit - " + requireProject()->settingsFileName() + " - " + slices.files[requireProject()->currentFile()]);
    SliceSelectorList->clearSelection();
    SliceSelectorList->item(requireProject()->currentFile())->setSelected(true);
    SliceSelectorList->scrollToItem(SliceSelectorList->item(requireProject()->currentFile())); //make sure selected is visible

    graphicsView->viewport()->repaint();

    if (this->actionGrey_out_curves_not_no_current_slice->isChecked()) RefreshCurves();
    temptestflag = false;
}

void MainWindow::on_actionGrey_out_curves_not_no_current_slice_triggered()
{
    RefreshCurves();
}

bool MainWindow::event ( QEvent *event )
{
    //new event handler
    bool b;
    //if (temptestflag)
    //{
    //  if (event->type()==QEvent::Paint) {qDebug()<<"Paint event"<<((QPaintEvent*) event)->rect(); return false;}
    //}
    b = QWidget::event(event);
    return b;
};

/**
 * @brief MainWindow::changeEvent
 * Catches QEvent::StyleChange (fired by QApplication::setStyle() during a live
 * theme switch) and rebuilds all tree widget rows so their inline icon pixmaps
 * reflect the newly active theme. The refresh is skipped when no dataset is
 * open, both to avoid operating on uninitialised state and because there is
 * nothing to update.
 */
void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::StyleChange && guiState().active())
    {
        RefreshMasks();
        RefreshSegments();
        RefreshOO();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::on_actionShow_position_slice_selector_toggled(bool tog)
{
    const ProjectSlices slices = requireProject()->slices();
    Q_UNUSED(tog);
    const bool show = actionShow_position_slice_selector->isChecked();
    requireProject()->updateDisplaySettings([show](ProjectDisplaySettings &display)
    {
        display.showSlicePosition = show;
    });
    for (int i = 0; i < slices.fileCount; i++)
        SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
}


void MainWindow::FixUpStretches()
{
    const ProjectSlices slices = requireProject()->slices();
    //check there IS an increasing sequence!
    int affectedslice = -1;
    requireProject()->updateSlices([&affectedslice](ProjectSlices &slices)
    {
        for (int i = 1; i < slices.fullFiles.count(); i++)
        {
            if (slices.fullStretches[i] <= slices.fullStretches[i - 1])
            {
                if (affectedslice == -1) affectedslice = i;
                do slices.fullStretches[i]++;
                while (slices.fullStretches[i] <= slices.fullStretches[i - 1]);
            }
        }
    });

    if (affectedslice != -1)
    {
        QString mess;
        QTextStream st(&mess);
        st << "This change will violate slice order (i.e. later slices will have a position value LOWER than earlier ones). To proceed SPIERS will have to modify position values for affected slices - is this OK?";
        if (QMessageBox::warning(this, "Change Slice Spacing", mess, QMessageBox::Ok | QMessageBox::Cancel)
                != QMessageBox::Ok)
        {
            requireProject()->updateSlices([this](ProjectSlices &slices)
            {
                slices.fullStretches = OldStretches;
            });
            return;
        }
    }

    //Redo Stretches from FullStretches
    requireProject()->updateSlices([](ProjectSlices &slices)
    {
        if (slices.zsparsity > 1)
        {
            slices.stretches.clear();
            for (int i = 0; i < slices.fullStretches.count(); i += slices.zsparsity)
            {
                slices.stretches.append(slices.fullStretches[i]);
            }
        }
        else slices.stretches = slices.fullStretches;
    });


    //It's OK - modify the box
    for (int i = 0; i < slices.fileCount; i++)
    {
        SliceSelectorList->item(i)->setText(TextForSliceSelectorBox(i));
    }

}


void MainWindow::on_actionChange_slice_spacing_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    // This is relative slice spacing
    if (SliceSelectorList->selectedItems().count() == 0)
    {
        Message("No slices selected!");
        return;
    }

    OldStretches = requireProject()->slices().fullStretches; // backup copy
    //TO DO - a warning if slice 0 is selected
    slicespacingdialogImpl dialog;
    dialog.exec();
    if (dialog.relative < 0) return;

    //OK, we have something to do!
    QList<bool> selected;
    for (int i = 0; i < slices.fileCount; i++)
    {
        selected.append(SliceSelectorList->item(i)->isSelected());
    }
    const double relative = dialog.relative;
    requireProject()->updateSlices([&selected, relative](ProjectSlices &slices)
    {
        if (selected[0]) slices.fullStretches[0] = relative;
        for (int i = 1; i < slices.fileCount; i++)
        {
            if (selected[i]) slices.fullStretches[i * slices.zsparsity] = slices.fullStretches[(i - 1) * slices.zsparsity] + relative;
        }
    });

    FixUpStretches();
}

void MainWindow::on_actionSet_slice_position_triggered()
{
    const ProjectSlices slices = requireProject()->slices();
    double lowvalue, currentvalue;
    if (SliceSelectorList->selectedItems().count() == 0)
    {
        Message("No slices selected!");
        return;
    }

    OldStretches = requireProject()->slices().fullStretches; // backup copy

    int firstsel = -1;
    for (int i = 0; i < slices.fileCount; i++)
        if (SliceSelectorList->item(i)->isSelected())
        {
            firstsel = i;
            break;
        }

    if (firstsel == -1) Error ("Internal error - failed to find selected slice");
    if (firstsel == 0) lowvalue = 0;
    else lowvalue = requireProject()->slices().fullStretches[(firstsel - 1) * slices.zsparsity] * (1.0 / requireProject()->slicePerMM());

    currentvalue = requireProject()->slices().fullStretches[firstsel * slices.zsparsity] * (1.0 / requireProject()->slicePerMM());

    bool ok;
    double NewPos = QInputDialog::getDouble(this, tr("New position"),
                                            tr("New position for first selected slice (others selected will be moved relative to the first slice):"),
                                            currentvalue, lowvalue + .001, 1000000, 3, &ok);
    if (ok)
    {
        double offset = (NewPos - currentvalue) * requireProject()->slicePerMM();
        QList<bool> selected;
        for (int i = 0; i < slices.fileCount; i++)
        {
            selected.append(SliceSelectorList->item(i)->isSelected());
        }
        requireProject()->updateSlices([&selected, offset](ProjectSlices &slices)
        {
            for (int i = 0; i < slices.fileCount; i++)
                if (selected[i]) slices.fullStretches[i * slices.zsparsity] += offset;
        });
    }
    FixUpStretches();
}


void MainWindow::on_SpinBoxRangeBase_valueChanged(int v )
{
    const QList<Segment *> segments = requireProject()->segments();
    if (guiState().active())
    {
        //if (v>=Segments[CurrentSegment]->RangeTop) v==Segments[CurrentSegment]->RangeTop-1;
        segments[requireProject()->currentSegment()]->RangeBase = v;
        if (v >= segments[requireProject()->currentSegment()]->RangeTop)
            SpinBoxRangeBase->setValue(segments[requireProject()->currentSegment()]->RangeTop - 1);
        else
            rangescene->Refresh();
        if (GenerateAuto->checkState()) GenButton();
    }
}

void MainWindow::on_SpinBoxRangeTop_valueChanged(int v)
{
    const QList<Segment *> segments = requireProject()->segments();
    if (guiState().active())
    {
        segments[requireProject()->currentSegment()]->RangeTop = v;
        //SpinBoxRangeBase->setMaximum(v-1);
        //SpinBoxRangeBase->setMaximum(Segments[CurrentSegment]->RangeTop-1);
        if (v <= segments[requireProject()->currentSegment()]->RangeBase)
            SpinBoxRangeTop->setValue(segments[requireProject()->currentSegment()]->RangeBase + 1);
        else
            rangescene->Refresh();
        if (GenerateAuto->checkState()) GenButton();
    }
}


void MainWindow::on_actionDistribute_over_range_triggered()
{
    const QList<Segment *> segments = requireProject()->segments();
    const int segmentCount = requireProject()->segmentCount();
    int count = 0;
    for (int i = 0; i < segmentCount; i++)
    {
        if (segments[i]->Activated && segments[i]->widgetitem != nullptr)
            if (segments[i]->widgetitem->isSelected()) count++;
    }
    if (count < 2) Message("Select as least two segments to distribute");
    else
    {
        DistributeDialogImpl dialog;
        dialog.exec();
        rangescene->Refresh();
    }
}


void MainWindow::on_actionMeasure_Volumes_triggered()
{
    ExportSPV exp;
    exp.MeasureVols();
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

                    //First set up undo point
                    MakeUndo("Interpolate");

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


void MainWindow::on_SetCentre_clicked()
{
    PixelBuffersLocker pixelsLocker;
    QImage &colourBuffer = requireProject()->colourArray();
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;
    CentreX->setValue(colourBuffer.width() / 2);
    CentreY->setValue(colourBuffer.height() / 2);
}

void MainWindow::on_Measure_clicked()
{
    const ProjectSlices slices = requireProject()->slices();
    if (slices.fileCount == 0) return;
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value()); //just in case
    bh->Measure(SliceSelectorList, CentreX->value(), CentreY->value(), labelHardeningData, HardeningRadiusSpinBox->value());
}


void MainWindow::on_ShowCenter_stateChanged(int arg1)
{
    if (arg1 == 0)
        centerIcon->ShowCenter(false);
    else
        centerIcon->ShowCenter(true);

}


void MainWindow::on_CentreX_valueChanged(int)
{
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}


void MainWindow::on_CentreY_valueChanged(int)
{
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_HardeningRadiusSpinBox_valueChanged(int)
{
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_AdjustRadialSpinBox_valueChanged(int)
{
    centerIcon->PlaceCenter(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value());
    bh->SetParams(CentreX->value(), CentreY->value(), HardeningRadiusSpinBox->value(), AdjustRadialSpinBox->value());
}

void MainWindow::on_spinGradientsDistMinEffect_valueChanged(int arg1)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDistValue = arg1;
    });
    DoGradientsUpdate();
}


void MainWindow::on_spinGradientsDistMaxEffect_valueChanged(int arg1)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDistValue = arg1;
    });
    DoGradientsUpdate();
}


void MainWindow::on_spinGradientsDistMin_valueChanged(int arg1)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMinDist = arg1;
    });
    DoGradientsUpdate();
}


void MainWindow::on_spinGradientsDistMax_valueChanged(int arg1)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientMaxDist = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_spinGradientsPointDensity_valueChanged(int arg1)
{
    requireProject()->updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.gradientDensity = arg1;
    });
    DoGradientsUpdate();
}

void MainWindow::on_chkGradientsPreview_toggled(bool checked)
{
    guiState().setGradientPreview(checked);
    DoGradientsUpdate();
}




void MainWindow::SetRadialCentreX(int v)
{
    CentreX->setValue(v);
}

void MainWindow::SetRadialCentreY(int v)
{
    CentreY->setValue(v);
}

void MainWindow::SetRadialRadius(int v)
{
    HardeningRadiusSpinBox->setValue(v);
}

void MainWindow::SetRadialAdjust(int v)
{
    AdjustRadialSpinBox->setValue(v);
}

int MainWindow::GetRadialCentreX()
{
    return CentreX->value();
}

int MainWindow::GetRadialCentreY()
{
    return CentreY->value();
}

int MainWindow::GetRadialRadius()
{
    return HardeningRadiusSpinBox->value();
}

int MainWindow::GetRadialAdjust()
{
    return AdjustRadialSpinBox->value();
}

void MainWindow::SetGradientDensity(int v)
{
    spinGradientsPointDensity->setValue(v);
}

void MainWindow::SetGradientMinDist(int v)
{
    spinGradientsDistMin->setValue(v);
}

void MainWindow::SetGradientMaxDist(int v)
{
    spinGradientsDistMax->setValue(v);
}

void MainWindow::SetGradientMinDistValue(int v)
{
    spinGradientsDistMinEffect->setValue(v);
}

void MainWindow::SetGradientMaxDistValue(int v)
{
    spinGradientsDistMaxEffect->setValue(v);
}
