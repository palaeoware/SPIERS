/**
 * @file
 * Source: Failures reported without quitting: program errors, file reads and writes, ML cache files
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

#include "app/failurereport.h"
#include "editcoretests.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/panels/segmentspanel.h"
#include "io/slices/lockfiles.h"
#include "io/slices/maskfiles.h"
#include "io/slices/slicefiles.h"
#include "project/projectmanager.h"
#include "project/segment.h"
#include "project/slicewriter.h"
#include "testharness.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QScopeGuard>
#include <QTest>
#include <QThread>
#include <QTreeWidgetItem>

namespace {

/**
 *
 * Queues an answer for the next message box: records its title and text in
 * @p seen (newlines as \\n) and clicks its button labelled @p button.
 *
 **/
void answerNextBox(const QString &button, QStringList *seen, const std::function<void()> &beforeClicking = nullptr)
{
    DialogResponder::instance()->pushHandler([button, seen, beforeClicking](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr)
        {
            return false;
        }
        seen->append(box->windowTitle() + QStringLiteral(": ") + box->text().replace(QLatin1Char('\n'), QStringLiteral("\\n")));
        for (QAbstractButton *candidate : box->buttons())
        {
            if (candidate->text() == button)
            {
                if (beforeClicking)
                {
                    beforeClicking();
                }
                candidate->click();
                return true;
            }
        }
        seen->append(QStringLiteral("no button ") + button);
        box->reject();
        return true;
    });
}

/// The contents of @p path, or "(none)" if it is not a readable file
QByteArray fileContents(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return QByteArray("(none)");
    }
    return file.readAll();
}

/// A working file path that cannot be written: a folder of that name is in its way
QString blockedPath(const QString &name)
{
    const QString path = Harness::projectRoot() + QStringLiteral("/") + name;
    QDir().mkpath(path);
    return path;
}

/// The working file @p prefix + slice @p slice's name + @p extension (as fileio.cpp names them)
QString workingFile(const QString &prefix, int slice, const QString &extension)
{
    const QString source = requireProject()->slices().fullFiles.at(slice);
    const int lastSeparator = qMax(source.lastIndexOf(QLatin1Char('\\')), source.lastIndexOf(QLatin1Char('/')));
    const int lastDot = source.lastIndexOf(QLatin1Char('.'));
    return source.left(lastSeparator) + QStringLiteral("/") + requireProject()->settingsFileName() + QStringLiteral("/") + prefix
           + source.mid(lastSeparator + 1, lastDot - lastSeparator - 1) + extension;
}

/// Writes @p contents to @p path, replacing it
void writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(contents);
    }
}

/// Whether the shown slice's source image is all black (what Continue without it shows)
bool sourceImageIsBlank()
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    const QImage &image = requireProject()->colourArray();
    for (int y = 0; y < image.height(); y++)
    {
        for (int x = 0; x < image.width(); x++)
        {
            if (qGray(image.pixel(x, y)) != 0)
            {
                return false;
            }
        }
    }
    return true;
}

/// A copy of the shown slice's masks (@p locks false) or locks
QByteArray shownBuffer(bool locks)
{
    PixelBuffersLocker pixelsLocker(*requireProject());
    return locks ? QByteArray(requireProject()->locks()) : QByteArray(requireProject()->masks());
}

/// The bytes of the saved .spe file
QByteArray speFileBytes()
{
    QFile file(Harness::settingsFile());
    if (!file.open(QIODevice::ReadOnly))
    {
        return QByteArray();
    }
    return file.readAll();
}

}

void TestFailures::initTestCase()
{
    DatasetSpec spec;
    spec.name = QStringLiteral("failures");
    spec.slices = 4;
    spec.seed = 77;
    QString error;
    QVERIFY2(Harness::createProject(spec, 1, &error), qPrintable(error));
}

void TestFailures::cleanup()
{
    QVERIFY2(DialogResponder::instance()->unexpectedDialogs().isEmpty(), qPrintable(DialogResponder::instance()->unexpectedDialogs().join(QStringLiteral(" | "))));
    DialogResponder::instance()->reset();
}

/**
 *
 * A program error tells the user and, with Carry on, leaves the program
 * running and nothing saved.
 *
 **/
void TestFailures::programErrorCanCarryOn()
{
    Harness::saveProject();
    const QByteArray saved = speFileBytes();
    requireProject()->setFileNotes(QStringLiteral("changed after saving"));
    QStringList seen;
    answerNextBox(QStringLiteral("Carry on"), &seen);
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Test check failed.");
    reportProgramError(QStringLiteral("Test check failed."));
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Program error: SPIERSedit has found an internal error:\\n\\nTest check failed.")), qPrintable(seen[0]));
    QCOMPARE(speFileBytes(), saved);
}

