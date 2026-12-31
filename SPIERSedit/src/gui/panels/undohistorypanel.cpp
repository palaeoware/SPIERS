/**
 * @file
 * Source: Undo history panel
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

#include "app/appsettings.h"
#include "app/guistate.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/project.h"
#include "project/projectmanager.h"
#include "undo/projectundohistory.h"
#include "undo/undo.h"
#include "gui/panels/undohistorypanel.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

static constexpr int REFRESH_INTERVAL_MS = 300;    /// How often a shown panel checks the history for changes
static constexpr int ROW_LINE_PERCENT = 30;        /// The line between rows: this much of the text colour over the list background
static constexpr int ROW_PADDING = 3;              /// Space above and below each row's text, inside the lines
static constexpr int ROW_ROLE = Qt::UserRole;      /// Item data: the row's index in m_rows

namespace {

/**
 *
 * Draws each row as usual, with a little space above and below its two
 * lines of text and a thin line under it, so the steps do not run into
 * each other. The line's colour is mixed from the list's text and
 * background, so it shows in either theme.
 *
 **/
class UndoRowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem textOption(option);
        textOption.rect.adjust(0, ROW_PADDING, 0, -ROW_PADDING - 1);
        // The selection and hover background still cover the whole row
        QStyleOptionViewItem backgroundOption(option);
        initStyleOption(&backgroundOption, index);
        backgroundOption.text.clear();
        backgroundOption.icon = QIcon();
        const QWidget *widget = option.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &backgroundOption, painter, widget);
        QStyledItemDelegate::paint(painter, textOption, index);

        const QColor text = option.palette.color(QPalette::Text);
        const QColor base = option.palette.color(QPalette::Base);
        const QColor line((text.red() * ROW_LINE_PERCENT + base.red() * (100 - ROW_LINE_PERCENT)) / 100,
                          (text.green() * ROW_LINE_PERCENT + base.green() * (100 - ROW_LINE_PERCENT)) / 100,
                          (text.blue() * ROW_LINE_PERCENT + base.blue() * (100 - ROW_LINE_PERCENT)) / 100);
        painter->save();
        painter->setPen(line);
        painter->drawLine(option.rect.left(), option.rect.bottom(), option.rect.right(), option.rect.bottom());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        return QStyledItemDelegate::sizeHint(option, index) + QSize(0, 2 * ROW_PADDING + 1);
    }
};

}

UndoHistoryPanel::UndoHistoryPanel(MainWindow *mainWindow, QWidget *parent) :
    QWidget(parent),
    m_mainWindow(mainWindow)
{
    setObjectName(QStringLiteral("UndoHistoryPanel"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("UndoHistoryList"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setWordWrap(true);
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->setMinimumHeight(160);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setItemDelegate(new UndoRowDelegate(m_list));
    m_list->setToolTip(QStringLiteral("Oldest at the top; greyed steps can be redone. Double-click a step to restore it."));
    layout->addWidget(m_list, 1);

    m_restoreButton = new QPushButton(QStringLiteral("Restore"), this);
    m_restoreButton->setObjectName(QStringLiteral("UndoHistoryRestore"));
    m_restoreButton->setEnabled(false);
    layout->addWidget(m_restoreButton);

    m_stepsLabel = new QLabel(this);
    m_stepsLabel->setWordWrap(true);
    layout->addWidget(m_stepsLabel);

    m_memoryBar = new QProgressBar(this);
    m_memoryBar->setRange(0, 1000);
    m_memoryBar->setFormat(QStringLiteral("%p% of the limit"));
    m_memoryBar->setToolTip(QStringLiteral("Undo memory in use against the limit in Advanced settings"));
    layout->addWidget(m_memoryBar);

    m_memoryLabel = new QLabel(this);
    m_memoryLabel->setWordWrap(true);
    layout->addWidget(m_memoryLabel);

    m_clearButton = new QPushButton(QStringLiteral("Clear History"), this);
    m_clearButton->setObjectName(QStringLiteral("UndoHistoryClear"));
    m_clearButton->setToolTip(QStringLiteral("Delete every undo and redo step; the current state becomes the start"));
    layout->addWidget(m_clearButton);

    connect(m_restoreButton, &QPushButton::clicked, this, &UndoHistoryPanel::restoreSelected);
    connect(m_clearButton, &QPushButton::clicked, this, &UndoHistoryPanel::clearHistory);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &UndoHistoryPanel::updateRestoreButton);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item)
    {
        restoreRow(item->data(ROW_ROLE).toInt());
    });
    connect(m_list, &QListWidget::customContextMenuRequested, this, &UndoHistoryPanel::showContextMenu);
    connect(&m_refreshTimer, &QTimer::timeout, this, &UndoHistoryPanel::refreshIfChanged);
    m_refreshTimer.start(REFRESH_INTERVAL_MS);
    rebuild();
}

