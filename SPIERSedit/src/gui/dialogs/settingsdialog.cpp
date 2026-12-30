/**
 * @file
 * Source: Settings Dialog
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

#include "gui/dialogs/settingsdialog.h"
#include "app/guistate.h"
#include "io/slices/slicefiles.h"
#include "io/recompression.h"
#include "app/appsettings.h"
#include "app/globals.h"
#include "gui/dialogs/progressdialog.h"
#include "gui/mainwindow/mainwindow.h"
#include "../../../../SPIERScommon/src/themeselectorwidget.h"
#include "ml/mlinterface.h"

#include <QVBoxLayout>
#include <QMessageBox>

SettingsDialog::SettingsDialog(QWidget *parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setupUi(this);

    SpinBoxCache->setRange(AppSettings::CACHE_MEMORY_MIN_MB, AppSettings::CACHE_MEMORY_MAX_MB);
    SpinBoxUndo->setRange(AppSettings::UNDO_MEMORY_MIN_MB, AppSettings::UNDO_MEMORY_MAX_MB);
    SpinBoxCache->setValue(appSettings().cacheMemoryMB());
    spinBoxCacheMemMLGb->setValue(appSettings().mlCacheMemoryGB());
    SpinBoxUndo->setValue(appSettings().undoMemoryMB());
    SpinBoxUndoTimer->setValue(appSettings().undoTimerSeconds());
    BoxBackCache->setChecked(appSettings().backgroundCacheFilling());
    BoxRenderCache->setChecked(appSettings().renderCache());
    AutoSave->setValue(appSettings().autoSaveMinutes());
    SliderCacheCompression->setValue(appSettings().cacheCompressionLevel());
    SliderFileCompression->setValue(appSettings().fileCompressionLevel());
    PreviewPriorityCombo->setCurrentIndex(qBound(0, appSettings().previewPriority(), 2));

    BoxBackCache->setVisible(false);

    // Embed the shared theme selector into the placeholder widget from the .ui
    m_themeSelector = new ThemeSelectorWidget(this);
    QVBoxLayout *placeholderLayout = new QVBoxLayout(appearancePlaceholder);
    placeholderLayout->setContentsMargins(0, 0, 0, 0);
    placeholderLayout->addWidget(m_themeSelector);
}

void SettingsDialog::on_pushButton_clicked()
{
    //clear RUF list
    appSettings().clearRecentFiles();
    saveAppSettings();
    showMessageBox("List Cleared");
    pushButton->setEnabled(false);
}

void SettingsDialog::on_buttonBox_accepted()
{
    const ProjectPtr project = requireProject();
    appSettings().setCacheMemoryMB(SpinBoxCache->value());
    appSettings().setMlCacheMemoryGB(spinBoxCacheMemMLGb->value());
    g_mainWindow->mlInterface()->resizeCache();
    appSettings().setUndoMemoryMB(SpinBoxUndo->value());
    appSettings().setUndoTimerSeconds(SpinBoxUndoTimer->value());
    appSettings().setAutoSaveMinutes(AutoSave->value());
    appSettings().setPreviewPriority(PreviewPriorityCombo->currentIndex());
    appSettings().setBackgroundCacheFilling(BoxBackCache->isChecked());

    const bool rc = appSettings().renderCache();
    appSettings().setRenderCache(BoxRenderCache->isChecked());
    if (rc != appSettings().renderCache()) clearSliceCache(*project);

    if (SliderFileCompression->value() == 0) appSettings().setFileCompressionLevel(0);
    if (SliderFileCompression->value() == 1) appSettings().setFileCompressionLevel(1);
    if (SliderFileCompression->value() == 2) appSettings().setFileCompressionLevel(9);

    const int ccl = appSettings().cacheCompressionLevel();
    if (SliderCacheCompression->value() == 0) appSettings().setCacheCompressionLevel(0);
    if (SliderCacheCompression->value() == 1) appSettings().setCacheCompressionLevel(1);
    if (SliderCacheCompression->value() == 2) appSettings().setCacheCompressionLevel(9);
    if (ccl != appSettings().cacheCompressionLevel()) clearSliceCache(*project);

    // Save once every value is set
    saveAppSettings();

    // Apply theme immediately and save preference
    m_themeSelector->applyTheme();

    close();
}

void SettingsDialog::on_buttonBox_rejected()
{
    close();
}

void SettingsDialog::on_SliderFileCompression_valueChanged(int value)
{
    if (value == 0) LabelFileCompression->setText("Off");
    if (value == 1) LabelFileCompression->setText("Low");
    if (value == 2) LabelFileCompression->setText("High");
}

void SettingsDialog::on_SliderCacheCompression_valueChanged(int value)
{
    if (value == 0) LabelCacheCompression->setText("Off");;
    if (value == 1) LabelCacheCompression->setText("Low");
    if (value == 2) LabelCacheCompression->setText("High");
}

void SettingsDialog::on_RecompressFiles_pressed()
{
    const ProjectPtr project = requireProject();
    if (!guiState().active()) return;
    QString mess;
    if (SliderFileCompression->value() == 0)
        mess = "This will decompress ALL working files, increasing the disk space used. Are you sure?";
    if (SliderFileCompression->value() == 1)
        mess = "This will compress/decompress ALL working files to 'low' level. Are you sure?";
    if (SliderFileCompression->value() == 2)
        mess = "This will compress ALL working files to maximum level. Are you sure?";
    if (QMessageBox::question(this, "Recompress Files", mess, QMessageBox::Ok | QMessageBox::Cancel)
            == QMessageBox::Ok)
    {
        ProgressDialog cop;
        recompressWorkingFiles(*project, cop, SliderFileCompression->value());
    }//Do it!
}

void SettingsDialog::on_RecompressSourceFiles_pressed()
{
    const ProjectPtr project = requireProject();
    if (!guiState().active()) return;
    QString mess;
    if (SliderFileCompression->value() == 0)
        mess = "This will convert ALL source files to uncompressed 'bmp' format. Are you sure?";
    if (SliderFileCompression->value() == 1)
        mess = "This will convert ALL source files to compressed 'png' format. Are you sure?";
    if (SliderFileCompression->value() == 2)
        mess = "This will compress ALL source files to 'jpg' format. Although this is done at maximum fidelity, some slight image degradation is possible. Are you sure?";
    if (QMessageBox::question(this, "Recompress Files", mess, QMessageBox::Ok | QMessageBox::Cancel)
            == QMessageBox::Ok)
    {
        ProgressDialog cop;
        recompressSourceFiles(*project, cop, SliderFileCompression->value());
    }
}
