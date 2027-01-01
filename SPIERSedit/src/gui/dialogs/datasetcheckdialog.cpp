/**
 * @file
 * Source: The dialog that shows what the dataset check found and what to do about it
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

#include "gui/dialogs/datasetcheckdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

/// Most rows a list or table shows before it scrolls
constexpr int ROWS_SHOWN = 8;

/// A read-only cell showing @p text, right-aligned for numbers
QTableWidgetItem *cell(const QString &text, bool number)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsEnabled);
    if (number)
    {
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    return item;
}

/// @p label wrapped, added to @p layout
void addText(QVBoxLayout *layout, const QString &text)
{
    QLabel *label = new QLabel(text);
    label->setWordWrap(true);
    layout->addWidget(label);
}

}

DatasetCheckDialog::DatasetCheckDialog(const DatasetCheckResult &result, const QStringList &maskNames, Purpose purpose, QWidget *parent)
    : QDialog(parent),
      m_result(result),
      m_numbers(result.unknownMaskNumbers.keys()),
      m_maskNames(maskNames)
{
    setWindowTitle(QStringLiteral("Dataset check"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QString intro = QStringLiteral("The check of this project's files found the problems below. Choose what to do about each: "
                                   "ticked, it is fixed; unticked, it is left as it is and the check runs again next time the project opens.");
    if (purpose == Purpose::Opening)
    {
        intro += QStringLiteral("\n\nStop opens nothing and changes nothing, so you can go away and contemplate your life choices.");
    }
    addText(layout, intro);

    if (!m_numbers.isEmpty())
    {
        addMaskNumbersSection(layout);
    }
    if (!result.workingFileProblems.isEmpty())
    {
        m_fixWorkingFiles = addFilesSection(layout, QStringLiteral("Masks and locks files that do not fit the slices"),
                                            QStringLiteral("These files are not the slices' size, or cannot be read. The editor reads them as if "
                                                           "they were, which can show garbage or fail. Setting a file aside renames it "
                                                           "(name.damaged, so it can still be looked at); that slice's masks or locks then "
                                                           "read as blank."),
                                            result.workingFileProblems, QStringLiteral("Set these files aside"));
        m_fixWorkingFiles->setObjectName(QStringLiteral("fixWorkingFilesBox"));
    }
    if (!result.segmentImageProblems.isEmpty())
    {
        m_fixSegments = addFilesSection(layout, QStringLiteral("Segment images that do not fit the slices"),
                                        QStringLiteral("These segment images are not the slices' size, not greyscale images of one byte a "
                                                       "pixel, or cannot be read. Left, the editor asks about each when it meets it. Setting "
                                                       "a file aside renames it (name.damaged); that slice's segment then reads as empty, "
                                                       "and Generate can make it again."),
                                        result.segmentImageProblems, QStringLiteral("Set these files aside"));
        m_fixSegments->setObjectName(QStringLiteral("fixSegmentImagesBox"));
    }
    if (!result.sourceImageProblems.isEmpty())
    {
        addFilesSection(layout, QStringLiteral("Source images with problems"),
                        QStringLiteral("Nothing here can fix these: put the right files in place. Until then the editor asks about each "
                                       "when it meets it, and can show the slice black instead."),
                        result.sourceImageProblems, QString());
    }

    QDialogButtonBox *buttons = new QDialogButtonBox(this);
    m_applyButton = buttons->addButton(purpose == Purpose::Opening ? QStringLiteral("Apply and open") : QStringLiteral("Apply"),
                                       QDialogButtonBox::AcceptRole);
    m_stopButton = buttons->addButton(purpose == Purpose::Opening ? QStringLiteral("Stop") : QStringLiteral("Cancel"), QDialogButtonBox::RejectRole);
    m_applyButton->setObjectName(QStringLiteral("applyButton"));
    m_stopButton->setObjectName(QStringLiteral("stopButton"));
    m_stopButton->setDefault(true); // Enter changes nothing
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addStretch(); // spare height goes below the sections, not into their texts
    layout->addWidget(buttons);

    relabelNewMasks();
    resize(qMax(width(), 680), height());
}

/// The section of the mask numbers the project lacks: a row each, with its Write as choice
void DatasetCheckDialog::addMaskNumbersSection(QVBoxLayout *layout)
{
    const QLocale locale;
    QGroupBox *box = new QGroupBox(QStringLiteral("Mask numbers the project does not have"), this);
    QVBoxLayout *inside = new QVBoxLayout(box);
    addText(inside, QStringLiteral("%1 masks files hold mask numbers this project does not have (it has masks 0 to %2). This happens when "
                                   "masks files are copied in from another project, the .spe file is put back from an older copy, or "
                                   "SPIERSedit stopped before the project was saved. Left, these pixels show as mask 0 and are saved as "
                                   "mask 0 whenever their slice is changed. Fixed, the masks files holding them are rewritten as chosen "
                                   "below. Writing a number as an existing mask, or as mask 0, joins its pixels to that mask for good.")
            .arg(locale.toString(m_result.filesWithUnknownMasks.size()), locale.toString(m_maskNames.size() - 1)));

    m_table = new QTableWidget(static_cast<int>(m_numbers.size()), 4, box);
    m_table->setObjectName(QStringLiteral("unknownMasksTable"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("Number in files"), QStringLiteral("Slices"), QStringLiteral("Pixels"), QStringLiteral("Write as")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->horizontalHeader()->setSectionResizeMode(WRITE_AS_COLUMN, QHeaderView::Stretch);
    for (int row = 0; row < m_numbers.size(); row++)
    {
        const int number = m_numbers.at(row);
        const UnknownMaskNumber use = m_result.unknownMaskNumbers.value(number);
        m_table->setItem(row, 0, cell(QString::number(number), true));
        m_table->setItem(row, 1, cell(locale.toString(use.slices), true));
        m_table->setItem(row, 2, cell(locale.toString(use.pixels), true));

        QComboBox *choice = new QComboBox(m_table);
        choice->addItem(QStringLiteral("New mask"), NEW_MASK);
        for (int mask = 0; mask < m_maskNames.size(); mask++)
        {
            const QString name = mask == 0 ? QStringLiteral("%1: %2 (background)") : QStringLiteral("%1: %2");
            choice->addItem(name.arg(mask).arg(m_maskNames.at(mask)), mask);
        }
        choice->setToolTip(QStringLiteral("What mask number %1 becomes in the masks files").arg(number));
        connect(choice, &QComboBox::currentIndexChanged, this, &DatasetCheckDialog::relabelNewMasks);
        m_table->setCellWidget(row, WRITE_AS_COLUMN, choice);
    }
    m_table->resizeColumnsToContents();
    m_table->resizeRowsToContents();
    // As tall as its rows (the choice boxes make them taller than text), up to ROWS_SHOWN; more scroll
    int tableHeight = m_table->horizontalHeader()->sizeHint().height() + 2 * m_table->frameWidth();
    for (int row = 0; row < qMin(static_cast<int>(m_numbers.size()), ROWS_SHOWN); row++) tableHeight += m_table->rowHeight(row);
    m_table->setFixedHeight(tableHeight);
    inside->addWidget(m_table);

    m_fixNumbers = new QCheckBox(QStringLiteral("Rewrite the masks files as chosen"), box);
    m_fixNumbers->setObjectName(QStringLiteral("fixMaskNumbersBox"));
    m_fixNumbers->setChecked(true);
    connect(m_fixNumbers, &QCheckBox::toggled, m_table, &QWidget::setEnabled);
    inside->addWidget(m_fixNumbers);
    layout->addWidget(box);
}

/**
 *
 * A section listing @p problems under @p title and @p text, with a Fix tick
 * box labelled @p fixText (ticked), returned; none if @p fixText is empty.
 *
 **/
