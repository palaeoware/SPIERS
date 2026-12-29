/**
 * @file
 * Source: Shared harness for the SPIERSedit characterisation tests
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
#include "testharness.h"

#include "../../../SPIERScommon/src/customstyletheme.h"
#include "project/curve.h"
#include "processing/curves.h"
#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/mask.h"
#include "ml/mlinterface.h"
#include "gui/views/slicescene.h"
#include "gui/dialogs/newprojectdialog.h"
#include "gui/views/previewwidget.h"
#include "project/segment.h"
#include "statedump.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QGraphicsSceneMouseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QTest>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>
#include <QThread>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

static constexpr int TEST_WINDOW_MARGIN = 20;              /// Gap between the screen corner and the test window
static constexpr QSize TEST_WINDOW_SIZE = QSize(1840, 1000); /// The test window's size on every screen
static MainWindow *s_window = nullptr;
static QStringList s_enabledBeforeAnyProject;
static QString s_workRoot;

// ---------------------------------------------------------------------------
// DialogResponder
// ---------------------------------------------------------------------------

DialogResponder *DialogResponder::instance()
{
    static DialogResponder *responder = new DialogResponder(qApp);
    return responder;
}

DialogResponder::DialogResponder(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(10);
    connect(&m_timer, &QTimer::timeout, this, &DialogResponder::poll);
    m_timer.start();
}

void DialogResponder::pushHandler(const Handler &handler)
{
    m_handlers.append(handler);
}

void DialogResponder::answerNextFileDialog(const QString &path)
{
    pushHandler([path](QWidget *widget) -> bool
    {
        QFileDialog *fileDialog = qobject_cast<QFileDialog *>(widget);
        if (fileDialog == nullptr)
        {
            return false;
        }
        fileDialog->selectFile(path);
        static_cast<QDialog *>(fileDialog)->accept(); // QFileDialog::accept() is protected; the virtual call still runs it
        return true;
    });
}

void DialogResponder::reset()
{
    m_handlers.clear();
    m_messages.clear();
    m_unexpected.clear();
}

QStringList DialogResponder::messages() const
{
    return m_messages;
}

QStringList DialogResponder::unexpectedDialogs() const
{
    return m_unexpected;
}

int DialogResponder::pendingHandlers() const
{
    return m_handlers.count();
}

ProgressInterrupter::ProgressInterrupter(bool closeButton)
    : m_closeButton(closeButton)
{
    connect(&m_timer, &QTimer::timeout, this, [this]()
    {
        QWidget *modal = QApplication::activeModalWidget();
        if (m_sent || !modal || !modal->inherits("ProgressDialog") || !modal->isVisible() || !modal->windowHandle())
        {
            return;
        }
        QWindow *window = modal->windowHandle();
        if (m_closeButton)
        {
            QWindowSystemInterface::handleCloseEvent<QWindowSystemInterface::AsynchronousDelivery>(window);
        }
        else
        {
            QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(window, QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(window, QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
        }
        m_sent = true;
    });
    m_timer.start(1);
}

bool ProgressInterrupter::sent() const
{
    return m_sent;
}

void DialogResponder::poll()
{
    QWidget *modal = QApplication::activeModalWidget();
    if (modal == nullptr || modal == m_lastHandled.data() || !modal->isVisible())
    {
        return;
    }

    // SPIERSedit's progress windows (copying.ui) are window-modal while they
    // work; closing one would cancel the operation under test.
    if (modal->inherits("ProgressDialog") || modal->inherits("ExportSPVDialog") || modal->inherits("QProgressDialog")
            || modal->inherits("MLUpdateBlockingDialog"))
    {
        return;
    }

    if (!m_handlers.isEmpty() && m_handlers.first()(modal))
    {
        m_handlers.removeFirst();
        m_lastHandled = modal;
        return;
    }

    QMessageBox *messageBox = qobject_cast<QMessageBox *>(modal);
    if (messageBox != nullptr)
    {
        m_messages.append(messageBox->windowTitle() + QStringLiteral(": ") + messageBox->text());
        QAbstractButton *button = messageBox->defaultButton();
        if (button == nullptr)
        {
            button = messageBox->button(QMessageBox::Ok);
        }
        if (button == nullptr)
        {
            button = messageBox->button(QMessageBox::Yes);
        }
        m_lastHandled = modal;
        if (button != nullptr)
        {
            button->click();
        }
        else
        {
            messageBox->accept();
        }
        return;
    }

    m_unexpected.append(QString::fromLatin1(modal->metaObject()->className()) + QStringLiteral(": ") + modal->windowTitle());
    m_lastHandled = modal;
    QDialog *dialog = qobject_cast<QDialog *>(modal);
    if (dialog != nullptr)
    {
        dialog->reject();
    }
    else
    {
        modal->close();
    }
}

// ---------------------------------------------------------------------------
// SettingsGuard
// ---------------------------------------------------------------------------

QString SettingsGuard::backupPath()
{
    return QDir::tempPath() + QStringLiteral("/spiersedit-tests-settings-backup.ini");
}

void SettingsGuard::restoreFrom(const QString &path)
{
    QSettings backup(path, QSettings::IniFormat);
    QSettings live(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
    live.clear();
    const QStringList keys = backup.allKeys();
    for (const QString &key : keys)
    {
        live.setValue(key, backup.value(key));
    }
    live.sync();
}

int cacheMemoryMB()
{
    bool set = false;
    const int value = qEnvironmentVariableIntValue("SPIERS_TEST_CACHE_MB", &set);
    return set ? qMax(0, value) : 512;
}

/**
 *
 * The slice cache compression level for the run: 0 (none) unless
 * SPIERS_CACHE_COMPRESSION asks for another. Levels 0 and 1 are lossless (PNG
 * and qCompress), so the golden files must match at both. Above 1 the cache
 * keeps the colour images as JPEG, so goldens that depend on colour differ.
 *
 **/