/**
 *
 * The rows follow what Undo and Redo do. Undo takes the newest step off the
 * undo list (and the step under it too if that is a slice change) and puts
 * back the step then newest; so an undo row covers one step or a step and
 * its slice change, and once restored the next step down is current. Redo
 * does the same the other way.
 *
 **/
QList<UndoHistoryPanel::Row> UndoHistoryPanel::rows(const ProjectUndoHistory &history)
{
    const QList<ProjectUndoHistory::Step> &undoSteps = history.undoSteps();
    const QList<ProjectUndoHistory::Step> &redoSteps = history.redoSteps();
    QList<Row> undoRows; // newest first
    int index = 0;
    while (undoSteps.count() - index >= 2)
    {
        const int covered = undoSteps[index + 1]->fileNumber >= 0 ? 2 : 1; // a slice change goes with the step after it
        // A trim can leave a slice change as the oldest step: the step after it is then the start
        if (index + covered >= undoSteps.count()) break;
        const UndoEvent *newest = undoSteps[index].data();
        Row row;
        row.kind = Row::Kind::Undo;
        row.label = newest->description;
        row.slice = newest->slice;
        row.created = newest->created;
        for (int step = index; step < index + covered; step++) row.bytes += undoSteps[step]->dataSize();
        row.target = undoSteps[index + covered].data();
        undoRows.append(row);
        index += covered;
    }

    QList<Row> result;
    if (index < undoSteps.count())
    {
        const UndoEvent *oldest = undoSteps[index].data();
        Row start;
        start.kind = Row::Kind::Start;
        start.label = oldest->description;
        start.slice = oldest->slice;
        start.created = oldest->created;
        start.bytes = oldest->dataSize();
        start.current = undoRows.isEmpty();
        result.append(start);
    }
    for (int row = undoRows.count() - 1; row >= 0; row--)
    {
        if (row == 0) undoRows[row].current = true;
        result.append(undoRows[row]);
    }

    index = 0;
    while (index < redoSteps.count())
    {
        const int covered = redoSteps[index]->fileNumber >= 0 && index + 1 < redoSteps.count() ? 2 : 1;
        const UndoEvent *reached = redoSteps[index + covered - 1].data();
        Row row;
        row.kind = Row::Kind::Redo;
        row.label = reached->description;
        row.slice = reached->slice;
        row.created = reached->created;
        for (int step = index; step < index + covered; step++) row.bytes += redoSteps[step]->dataSize();
        row.target = reached;
        result.append(row);
        index += covered;
    }
    return result;
}

void UndoHistoryPanel::refresh()
{
    rebuild();
}

void UndoHistoryPanel::refreshIfChanged()
{
    if (!isVisible()) return;
    const ProjectPtr project = currentProject();
    const qint64 limit = static_cast<qint64>(appSettings().undoMemoryMB()) * 1024 * 1024;
    if (project == m_shownProject.toStrongRef() && limit == m_shownLimit && (!project || project->undoHistory().revision() == m_shownRevision)) return;
    rebuild();
}