/// With Carry on and save, the project is saved and the program goes on
void TestFailures::programErrorCanCarryOnAndSave()
{
    Harness::saveProject();
    const QByteArray saved = speFileBytes();
    requireProject()->setFileNotes(QStringLiteral("changed, then saved by the error box"));
    QStringList seen;
    answerNextBox(QStringLiteral("Carry on and save"), &seen);
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Test check failed.");
    reportProgramError(QStringLiteral("Test check failed."));
    QCOMPARE(seen.size(), 1);
    QVERIFY(speFileBytes() != saved);
    QVERIFY(speFileBytes().contains(QByteArray("c\0h\0a\0n\0g\0e\0d\0,\0", 16)));
}

/// Off the GUI thread a program error is only logged: no dialog
void TestFailures::programErrorOffTheGuiThreadIsOnlyLogged()
{
    QTest::ignoreMessage(QtCriticalMsg, "Program error: Worker check failed.");
    QThread *worker = QThread::create([]()
    {
        reportProgramError(QStringLiteral("Worker check failed."));
    });
    worker->start();
    QVERIFY(worker->wait(10000));
    delete worker;
    QCoreApplication::processEvents();
    QCOMPARE(DialogResponder::instance()->messages().size(), 0);
}

/**
 *
 * A working file the background writer cannot write: the user is told and
 * chooses Keep trying later. The data stays queued (a read still finds it)
 * and the next flush (a save) writes it once the file can be written.
 *
 **/
void TestFailures::writeFailureCanBeRetriedLater()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_later.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("later"));
    QTRY_COMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Could not save a working file: Could not write the working file")), qPrintable(seen[0]));
    QByteArray pending;
    QVERIFY(writer.pendingBytes(path, &pending));
    QCOMPARE(pending, QByteArray("later"));

    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("later"));
    QVERIFY(!writer.pendingBytes(path, &pending));
}

/// Retry now writes it again at once (here the folder in the way goes first)
void TestFailures::writeFailureCanBeRetriedNow()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_now.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [path]()
    {
        QDir(path).removeRecursively();
    });
    writer.writeBytes(path, QByteArray("now"));
    QTRY_COMPARE(seen.size(), 1);
    QTRY_COMPARE(fileContents(path), QByteArray("now"));
}

/// Stop trying drops the data: nothing is written, and nothing more is asked
void TestFailures::writeFailureCanBeStopped()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_stop.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Stop trying"), &seen);
    writer.writeBytes(path, QByteArray("stop"));
    QTRY_COMPARE(seen.size(), 1);
    QByteArray pending;
    QTRY_VERIFY(!writer.pendingBytes(path, &pending));
    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("(none)"));
    QCOMPARE(seen.size(), 1);
}

/// A newer write of a file whose last write failed replaces the held data: the newer data is what is written
void TestFailures::newerWriteReplacesAHeldOne()
{
    SliceWriter &writer = requireProject()->sliceWriter();
    const QString path = blockedPath(QStringLiteral("held_newer.bin"));
    QStringList seen;
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("older"));
    QTRY_COMPARE(seen.size(), 1);
    answerNextBox(QStringLiteral("Keep trying later"), &seen);
    writer.writeBytes(path, QByteArray("newer"));
    QTRY_COMPARE(seen.size(), 2);
    QByteArray pending;
    QVERIFY(writer.pendingBytes(path, &pending));
    QCOMPARE(pending, QByteArray("newer"));

    QVERIFY(QDir(path).removeRecursively());
    writer.flush();
    QCOMPARE(fileContents(path), QByteArray("newer"));
}

/**
 *
 * Masks written straight to their file (as resample does) when a folder is
 * in the way: Retry now writes them once the way is clear; Stop trying
 * leaves the file unwritten. It used to quit.
 *
 **/