int cacheCompressionLevel()
{
    return qBound(0, qEnvironmentVariableIntValue("SPIERS_CACHE_COMPRESSION"), 9);
}

SettingsGuard::SettingsGuard()
{
    // A backup left behind means an earlier run died before restoring.
    if (QFile::exists(backupPath()))
    {
        restoreFrom(backupPath());
    }

    {
        QSettings live(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
        QSettings backup(backupPath(), QSettings::IniFormat);
        backup.clear();
        const QStringList keys = live.allKeys();
        for (const QString &key : keys)
        {
            backup.setValue(key, live.value(key));
        }
        backup.sync();
    }

    // Fixed values, read by ReadSuperGlobals() when the MainWindow is built.
    QSettings live(QStringLiteral("Palaeoware"), QStringLiteral("SPIERSedit"));
    live.clear();
    live.setValue(QStringLiteral("Cache Memory (Mb)"), cacheMemoryMB());
    live.setValue(QStringLiteral("Undo Memory (Mb)"), 512);
    live.setValue(QStringLiteral("Undo Timer (Secs)"), 4);
    live.setValue(QStringLiteral("Background Cacheing"), false);
    live.setValue(QStringLiteral("AutoSaveFrequency"), 5);
    live.setValue(QStringLiteral("CacheCompressionLevel"), cacheCompressionLevel());
    live.setValue(QStringLiteral("FileCompressionLevel"), 0);
    live.setValue(QStringLiteral("RenderCache"), false);
    live.setValue(QStringLiteral("CacheMemML(Gb)"), 2);
    live.setValue(QStringLiteral("PreviewPriority"), 0);
    live.sync();
}

SettingsGuard::~SettingsGuard()
{
    restoreOriginal();
}

void SettingsGuard::restoreOriginal()
{
    if (QFile::exists(backupPath()))
    {
        restoreFrom(backupPath());
        QFile::remove(backupPath());
    }
}

// ---------------------------------------------------------------------------
// Harness
// ---------------------------------------------------------------------------

bool &Harness::finishedNormally()
{
    static bool finished = false;
    return finished;
}

QString Harness::workRoot()
{
    if (s_workRoot.isEmpty())
    {
        s_workRoot = QDir::tempPath() + QStringLiteral("/spiersedit-tests-%1").arg(QCoreApplication::applicationPid());
        QDir(s_workRoot).removeRecursively();
        QDir().mkpath(s_workRoot);
    }
    return s_workRoot;
}

void Harness::cleanup()
{
    if (!s_workRoot.isEmpty() && qEnvironmentVariableIsEmpty("SPIERS_TEST_KEEP_FILES"))
    {
        QDir(s_workRoot).removeRecursively();
    }
}

void Harness::applyDeterministicPreferences()
{
    appSettings().setCacheMemoryMB(cacheMemoryMB());
    appSettings().setUndoMemoryMB(512);
    appSettings().setCacheCompressionLevel(cacheCompressionLevel());
    appSettings().setFileCompressionLevel(0);
    appSettings().setRenderCache(false);
    appSettings().setMlCacheMemoryGB(2);
    appSettings().setPreviewPriority(0);
    srand(1);
}

MainWindow *Harness::window()
{
    if (s_window != nullptr)
    {
        return s_window;
    }

    DialogResponder::instance();

    // Mirrors main(): theme, ML start-up, then the window itself.
    QApplication::setStyle(new CustomStyleTheme(CustomStyleTheme::readThemeSetting()));
    MLInterface::TestML();
    guiState().setLaunchFile(QString());

    // Deliberately never deleted: ~MainWindow() writes the settings file and
    // the global preferences, which the tests must not do behind their back.
    s_window = new MainWindow();
    for (const QAction *action : s_window->menuBar()->actions())
    {
        if (action->menu() != nullptr && action->isEnabled() && action->menu()->isEnabled())
        {
            s_enabledBeforeAnyProject << action->menu()->objectName();
        }
    }
    for (const QDockWidget *dock : s_window->findChildren<QDockWidget *>())
    {
        if (dock->isEnabled())
        {
            s_enabledBeforeAnyProject << dock->objectName();
        }
    }
    // The window opens maximized, so its size would follow the screen the tests run on (layout and
    // scroll results with it): give it the same size everywhere, small enough for a 1920 x 1080 screen
    s_window->setWindowState(Qt::WindowNoState);
    const QRect screen = s_window->screen()->availableGeometry();
    s_window->setGeometry(QRect(screen.topLeft() + QPoint(TEST_WINDOW_MARGIN, TEST_WINDOW_MARGIN), TEST_WINDOW_SIZE));
    applyDeterministicPreferences();
    stopBackgroundTimers();
    processEvents(50);
    return s_window;
}

QStringList Harness::enabledBeforeAnyProject()
{
    window();
    return s_enabledBeforeAnyProject;
}

void Harness::stopBackgroundTimers()
{
    if (s_window == nullptr)
    {
        return;
    }
    const QList<QTimer *> timers = s_window->findChildren<QTimer *>();
    for (QTimer *timer : timers)
    {
        // The 50 ms screen update timer only repaints; the undo (seconds) and
        // autosave (minutes) timers change project state and are stopped.
        if (timer->interval() >= 1000)
        {
            timer->stop();
        }
    }
}

void Harness::processEvents(int milliseconds)
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents(QEventLoop::AllEvents);
    if (milliseconds > 0)
    {
        QDeadlineTimer deadline(milliseconds);
        while (!deadline.hasExpired())
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
    }
}