QCheckBox *DatasetCheckDialog::addFilesSection(QVBoxLayout *layout, const QString &title, const QString &text, const QList<DatasetProblem> &problems,
                                               const QString &fixText)
{
    QGroupBox *box = new QGroupBox(QStringLiteral("%1 (%2)").arg(title, QLocale().toString(problems.size())), this);
    QVBoxLayout *inside = new QVBoxLayout(box);
    addText(inside, text);
    QListWidget *list = new QListWidget(box);
    for (const DatasetProblem &problem : problems)
    {
        QListWidgetItem *item = new QListWidgetItem(QStringLiteral("%1 %2").arg(QFileInfo(problem.file).fileName(), problem.what), list);
        item->setToolTip(problem.file);
    }
    // As tall as its lines, up to ROWS_SHOWN; more scroll
    const int lines = qBound(1, static_cast<int>(problems.size()), ROWS_SHOWN);
    list->setFixedHeight(lines * qMax(list->sizeHintForRow(0), list->fontMetrics().height()) + 2 * list->frameWidth() + 2);
    inside->addWidget(list);
    QCheckBox *fix = nullptr;
    if (!fixText.isEmpty())
    {
        fix = new QCheckBox(fixText, box);
        fix->setChecked(true);
        inside->addWidget(fix);
    }
    layout->addWidget(box);
    return fix;
}

