/**
 * @file
 * Source: NewProjectDialog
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

#include <QFileDialog>
#include <QDir>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include "gui/dialogs/newprojectdialog.h"

NewProjectDialog::NewProjectDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f), isNewProject(false)
{
    setupUi(this);

    connect(buttonBox, &QDialogButtonBox::accepted, this, &NewProjectDialog::OK_Click);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &NewProjectDialog::Cancel_Click);

    // Set default units to mm (index 2)
    ComboVoxelUnit->setCurrentIndex(2);
    ComboXYUnit->setCurrentIndex(2);
    ComboZUnit->setCurrentIndex(2);

    // Hide new-project-only controls
    GroupFiles->setVisible(false);
    LabelDownsample->setVisible(false);
    spinBox->setVisible(false);
    spinBoxZ->setVisible(false);
    CheckMirrored->setVisible(false);
    CheckMirrored->setChecked(true);
    GroupSpacing->setVisible(false);

    Cancelled = true;
}

/**
 *
 * The file list clears its model while the dialog's children are deleted,
 * after the line edit updateOkButton() reads is gone: stop listening first.
 *
 **/
NewProjectDialog::~NewProjectDialog()
{
    disconnect(listFiles->model(), nullptr, this, nullptr);
}

void NewProjectDialog::HideCopy()
{
    isNewProject = true;
    setWindowTitle("New Project");
    GroupFiles->setVisible(true);
    LabelDownsample->setVisible(true);
    spinBox->setVisible(true);
    spinBoxZ->setVisible(true);
    CheckMirrored->setVisible(true);
    GroupSpacing->setVisible(true);

    // Disable OK until filename is filled and ≥2 images are listed
    QAbstractItemModel *model = listFiles->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &NewProjectDialog::updateOkButton);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &NewProjectDialog::updateOkButton);
    connect(model, &QAbstractItemModel::modelReset, this, &NewProjectDialog::updateOkButton);
    connect(lineEdit, &QLineEdit::textChanged, this, &NewProjectDialog::updateOkButton);
    updateOkButton();

    adjustSize();
}

void NewProjectDialog::updateOkButton()
{
    bool ok = !lineEdit->text().trimmed().isEmpty() && listFiles->count() >= 2;
    buttonBox->button(QDialogButtonBox::Ok)->setEnabled(ok);
}

void NewProjectDialog::OK_Click()
{
    fname = lineEdit->text();
    notes = textEdit->toPlainText();
    Cancelled = false;
    close();
}

void NewProjectDialog::Cancel_Click()
{
    Cancelled = true;
    close();
}

void NewProjectDialog::on_ButtonAddFiles_clicked()
{
    QStringList newFiles = QFileDialog::getOpenFileNames(
                               this,
                               "Select source images",
                               QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
                               "Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)");

    for (const QString &f : newFiles)
    {
        // Avoid duplicates
        QList<QListWidgetItem *> existing = listFiles->findItems(f, Qt::MatchExactly);
        if (existing.isEmpty())
            listFiles->addItem(f);
    }
    listFiles->sortItems();
}

void NewProjectDialog::on_ButtonAddDir_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(
                      this,
                      "Select directory containing source images",
                      QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));

    if (dir.isEmpty())
        return;

    QDir d(dir);
    QStringList filters;
    filters << "*.png" << "*.jpg" << "*.jpeg" << "*.bmp" << "*.tif" << "*.tiff";
    QStringList entries = d.entryList(filters, QDir::Files, QDir::Name);

    for (const QString &entry : entries)
    {
        QString fullPath = d.filePath(entry);
        QList<QListWidgetItem *> existing = listFiles->findItems(fullPath, Qt::MatchExactly);
        if (existing.isEmpty())
            listFiles->addItem(fullPath);
    }
    listFiles->sortItems();
}

void NewProjectDialog::on_ButtonRemove_clicked()
{
    qDeleteAll(listFiles->selectedItems());
}

void NewProjectDialog::on_ButtonClear_clicked()
{
    listFiles->clear();
}

void NewProjectDialog::on_RadioIsotropic_toggled(bool checked)
{
    StackedSpacing->setCurrentIndex(checked ? 0 : 1);
}

QStringList NewProjectDialog::getFiles() const
{
    QStringList result;
    for (int i = 0; i < listFiles->count(); ++i)
        result.append(listFiles->item(i)->text());
    return result;
}

// Returns the conversion factor from the given unit index to millimetres.
// Indices: 0=m, 1=cm, 2=mm, 3=um, 4=nm
double NewProjectDialog::unitToMM(int unitIndex)
{
    static const double factors[] = {1000.0, 10.0, 1.0, 0.001, 0.000001};
    if (unitIndex < 0 || unitIndex > 4) return 1.0;
    return factors[unitIndex];
}

double NewProjectDialog::pixPerMM() const
{
    if (RadioIsotropic->isChecked())
    {
        double sizeInMM = SpinVoxelSize->value() * unitToMM(ComboVoxelUnit->currentIndex());
        return (sizeInMM > 0.0) ? (1.0 / sizeInMM) : 1.0;
    }
    else
    {
        double xyInMM = SpinXYSize->value() * unitToMM(ComboXYUnit->currentIndex());
        return (xyInMM > 0.0) ? (1.0 / xyInMM) : 1.0;
    }
}

double NewProjectDialog::slicePerMM() const
{
    if (RadioIsotropic->isChecked())
    {
        double sizeInMM = SpinVoxelSize->value() * unitToMM(ComboVoxelUnit->currentIndex());
        return (sizeInMM > 0.0) ? (1.0 / sizeInMM) : 1.0;
    }
    else
    {
        double zInMM = SpinZSize->value() * unitToMM(ComboZUnit->currentIndex());
        return (zInMM > 0.0) ? (1.0 / zInMM) : 1.0;
    }
}