void UndoHistoryPanel::rebuild()
{
    const ProjectPtr project = currentProject();
    const qint64 limit = static_cast<qint64>(appSettings().undoMemoryMB()) * 1024 * 1024;
    m_shownProject = project;
    m_shownLimit = limit;
    m_shownRevision = project ? project->undoHistory().revision() : 0;
    m_rows = project ? rows(project->undoHistory()) : QList<Row>();

    const QLocale locale;
    m_list->clear();
    int undoCount = 0;
    int redoCount = 0;
    QListWidgetItem *currentItem = nullptr;
    for (int index = 0; index < m_rows.count(); index++)
    {
        const Row &row = m_rows[index];
        QString details = QStringLiteral("Slice %1, %2, %3").arg(row.slice + 1).arg(locale.toString(row.created.time(), QStringLiteral("HH:mm:ss")))
                          .arg(locale.formattedDataSize(row.bytes));
        QListWidgetItem *item = new QListWidgetItem(row.label + QLatin1Char('\n') + details, m_list);
        item->setData(ROW_ROLE, index);
        QFont font = item->font();
        switch (row.kind)
        {
        case Row::Kind::Start:
            item->setToolTip(QStringLiteral("The oldest state kept: it cannot be undone"));
            break;
        case Row::Kind::Undo:
            undoCount++;
            item->setToolTip(QStringLiteral("Restore: undo this change and every later one"));
            break;
        case Row::Kind::Redo:
            redoCount++;
            font.setItalic(true);
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            item->setToolTip(QStringLiteral("Restore: redo every change up to and including this one"));
            break;
        }
        if (row.current)
        {
            font.setBold(true);
            item->setToolTip(item->toolTip() + QStringLiteral(" (the current state)"));
            currentItem = item;
        }
        item->setFont(font);
    }
    if (currentItem) m_list->scrollToItem(currentItem);

    const qint64 used = project ? project->undoHistory().totalSize() : 0;
    m_stepsLabel->setText(QStringLiteral("Undo steps: %1\nRedo steps: %2").arg(undoCount).arg(redoCount));
    QString memory = QStringLiteral("Memory used: %1\nLimit: %2\n").arg(locale.formattedDataSize(used), locale.formattedDataSize(limit));
    if (used <= limit) memory += QStringLiteral("Remaining: %1").arg(locale.formattedDataSize(limit - used));
    else memory += QStringLiteral("Over the limit by %1 (the newest steps are always kept)").arg(locale.formattedDataSize(used - limit));
    m_memoryLabel->setText(memory);
    m_memoryBar->setValue(limit > 0 ? static_cast<int>(qMin<qint64>(1000, used * 1000 / limit)) : 0);
    const bool usable = project && guiState().active();
    m_list->setEnabled(usable);
    m_clearButton->setEnabled(usable);
    updateRestoreButton();
}

bool UndoHistoryPanel::restoreRow(int index)
{
    // Rows drawn before the history changed may name steps that are gone (and whose address a new step reuses)
    const ProjectPtr project = currentProject();
    if (!project || project != m_shownProject.toStrongRef() || project->undoHistory().revision() != m_shownRevision)
    {
        rebuild();
        return false;
    }
    if (index < 0 || index >= m_rows.count() || !m_rows[index].target) return false;
    const bool restored = m_mainWindow->restoreUndoHistoryTo(m_rows[index].target);
    rebuild();
    return restored;
}

void UndoHistoryPanel::restoreSelected()
{
    const QList<QListWidgetItem *> selected = m_list->selectedItems();
    if (!selected.isEmpty()) restoreRow(selected.first()->data(ROW_ROLE).toInt());
}

void UndoHistoryPanel::clearHistory()
{
    if (!currentProject() || !guiState().active()) return;
    if (QMessageBox::question(this, QStringLiteral("Clear Undo History"),
                              QStringLiteral("Delete every undo and redo step? The current state becomes the start of the history. This cannot be undone."),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    m_mainWindow->resetUndo();
    rebuild();
}

void UndoHistoryPanel::showContextMenu(const QPoint &position)
{
    QListWidgetItem *item = m_list->itemAt(position);
    if (!item) return;
    const int index = item->data(ROW_ROLE).toInt();
    if (index < 0 || index >= m_rows.count() || !m_rows[index].target) return;
    QMenu menu(this);
    QAction *restore = menu.addAction(m_rows[index].kind == Row::Kind::Redo ? QStringLiteral("Restore (redo up to here)")
                                      : QStringLiteral("Restore (undo back to before this)"));
    if (menu.exec(m_list->viewport()->mapToGlobal(position)) == restore) restoreRow(index);
}

void UndoHistoryPanel::updateRestoreButton()
{
    const QList<QListWidgetItem *> selected = m_list->selectedItems();
    const int index = selected.isEmpty() ? -1 : selected.first()->data(ROW_ROLE).toInt();
    const bool restorable = index >= 0 && index < m_rows.count() && m_rows[index].target;
    m_restoreButton->setEnabled(restorable && m_list->isEnabled());
    if (!restorable) m_restoreButton->setToolTip(QStringLiteral("Select a step to restore"));
    else if (m_rows[index].kind == Row::Kind::Redo) m_restoreButton->setToolTip(QStringLiteral("Redo every change up to and including the selected one"));
    else m_restoreButton->setToolTip(QStringLiteral("Undo the selected change and every later one"));
}

void UndoHistoryPanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) rebuild(); // the redo rows' grey comes from the palette
}

QListWidget *UndoHistoryPanel::list() const
{
    return m_list;
}

QPushButton *UndoHistoryPanel::restoreButton() const
{
    return m_restoreButton;
}

QPushButton *UndoHistoryPanel::clearButton() const
{
    return m_clearButton;
}

QString UndoHistoryPanel::summaryText() const
{
    return m_stepsLabel->text() + QLatin1Char('\n') + m_memoryLabel->text();
}
