/**
 * @file
 * Source: Mlupdateblockingdialog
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
// MLUpdateBlockingDialog.cpp

//A ChatGPT special!

#include "gui/dialogs/mlupdateblockingdialog.h"
#include "gui/mainwindow/mainwindow.h"
#include "ml/mlprogress.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFont>
#include <QLabel>
#include <QPoint>
#include <QRect>
#include <QVBoxLayout>
#include <QWidget>
#include <QPushButton>

MLUpdateBlockingDialog *MLUpdateBlockingDialog::s_instance = nullptr;
int MLUpdateBlockingDialog::s_animationState = 0;
QString MLUpdateBlockingDialog::s_highLevelBaseText;
QString MLUpdateBlockingDialog::s_detailText;

MLUpdateBlockingDialog::MLUpdateBlockingDialog(QWidget *parent)
    : QDialog(parent),
      m_highLevelLabel(new QLabel(this)),
      m_detailLabel(new QLabel(this))
{
    setWindowTitle("Working");

    setWindowModality(Qt::ApplicationModal);

    // Remove close/help buttons, and keep the dialog above its parent.
    setWindowFlags(windowFlags()
                   & ~Qt::WindowCloseButtonHint
                   & ~Qt::WindowContextHelpButtonHint
                   | Qt::WindowStaysOnTopHint);

    m_highLevelLabel->setWordWrap(true);
    m_highLevelLabel->setMinimumWidth(420);
    m_highLevelLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    QFont highFont = m_highLevelLabel->font();
    highFont.setPointSize(highFont.pointSize() + 1);
    highFont.setBold(true);
    m_highLevelLabel->setFont(highFont);

    m_detailLabel->setWordWrap(true);
    m_detailLabel->setMinimumWidth(420);
    m_detailLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    QPushButton *cancelBtn = new QPushButton("Cancel", this);

    connect(cancelBtn, &QPushButton::clicked,
            this, &MLUpdateBlockingDialog::Cancelled);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(m_highLevelLabel);
    layout->addWidget(m_detailLabel);
    layout->addWidget(cancelBtn);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    setLayout(layout);

    m_highLevelLabel->setText("Working.");
    m_detailLabel->setText(QString());

    adjustSize();
    setFixedSize(sizeHint());
}

void MLUpdateBlockingDialog::setHighLevelStatusText(const QString &text)
{
    m_highLevelLabel->setText(text);
}

void MLUpdateBlockingDialog::setDetailStatusText(const QString &text)
{
    m_detailLabel->setText(text);
}

QString MLUpdateBlockingDialog::animatedText(const QString &baseText)
{
    QString dots;

    switch (s_animationState)
    {
    case 0:
        dots = ".";
        break;
    case 1:
        dots = "..";
        break;
    case 2:
        dots = "...";
        break;
    default:
        dots = "";
        break;
    }

    s_animationState = (s_animationState + 1) % 4;
    return baseText + dots;
}

void MLUpdateBlockingDialog::Cancelled()
{
    qDebug() << "cancelled";
    cancelled = true;
}

void MLUpdateBlockingDialog::applyCurrentTexts()
{
    setHighLevelStatusText(animatedText(s_highLevelBaseText));
    setDetailStatusText(s_detailText);
}

void MLUpdateBlockingDialog::refreshAndProcessEvents()
{
    applyCurrentTexts();

    m_highLevelLabel->repaint();
    m_detailLabel->repaint();
    repaint();

    QCoreApplication::processEvents(); //QEventLoop::ExcludeUserInputEvents
}

void MLUpdateBlockingDialog::centerOverParent()
{
    QWidget *p = parentWidget();
    if (!p)
        return;

    QRect parentGeom = p->frameGeometry();
    QPoint center = parentGeom.center();

    move(center.x() - width() / 2,
         center.y() - height() / 2);
}

void MLUpdateBlockingDialog::showDialog(QWidget *parent,
                                        const QString &highLevelText,
                                        const QString &detailText,
                                        const QString &windowTitle)
{
    if (!s_instance)
        s_instance = new MLUpdateBlockingDialog(parent);

    s_instance->setWindowTitle(windowTitle);

    s_animationState = 0;
    s_highLevelBaseText = highLevelText;
    s_detailText = detailText;

    s_instance->adjustSize();
    s_instance->centerOverParent();

    s_instance->show();
    s_instance->raise();
    s_instance->activateWindow();

    s_instance->cancelled = false;
    s_instance->refreshAndProcessEvents();
}

void MLUpdateBlockingDialog::updateHighLevelText(const QString &text)
{
    if (!s_instance)
        return;

    s_highLevelBaseText = text;
    s_instance->refreshAndProcessEvents();
}

void MLUpdateBlockingDialog::updateDetailText(const QString &text)
{
    if (!s_instance)
        return;

    s_detailText = text;
    s_instance->refreshAndProcessEvents();
}

void MLUpdateBlockingDialog::hideDialog()
{
    if (!s_instance)
        return;

    s_instance->hide();
    delete s_instance;
    s_instance = nullptr;

    s_highLevelBaseText.clear();
    s_detailText.clear();
    s_animationState = 0;

    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

bool MLUpdateBlockingDialog::isCancelled()
{
    if (!s_instance)
        return false;

    return s_instance->cancelled;

}

namespace
{
/// Shows MLProgress in the dialog, over the main window
class DialogProgressListener : public MLProgressListener
{
public:
    void show(const QString &highLevelText, const QString &detailText, const QString &windowTitle) override
    {
        MLUpdateBlockingDialog::showDialog(g_mainWindow, highLevelText, detailText, windowTitle);
    }
    void setHighLevelText(const QString &text) override
    {
        MLUpdateBlockingDialog::updateHighLevelText(text);
    }
    void setDetailText(const QString &text) override
    {
        MLUpdateBlockingDialog::updateDetailText(text);
    }
    void hide() override
    {
        MLUpdateBlockingDialog::hideDialog();
    }
    bool isCancelled() const override
    {
        return MLUpdateBlockingDialog::isCancelled();
    }
};
}

MLProgressListener *MLUpdateBlockingDialog::progressListener()
{
    static DialogProgressListener listener;
    return &listener;
}