void TestFailures::directMaskWriteFailureCanBeRetriedOrStopped()
{
    requireProject()->sliceWriter().flush();
    const QString path = workingFile(QStringLiteral("m_"), 1, QStringLiteral(".bmp"));
    const QString moved = path + QStringLiteral(".moved");
    QFile::remove(moved);
    const bool hadFile = QFile::exists(path); // a slice with no masks yet has none
    if (hadFile)
    {
        QVERIFY(QFile::rename(path, moved));
    }
    const ProjectGeometry geometry = requireProject()->geometry();
    if (requireProject()->maskSettings().size() < 2)
    {
        Harness::invokeWindowSlot("on_maskAdd_pressed"); // mask 1 must exist, or reading treats it as mask 0
    }
    const QByteArray masks(geometry.fwidth * geometry.fheight, 1);

    QVERIFY(QDir().mkpath(path));
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [path]()
    {
        QDir(path).removeRecursively();
    });
    writeMasksFileDirect(*requireProject(), 1, masks);
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].contains(QStringLiteral("Could not write the masks file")), qPrintable(seen[0]));
    QByteArray read;
    QVERIFY(readMasksFileDirect(*requireProject(), 1, masks.size(), &read) == WorkingFileRead::Read);
    QCOMPARE(read, masks);

    QVERIFY(QFile::remove(path));
    QVERIFY(QDir().mkpath(path));
    answerNextBox(QStringLiteral("Stop trying"), &seen);
    writeMasksFileDirect(*requireProject(), 1, masks);
    QCOMPARE(seen.size(), 2);
    QVERIFY(QFileInfo(path).isDir());

    QVERIFY(QDir(path).removeRecursively());
    if (hadFile)
    {
        QVERIFY(QFile::rename(moved, path));
    }
}

/**
 *
 * Deleting a segment renames the later segments' files. One that cannot be
 * renamed (held open here) is reported; Retry now renames it once it is
 * free. It used to quit, part way through.
 *
 **/
void TestFailures::segmentFileRenameFailureCanBeRetried()
{
    while (requireProject()->segmentCount() < 3)
    {
        Harness::invokeWindowSlot("on_segmentAdd_pressed");
    }
    saveChangedSliceData(*requireProject(), requireProject()->currentFile());
    requireProject()->sliceWriter().flush();
    QString third = workingFile(QStringLiteral("s3_"), 0, QStringLiteral(".bmp"));
    if (!QFile::exists(third))
    {
        third = workingFile(QStringLiteral("s3_"), 0, QStringLiteral(".png"));
    }
    QVERIFY2(QFile::exists(third), qPrintable(third));
    const QByteArray thirdBytes = fileContents(third);
    const QString second = QString(third).replace(QStringLiteral("/s3_"), QStringLiteral("/s2_"));

    for (int i = 0; i < requireProject()->segmentCount(); i++)
    {
        Harness::window()->segmentsPanel->item(i)->setSelected(i == 1);
    }
    QFile holder(third);
    QVERIFY(holder.open(QIODevice::ReadOnly)); // Windows does not rename an open file
    DialogResponder::instance()->pushHandler([](QWidget *widget) -> bool
    {
        QMessageBox *box = qobject_cast<QMessageBox *>(widget);
        if (box == nullptr || box->windowTitle() != QStringLiteral("Delete Segments"))
        {
            return false;
        }
        box->button(QMessageBox::Ok)->click();
        return true;
    });
    QStringList seen;
    answerNextBox(QStringLiteral("Retry now"), &seen, [&holder]()
    {
        holder.close();
    });
    Harness::invokeWindowSlot("on_segmentDelete_pressed");
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].contains(QStringLiteral("Could not rename the segment file")), qPrintable(seen[0]));
    QCOMPARE(requireProject()->segmentCount(), 2);
    QVERIFY(!QFile::exists(third));
    QCOMPARE(fileContents(second), thirdBytes);
}

/**
 *
 * A source image that cannot be read (here not an image at all): Retry now
 * reads it once it is good again; Continue without it shows the slice
 * blank, and a later visit tries again without asking. It used to quit.
 *
 **/