bool Harness::createProject(const DatasetSpec &spec, int colMonoScale, QString *errorMessage)
{

    const QString root = workRoot() + QLatin1Char('/') + spec.name;
    QDir(root).removeRecursively();
    const QStringList files = writeSyntheticDataset(root, spec);
    if (files.isEmpty())
    {
        if (errorMessage != nullptr)
        {
            *errorMessage = QStringLiteral("could not write synthetic dataset to ") + root;
        }
        return false;
    }

    DialogResponder::instance()->pushHandler([files, spec, colMonoScale](QWidget *widget) -> bool
    {
        NewProjectDialog *dialog = qobject_cast<NewProjectDialog *>(widget);
        if (dialog == nullptr)
        {
            return false;
        }
        dialog->listFiles->addItems(files);
        dialog->lineEdit->setText(spec.name);
        if (!spec.notes.isEmpty())
        {
            dialog->textEdit->setPlainText(spec.notes);
        }
        dialog->spinBox->setValue(colMonoScale);
        dialog->spinBoxZ->setValue(spec.zSparsity);
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });

    const int messagesBefore = DialogResponder::instance()->messages().count();
    Harness::invokeWindowSlot("Menu_File_New");
    stopBackgroundTimers();
    processEvents();

    // The active flag alone is not enough: if File > New is refused, the previous
    // project is still open and active.
    bool refused = false;
    const QStringList messages = DialogResponder::instance()->messages();
    for (int i = messagesBefore; i < messages.count(); i++)
    {
        if (messages.at(i).contains(QStringLiteral("ERROR")))
        {
            refused = true;
        }
    }
    if (refused || !guiState().active() || requireProject()->fullSettingsFileName().isEmpty() || requireProject()->settingsFileName() != spec.name)
    {
        if (errorMessage != nullptr)
        {
            *errorMessage = QStringLiteral("File > New did not produce an active project; dialogs: ")
                            + DialogResponder::instance()->messages().join(QStringLiteral(" | "))
                            + DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "));
        }
        return false;
    }
    return true;
}