QComboBox *DatasetCheckDialog::writeAsBox(int row) const
{
    return qobject_cast<QComboBox *>(m_table->cellWidget(row, WRITE_AS_COLUMN));
}

/// Numbers the rows choosing a new mask in order, on from the project's last mask
void DatasetCheckDialog::relabelNewMasks()
{
    int next = static_cast<int>(m_maskNames.size());
    for (int row = 0; row < m_numbers.size(); row++)
    {
        QComboBox *choice = writeAsBox(row);
        const QSignalBlocker blocker(choice);
        choice->setItemText(0, choice->currentData().toInt() == NEW_MASK ? QStringLiteral("New mask %1").arg(next++) : QStringLiteral("New mask"));
    }
}

DatasetFix DatasetCheckDialog::chosenFix(qsizetype pixelCount) const
{
    DatasetFix fix;
    fix.pixelCount = pixelCount;
    const bool fixNumbers = m_fixNumbers != nullptr && m_fixNumbers->isChecked();
    const bool fixWorkingFiles = m_fixWorkingFiles != nullptr && m_fixWorkingFiles->isChecked();
    const bool fixSegments = m_fixSegments != nullptr && m_fixSegments->isChecked();

    if (fixNumbers)
    {
        int next = static_cast<int>(m_maskNames.size());
        for (int row = 0; row < m_numbers.size(); row++)
        {
            const int number = m_numbers.at(row);
            const int target = writeAsBox(row)->currentData().toInt();
            if (target == NEW_MASK)
            {
                fix.mapping.insert(number, next++);
                fix.newMaskNames.append(QStringLiteral("Unknown mask %1").arg(number));
            }
            else
            {
                fix.mapping.insert(number, target);
            }
        }
        fix.maskFiles = m_result.filesWithUnknownMasks;
    }
    if (fixWorkingFiles)
    {
        for (const DatasetProblem &problem : m_result.workingFileProblems)
        {
            fix.workingFilesAside.append(problem.file);
        }
    }
    if (fixSegments)
    {
        for (const DatasetProblem &problem : m_result.segmentImageProblems)
        {
            fix.segmentFilesAside.append(problem.file);
        }
    }

    // A check passes when it found nothing, or all it found is fixed. Masks files that cannot be read were not
    // checked for numbers either: mask numbers pass only once they are dealt with too.
    const bool workingFilesPass = m_result.workingFileProblems.isEmpty() || fixWorkingFiles;
    for (const QString &check : m_result.checksRun)
    {
        bool passes = true;
        if (check == QStringLiteral(DATASET_CHECK_MASK_NUMBERS))
        {
            passes = (m_numbers.isEmpty() || fixNumbers) && workingFilesPass;
        }
        else if (check == QStringLiteral(DATASET_CHECK_WORKING_FILE_SIZES))
        {
            passes = workingFilesPass;
        }
        else if (check == QStringLiteral(DATASET_CHECK_SEGMENT_IMAGES))
        {
            passes = m_result.segmentImageProblems.isEmpty() || fixSegments;
        }
        else if (check == QStringLiteral(DATASET_CHECK_SOURCE_IMAGES))
        {
            passes = m_result.sourceImageProblems.isEmpty();
        }
        fix.passed.insert(check, passes);
    }
    return fix;
}

QTableWidget *DatasetCheckDialog::maskNumbersTable() const
{
    return m_table;
}

QCheckBox *DatasetCheckDialog::fixMaskNumbersBox() const
{
    return m_fixNumbers;
}

QCheckBox *DatasetCheckDialog::fixWorkingFilesBox() const
{
    return m_fixWorkingFiles;
}

QCheckBox *DatasetCheckDialog::fixSegmentImagesBox() const
{
    return m_fixSegments;
}

QPushButton *DatasetCheckDialog::applyButton() const
{
    return m_applyButton;
}

QPushButton *DatasetCheckDialog::stopButton() const
{
    return m_stopButton;
}
