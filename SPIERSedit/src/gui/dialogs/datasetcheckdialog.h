/**
 * @file
 * Header: The dialog that shows what the dataset check found and what to do about it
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

#ifndef DATASETCHECKDIALOG_H
#define DATASETCHECKDIALOG_H

#include "io/datasetcheck.h"

#include <QDialog>
#include <QList>
#include <QMap>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

/**
 *
 * Shows what checkDatasetFiles() found, a section for each kind of problem,
 * and lets the user choose for each whether to fix it (ticked by default) or
 * leave it as it is:
 *
 * - mask numbers the project lacks: a row each, with the slices and pixels
 *   holding it, and what it becomes: a new mask (the default, numbered on
 *   from the project's last mask), one of the project's masks, or mask 0;
 * - masks and locks files of the wrong size or unreadable: set aside (they
 *   then read as blank);
 * - segment images of the wrong size or format, or unreadable: set aside
 *   (they then read as empty segments);
 * - source images with problems: listed only, nothing can fix them here.
 *
 * Opening a project the buttons are Apply and open, and Stop (the project
 * stays closed); checking the open project, Apply and Cancel. Accepted,
 * chosenFix() says what to do.
 *
 **/
class DatasetCheckDialog : public QDialog
{
    Q_OBJECT

public:
    /// When the dialog is shown
    enum class Purpose
    {
        Opening, /// Opening or importing a project: Stop leaves it unopened
        Checking /// Checking the open project: Cancel changes nothing
    };

    /// @p maskNames: the project's masks, in number order
    DatasetCheckDialog(const DatasetCheckResult &result, const QStringList &maskNames, Purpose purpose, QWidget *parent = nullptr);

    /// What the user chose, as a fix to apply (@p pixelCount: bytes of an uncompressed masks file)
    DatasetFix chosenFix(qsizetype pixelCount) const;

    /// The unknown mask numbers' table (null if none): a row each, the Write as choice a QComboBox in WRITE_AS_COLUMN (for tests)
    QTableWidget *maskNumbersTable() const;
    /// The Fix tick box of the unknown mask numbers (null if none)
    QCheckBox *fixMaskNumbersBox() const;
    /// The Fix tick box of the masks and locks files (null if none)
    QCheckBox *fixWorkingFilesBox() const;
    /// The Fix tick box of the segment images (null if none)
    QCheckBox *fixSegmentImagesBox() const;
    /// The button that applies (accepts)
    QPushButton *applyButton() const;
    /// The button that stops or cancels (rejects)
    QPushButton *stopButton() const;

    /// The column of the Write as choice
    static constexpr int WRITE_AS_COLUMN = 3;
    /// A Write as item's value for a new mask (the others hold the mask number)
    static constexpr int NEW_MASK = -1;

private:
    void addMaskNumbersSection(QVBoxLayout *layout);
    QCheckBox *addFilesSection(QVBoxLayout *layout, const QString &title, const QString &text, const QList<DatasetProblem> &problems,
                               const QString &fixText);
    void relabelNewMasks();
    QComboBox *writeAsBox(int row) const;

    DatasetCheckResult m_result;             /// What the check found
    QList<int> m_numbers;                    /// The unknown mask numbers, a row each, lowest first
    QStringList m_maskNames;                 /// The project's masks
    QTableWidget *m_table = nullptr;         /// The unknown mask numbers' rows
    QCheckBox *m_fixNumbers = nullptr;
    QCheckBox *m_fixWorkingFiles = nullptr;
    QCheckBox *m_fixSegments = nullptr;
    QPushButton *m_applyButton = nullptr;
    QPushButton *m_stopButton = nullptr;
};

#endif // DATASETCHECKDIALOG_H