bool Harness::openProject(const QString &speFile, QString *errorMessage)
{
    DialogResponder::instance()->answerNextFileDialog(speFile);
    Harness::invokeWindowSlot("FileOpen");
    stopBackgroundTimers();
    processEvents();

    if (!guiState().active() || QDir::fromNativeSeparators(requireProject()->fullSettingsFileName()) != QDir::fromNativeSeparators(speFile))
    {
        if (errorMessage != nullptr)
        {
            *errorMessage = QStringLiteral("File > Open did not load ") + speFile;
        }
        return false;
    }
    return true;
}

void Harness::saveProject()
{
    Harness::invokeWindowSlot("SaveSettings");
    processEvents();
}

void Harness::answerImportDialogs(const QStringList &files, const QString &name)
{
    DialogResponder::instance()->pushHandler([files](QWidget *widget) -> bool
    {
        QFileDialog *fileDialog = qobject_cast<QFileDialog *>(widget);
        if (fileDialog == nullptr) return false;
        fileDialog->setDirectory(QFileInfo(files.first()).absolutePath());
        QStringList quoted;
        for (const QString &file : files) quoted << QStringLiteral("\"%1\"").arg(QFileInfo(file).fileName());
        QLineEdit *edit = fileDialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        if (edit == nullptr) return false;
        edit->setText(quoted.join(QLatin1Char(' ')));
        static_cast<QDialog *>(fileDialog)->accept();
        return true;
    });
    DialogResponder::instance()->pushHandler([name](QWidget *widget) -> bool
    {
        NewProjectDialog *dialog = qobject_cast<NewProjectDialog *>(widget);
        if (dialog == nullptr) return false;
        dialog->lineEdit->setText(name);
        dialog->buttonBox->button(QDialogButtonBox::Ok)->click();
        return true;
    });
}

void Harness::gotoSlice(int slice)
{
    window()->PosSpinBox->setValue(slice + 1);
    processEvents();
}

void Harness::endStroke()
{
    // The stroke buffer (global "dirty") is only zeroed in SliceScene::MouseUp(); after
    // Start() it holds whatever memory resize() left, so a test must end a stroke
    // before brightening, exactly as a user's earlier click would have.
    QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
    QCoreApplication::sendEvent(guiState().scene(), &release);
}

void Harness::fixRandomColours()
{
    for (int i = 0; i < requireProject()->curves().count(); i++)
    {
        requireProject()->curves()[i]->Colour[0] = 40 + i * 50;
        requireProject()->curves()[i]->Colour[1] = 220;
        requireProject()->curves()[i]->Colour[2] = (i * 90) % 256;
    }
    for (int i = 1; i < requireProject()->segments().count(); i++)
    {
        requireProject()->segments()[i]->Colour[0] = (i * 70) % 256;
        requireProject()->segments()[i]->Colour[1] = (i * 130) % 256;
        requireProject()->segments()[i]->Colour[2] = 200;
    }
    for (int i = 1; i < requireProject()->maskSettings().count(); i++)
    {
        requireProject()->maskSettings()[i]->ForeColour[0] = 255;
        requireProject()->maskSettings()[i]->ForeColour[1] = (i * 60) % 256;
        requireProject()->maskSettings()[i]->ForeColour[2] = (i * 110) % 256;
        requireProject()->maskSettings()[i]->BackColour[0] = 90;
        requireProject()->maskSettings()[i]->BackColour[1] = (i * 20) % 256;
        requireProject()->maskSettings()[i]->BackColour[2] = (i * 35) % 256;
    }
}