void TestFailures::sourceImageReadFailureCanBeRetriedOrSkipped()
{
    const QString source = requireProject()->slices().files.at(2);
    const QByteArray original = fileContents(source);
    const auto restoreSource = qScopeGuard([source, original]()
    {
        writeFile(source, original); // the later suites need it whole
    });
    QStringList seen;

    Harness::gotoSlice(0);
    writeFile(source, QByteArray("not an image"));
    clearSliceCache(*requireProject());
    answerNextBox(QStringLiteral("Retry now"), &seen, [source, original]()
    {
        writeFile(source, original);
    });
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Could not read a file: Could not read the source image")), qPrintable(seen[0]));
    QVERIFY(!sourceImageIsBlank());

    Harness::gotoSlice(0);
    writeFile(source, QByteArray("not an image"));
    clearSliceCache(*requireProject());
    answerNextBox(QStringLiteral("Continue without it"), &seen);
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 2);
    QVERIFY(sourceImageIsBlank());

    // Segments generated from the black stand-in never replace the slice's segment file
    const QString segmentBmp = workingFile(QStringLiteral("s1_"), 2, QStringLiteral(".bmp"));
    const QString segmentPng = workingFile(QStringLiteral("s1_"), 2, QStringLiteral(".png"));
    const QByteArray segmentBmpBefore = fileContents(segmentBmp);
    const QByteArray segmentPngBefore = fileContents(segmentPng);
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        requireProject()->greyArrays().at(0)->fill(200); // as a Generate on the black slice might leave it
    }
    requireProject()->segments().at(0)->dirty = true;
    saveChangedSliceData(*requireProject(), 2);
    requireProject()->sliceWriter().flush();
    QCOMPARE(fileContents(segmentBmp), segmentBmpBefore);
    QCOMPARE(fileContents(segmentPng), segmentPngBefore);

    Harness::gotoSlice(0);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 2); // already known: blank again, without asking
    QVERIFY(sourceImageIsBlank());

    writeFile(source, original);
    Harness::gotoSlice(0);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 2);
    QVERIFY(!sourceImageIsBlank());
}

/**
 *
 * A segment image that cannot be read, or is not the slice's size, asks as a
 * masks or locks file does: Retry now reads it again, Continue without it
 * shows a blank segment that is never written over the file. It used to show
 * a warning and read again in a loop until the file read, with no way out.
 *
 **/
void TestFailures::segmentImageReadFailureCanBeRetriedOrSkipped()
{
    const QString bmp = workingFile(QStringLiteral("s1_"), 2, QStringLiteral(".bmp"));
    const QString png = workingFile(QStringLiteral("s1_"), 2, QStringLiteral(".png"));
    const QString path = QFile::exists(bmp) ? bmp : png;
    QVERIFY(QFile::exists(path));
    const QByteArray original = fileContents(path);
    const auto restoreSegment = qScopeGuard([path, original]()
    {
        writeFile(path, original);
        clearSliceCache(*requireProject());
    });
    const ProjectGeometry geometry = requireProject()->geometry();
    const auto segmentImage = [&geometry](int size, int value)
    {
        QImage image(size < 0 ? geometry.fwidth : size, size < 0 ? geometry.fheight : size, QImage::Format_Indexed8);
        QVector<QRgb> grey(256);
        for (int i = 0; i < 256; i++) grey[i] = qRgb(i, i, i);
        image.setColorTable(grey);
        image.fill(uint(value));
        return image;
    };
    const auto shownGrey = []()
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        const QImage *grey = requireProject()->greyArrays().value(0);
        return grey == nullptr ? -1 : int(grey->constScanLine(grey->height() / 2)[grey->width() / 2]);
    };
    Harness::gotoSlice(0);
    QVERIFY(segmentImage(-1, 77).save(path));
    const QByteArray good = fileContents(path);
    QStringList seen;

    writeFile(path, QByteArray("not an image"));
    clearSliceCache(*requireProject());
    answerNextBox(QStringLiteral("Retry now"), &seen, [path, good]()
    {
        writeFile(path, good);
    });
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 1);
    QVERIFY2(seen[0].startsWith(QStringLiteral("Could not read a file: Could not read the segment image")), qPrintable(seen[0]));
    QCOMPARE(shownGrey(), 77);

    Harness::gotoSlice(0);
    QVERIFY(segmentImage(3, 50).save(path)); // the wrong size: read as the slice's, it would be read past its end
    const QByteArray wrongSize = fileContents(path);
    clearSliceCache(*requireProject());
    answerNextBox(QStringLiteral("Continue without it"), &seen);
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 2);
    QCOMPARE(shownGrey(), 0);
    {
        PixelBuffersLocker pixelsLocker(*requireProject());
        requireProject()->greyArrays().at(0)->fill(200);
    }
    requireProject()->segments().at(0)->dirty = true;
    saveChangedSliceData(*requireProject(), 2);
    requireProject()->sliceWriter().flush();
    QCOMPARE(fileContents(path), wrongSize);

    writeFile(path, good);
    Harness::gotoSlice(0);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(2);
    QCOMPARE(seen.size(), 2); // readable again: no question
    QCOMPARE(shownGrey(), 77);
    Harness::gotoSlice(0);
}

void TestFailures::workingFileReadFailureProtectsTheFile_data()
{
    QTest::addColumn<bool>("locks");
    QTest::newRow("masks") << false;
    QTest::newRow("locks") << true;
}

