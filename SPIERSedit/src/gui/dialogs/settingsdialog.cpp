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

    spinBoxCache->setRange(AppSettings::CACHE_MEMORY_MIN_MB, AppSettings::CACHE_MEMORY_MAX_MB);
    spinBoxUndo->setRange(AppSettings::UNDO_MEMORY_MIN_MB, AppSettings::UNDO_MEMORY_MAX_MB);
    spinBoxCache->setValue(appSettings().cacheMemoryMB());
    spinBoxCacheMemMLGb->setValue(appSettings().mlCacheMemoryGB());
    spinBoxUndo->setValue(appSettings().undoMemoryMB());
    spinBoxUndoTimer->setValue(appSettings().undoTimerSeconds());
    boxBackCache->setChecked(appSettings().backgroundCacheFilling());
    boxRenderCache->setChecked(appSettings().renderCache());
    autoSave->setValue(appSettings().autoSaveMinutes());
    sliderCacheCompression->setValue(appSettings().cacheCompressionLevel());
    sliderFileCompression->setValue(appSettings().fileCompressionLevel());
    previewPriorityCombo->setCurrentIndex(qBound(0, appSettings().previewPriority(), 2));

    boxBackCache->setVisible(false);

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
    appSettings().setCacheMemoryMB(spinBoxCache->value());
    appSettings().setMlCacheMemoryGB(spinBoxCacheMemMLGb->value());
    g_mainWindow->mlInterface()->resizeCache();
    appSettings().setUndoMemoryMB(spinBoxUndo->value());
    appSettings().setUndoTimerSeconds(spinBoxUndoTimer->value());
    appSettings().setAutoSaveMinutes(autoSave->value());
    appSettings().setPreviewPriority(previewPriorityCombo->currentIndex());
    appSettings().setBackgroundCacheFilling(boxBackCache->isChecked());

    const bool rc = appSettings().renderCache();
    appSettings().setRenderCache(boxRenderCache->isChecked());
    if (rc != appSettings().renderCache()) clearSliceCache(*project);

    if (sliderFileCompression->value() == 0) appSettings().setFileCompressionLevel(0);
    if (sliderFileCompression->value() == 1) appSettings().setFileCompressionLevel(1);
    if (sliderFileCompression->value() == 2) appSettings().setFileCompressionLevel(9);

    const int ccl = appSettings().cacheCompressionLevel();
    if (sliderCacheCompression->value() == 0) appSettings().setCacheCompressionLevel(0);
    if (sliderCacheCompression->value() == 1) appSettings().setCacheCompressionLevel(1);
    if (sliderCacheCompression->value() == 2) appSettings().setCacheCompressionLevel(9);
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

void SettingsDialog::on_sliderFileCompression_valueChanged(int value)
{
    if (value == 0) labelFileCompression->setText("Off");
    if (value == 1) labelFileCompression->setText("Low");
    if (value == 2) labelFileCompression->setText("High");
}

void SettingsDialog::on_sliderCacheCompression_valueChanged(int value)
{
    if (value == 0) labelCacheCompression->setText("Off");;
    if (value == 1) labelCacheCompression->setText("Low");
    if (value == 2) labelCacheCompression->setText("High");
}

void SettingsDialog::on_recompressFilesButton_pressed()
{
    const ProjectPtr project = requireProject();
    if (!guiState().active()) return;
    QString mess;
    if (sliderFileCompression->value() == 0)
        mess = "This will decompress ALL working files, increasing the disk space used. Are you sure?";
    if (sliderFileCompression->value() == 1)
        mess = "This will compress/decompress ALL working files to 'low' level. Are you sure?";
    if (sliderFileCompression->value() == 2)
        mess = "This will compress ALL working files to maximum level. Are you sure?";
    if (QMessageBox::question(this, "Recompress Files", mess, QMessageBox::Ok | QMessageBox::Cancel)
            == QMessageBox::Ok)
    {
        ProgressDialog cop;
        recompressWorkingFiles(*project, cop, sliderFileCompression->value());
    }//Do it!
}

void SettingsDialog::on_recompressSourceFilesButton_pressed()
{
    const ProjectPtr project = requireProject();
    if (!guiState().active()) return;
    QString mess;
    if (sliderFileCompression->value() == 0)
        mess = "This will convert ALL source files to uncompressed 'bmp' format. Are you sure?";
    if (sliderFileCompression->value() == 1)
        mess = "This will convert ALL source files to compressed 'png' format. Are you sure?";
    if (sliderFileCompression->value() == 2)
        mess = "This will compress ALL source files to 'jpg' format. Although this is done at maximum fidelity, some slight image degradation is possible. Are you sure?";
    if (QMessageBox::question(this, "Recompress Files", mess, QMessageBox::Ok | QMessageBox::Cancel)
            == QMessageBox::Ok)
    {
        ProgressDialog cop;
        recompressSourceFiles(*project, cop, sliderFileCompression->value());
    }
}