void Harness::selectAllSlices()
{
    window()->SliceSelectorList->selectAll();
    processEvents();
}

bool Harness::invokeWindowSlot(const char *slot)
{
    MainWindow *mainWindow = window();
    const QByteArray signature = QMetaObject::normalizedSignature(QByteArray(slot) + "()");
    QObject *target = nullptr;
    if (mainWindow->metaObject()->indexOfSlot(signature.constData()) >= 0)
    {
        target = mainWindow;
    }
    else
    {
        const QList<QWidget *> children = mainWindow->findChildren<QWidget *>();
        for (QWidget *child : children)
        {
            if (!QByteArray(child->metaObject()->className()).endsWith("Panel")) continue;
            if (child->metaObject()->indexOfSlot(signature.constData()) < 0) continue;
            if (target != nullptr)
            {
                QTest::qFail(qPrintable(QStringLiteral("slot %1 is on more than one panel").arg(QLatin1String(slot))), __FILE__, __LINE__);
                return false;
            }
            target = child;
        }
    }
    if (target == nullptr)
    {
        QTest::qFail(qPrintable(QStringLiteral("no slot %1 on the main window or its panels").arg(QLatin1String(slot))), __FILE__, __LINE__);
        return false;
    }
    return QMetaObject::invokeMethod(target, slot, Qt::DirectConnection);
}

void Harness::pressGenerate(int tab)
{
    MainWindow *mainWindow = window();
    mainWindow->generationPanel->tabWidget->setCurrentIndex(tab);
    processEvents();
    selectAllSlices();
    Harness::invokeWindowSlot("on_GenerateButton_clicked");
    processEvents();
}

QString Harness::currentSliceFingerprint()
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    QStringList parts;
    for (int i = 0; i < requireProject()->segmentCount() && i < requireProject()->greyArrays().count(); i++)
    {
        parts.append(hashImageRows(requireProject()->greyArrays().at(i), requireProject()->geometry().fwidth, requireProject()->geometry().fheight));
    }
    parts.append(shortHash(requireProject()->masks()));
    parts.append(shortHash(requireProject()->locks()));
    return parts.join(QStringLiteral(" | "));
}

bool Harness::waitForPreviewIdle(int timeoutMilliseconds)
{
    QDeadlineTimer deadline(timeoutMilliseconds);
    while (!deadline.hasExpired())
    {
        bool running = false;
        const QList<QThread *> threads = window()->previewWidget3D->findChildren<QThread *>();
        for (QThread *thread : threads)
        {
            if (thread->isRunning())
            {
                running = true;
            }
        }
        if (!running)
        {
            processEvents();
            return true;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
    }
    return false;
}

QString Harness::unexpectedDialogReport()
{
    const QStringList unexpected = DialogResponder::instance()->unexpectedDialogs();
    if (unexpected.isEmpty())
    {
        return QString();
    }
    return QStringLiteral("unexpected dialogs: ") + unexpected.join(QStringLiteral(" | "));
}

QString Harness::settingsFile()
{
    return QDir::fromNativeSeparators(requireProject()->fullSettingsFileName());
}

QString Harness::projectRoot()
{
    const QString settings = settingsFile();
    return settings.left(settings.lastIndexOf(QLatin1Char('/')));
}

ExclusiveHold::ExclusiveHold(const QString &path)
{
#ifdef Q_OS_WIN
    HANDLE handle = CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    m_handle = handle == INVALID_HANDLE_VALUE ? nullptr : handle;
#else
    Q_UNUSED(path);
#endif
}

ExclusiveHold::~ExclusiveHold()
{
    release();
}

bool ExclusiveHold::held() const
{
    return m_handle != nullptr;
}

void ExclusiveHold::release()
{
#ifdef Q_OS_WIN
    if (m_handle != nullptr)
    {
        CloseHandle(static_cast<HANDLE>(m_handle));
        m_handle = nullptr;
    }
#endif
}