/**
 *
 * A masks or locks file that cannot be opened (held by another program):
 * Continue without it shows the slice's masks or locks blank, and saving
 * the slice leaves the file alone, so the blank never replaces it; once it
 * can be read again it is. Retry now reads it once it is free. It used to
 * quit.
 *
 **/
void TestFailures::workingFileReadFailureProtectsTheFile()
{
#ifndef Q_OS_WIN
    QSKIP("Holding a file so it cannot be read needs Windows");
#endif
    QFETCH(bool, locks);
    const ProjectGeometry geometry = requireProject()->geometry();
    if (requireProject()->maskSettings().size() < 2)
    {
        Harness::invokeWindowSlot("on_maskAdd_pressed"); // stored masks name mask 1: it must exist to be drawn
    }
    const QByteArray stored(geometry.fwidth * geometry.fheight * (locks ? 2 : 1), 1);
    const QString path = workingFile(locks ? QStringLiteral("l_") : QStringLiteral("m_"), 1, QStringLiteral(".bmp"));
    const QString kind = locks ? QStringLiteral("locks") : QStringLiteral("masks");
    QStringList seen;

    Harness::gotoSlice(0);
    if (locks)
    {
        writeLocksFileDirect(*requireProject(), 1, stored);
    }
    else
    {
        writeMasksFileDirect(*requireProject(), 1, stored);
    }
    const QByteArray onDisk = fileContents(path);
    clearSliceCache(*requireProject());
    {
        ExclusiveHold hold(path);
        QVERIFY(hold.held());
        answerNextBox(QStringLiteral("Continue without it"), &seen);
        Harness::gotoSlice(1);
        QCOMPARE(seen.size(), 1);
        QVERIFY2(seen[0].startsWith(QStringLiteral("Could not read a file: Could not read the %1 file").arg(kind)), qPrintable(seen[0]));
        QCOMPARE(shownBuffer(locks), QByteArray(stored.size(), 0));

        if (locks)
        {
            requireProject()->setLocksDirty(true);
        }
        else
        {
            requireProject()->setMasksDirty(true);
        }
        saveChangedSliceData(*requireProject(), 1);
        requireProject()->sliceWriter().flush();
    }
    QCOMPARE(fileContents(path), onDisk);

    Harness::gotoSlice(0);
    clearSliceCache(*requireProject());
    Harness::gotoSlice(1);
    QCOMPARE(seen.size(), 1);
    QCOMPARE(shownBuffer(locks), stored);

    Harness::gotoSlice(0);
    clearSliceCache(*requireProject());
    ExclusiveHold hold(path);
    QVERIFY(hold.held());
    answerNextBox(QStringLiteral("Retry now"), &seen, [&hold]()
    {
        hold.release();
    });
    Harness::gotoSlice(1);
    QCOMPARE(seen.size(), 2);
    QCOMPARE(shownBuffer(locks), stored);
    Harness::gotoSlice(0);
}

/**
 *
 * A masks file naming masks the project does not have (damaged, or copied
 * from another project) reads them as mask 0, in the editor and in the
 * direct loads resample uses. Drawing the slice used to read past the mask
 * list and crash about half the time.
 *
 **/
void TestFailures::unknownMaskNumbersReadAsMaskZero()
{
    const ProjectGeometry geometry = requireProject()->geometry();
    const int maskCount = requireProject()->maskSettings().size();
    QVERIFY(maskCount < 200);
    QByteArray stored(geometry.fwidth * geometry.fheight, 0);
    stored[0] = static_cast<char>(200);                  // unknown
    stored[1] = static_cast<char>(maskCount - 1);        // the last known mask
    stored[stored.size() - 1] = static_cast<char>(255);  // unknown

    Harness::gotoSlice(0);
    writeMasksFileDirect(*requireProject(), 1, stored);
    clearSliceCache(*requireProject());

    QByteArray expected = stored;
    expected[0] = 0;
    expected[expected.size() - 1] = 0;

    QByteArray direct;
    QVERIFY(readMasksFileDirect(*requireProject(), 1, stored.size(), &direct) == WorkingFileRead::Read);
    QCOMPARE(direct, expected);

    loadMasks(*requireProject(), 1); // not drawn: the old code would read past the mask list
    QCOMPARE(shownBuffer(false), expected);
    loadMasks(*requireProject(), 0);
    clearSliceCache(*requireProject());
    writeMasksFileDirect(*requireProject(), 1, QByteArray(stored.size(), 0));
}
