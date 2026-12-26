/**
 * @file
 * Implementation: Background writer for the working slice files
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

#include "project/slicewriter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QThread>

static constexpr qint64 QUEUE_BYTE_LIMIT = 256LL * 1024 * 1024; /// Enqueue waits beyond this much queued data

namespace
{
std::function<void(const QString &)> &failureHandler()
{
    static std::function<void(const QString &)> handler = [](const QString &message)
    {
        qWarning("%s", qPrintable(message));
    };
    return handler;
}
}

void SliceWriter::setFailureHandler(std::function<void(const QString &)> handler)
{
    failureHandler() = std::move(handler);
}

SliceWriter::SliceWriter()
{
    m_delay = qEnvironmentVariableIntValue("SPIERS_TEST_WRITE_DELAY_MS");
    m_thread = QThread::create([this] { run(); });
    m_thread->setObjectName(QStringLiteral("SliceWriter"));
    m_thread->start();
}

SliceWriter::~SliceWriter()
{
    {
        QMutexLocker locker(&m_mutex);
        m_stopping = true;
        m_wake.wakeAll();
    }
    m_thread->wait();
    delete m_thread;
}

QString SliceWriter::keyFor(const QString &path)
{
    QString key = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    key = key.toLower();
#endif
    return key;
}

void SliceWriter::writeImage(const QString &basePath, const QImage &image, int fileCompressionLevel)
{
    Job job;
    job.key = keyFor(basePath);
    job.path = basePath;
    job.isImage = true;
    job.image = image.copy(); // a copy of its own: the editor goes on changing its image
    job.compressionLevel = fileCompressionLevel;
    job.bytes = job.image.sizeInBytes();
    enqueue(std::move(job));
}

void SliceWriter::writeBytes(const QString &path, const QByteArray &contents)
{
    Job job;
    job.key = keyFor(path);
    job.path = path;
    job.contents = QByteArray(contents.constData(), contents.size()); // likewise
    job.bytes = job.contents.size();
    enqueue(std::move(job));
}

void SliceWriter::enqueue(Job job)
{
    QMutexLocker locker(&m_mutex);
    for (Job &queued : m_queue)
    {
        if (queued.key == job.key)
        {
            // Not started yet: the newer data replaces it, in its place in the queue
            m_queuedBytes += job.bytes - queued.bytes;
            queued = std::move(job);
            return;
        }
    }
    // Do not let a slow disk use up the memory
    while (m_queuedBytes > QUEUE_BYTE_LIMIT && !m_queue.isEmpty())
    {
        m_changed.wait(&m_mutex);
    }
    m_queuedBytes += job.bytes;
    m_queue.append(std::move(job));
    m_wake.wakeAll();
}

const SliceWriter::Job *SliceWriter::findPending(const QString &key) const
{
    // The newest first: a queued job is newer than the one being written
    for (const Job &queued : m_queue)
    {
        if (queued.key == key)
        {
            return &queued;
        }
    }
    if (m_writing && m_current.key == key)
    {
        return &m_current;
    }
    return nullptr;
}

bool SliceWriter::pendingImage(const QString &basePath, QImage *image) const
{
    QMutexLocker locker(&m_mutex);
    const Job *job = findPending(keyFor(basePath));
    if (job == nullptr || !job->isImage)
    {
        return false;
    }
    *image = job->image;
    return true;
}

bool SliceWriter::pendingBytes(const QString &path, QByteArray *contents) const
{
    QMutexLocker locker(&m_mutex);
    const Job *job = findPending(keyFor(path));
    if (job == nullptr || job->isImage)
    {
        return false;
    }
    *contents = job->contents;
    return true;
}

void SliceWriter::flush()
{
    QMutexLocker locker(&m_mutex);
    while (!m_queue.isEmpty() || m_writing)
    {
        m_changed.wait(&m_mutex);
    }
}

int SliceWriter::pendingCount() const
{
    QMutexLocker locker(&m_mutex);
    return static_cast<int>(m_queue.count()) + (m_writing ? 1 : 0);
}

int SliceWriter::failedWrites() const
{
    QMutexLocker locker(&m_mutex);
    return m_failed;
}

void SliceWriter::setWriteDelay(int milliseconds)
{
    QMutexLocker locker(&m_mutex);
    m_delay = milliseconds;
}

void SliceWriter::run()
{
    bool reportedFailure = false;
    QMutexLocker locker(&m_mutex);
    for (;;)
    {
        while (m_queue.isEmpty() && !m_stopping)
        {
            m_wake.wait(&m_mutex);
        }
        if (m_queue.isEmpty())
        {
            return; // stopping, and everything is written
        }
        m_current = m_queue.takeFirst();
        m_queuedBytes -= m_current.bytes;
        m_writing = true;
        const int delay = m_delay;
        locker.unlock();

        if (delay > 0)
        {
            QThread::msleep(static_cast<unsigned long>(delay));
        }
        const bool written = write(m_current);
        if (!written && !reportedFailure)
        {
            // No dialogs off the GUI thread; one report until a write works again
            const QString message = QStringLiteral("Could not write the working file %1. Check the disk has space and the file is not read-only.").arg(m_current.path);
            QMetaObject::invokeMethod(qApp, [message] { failureHandler()(message); }, Qt::QueuedConnection);
        }
        reportedFailure = !written;

        locker.relock();
        if (!written)
        {
            m_failed++;
        }
        m_writing = false;
        m_current = Job();
        m_changed.wakeAll();
    }
}

bool SliceWriter::write(const Job &job) const
{
    if (job.isImage)
    {
        const QString bmp = job.path + QStringLiteral(".bmp");
        const QString png = job.path + QStringLiteral(".png");
        if (job.compressionLevel == 0)
        {
            if (!job.image.save(bmp))
            {
                return false;
            }
            QFile::remove(png);
        }
        else
        {
            if (!job.image.save(png))
            {
                return false;
            }
            QFile::remove(bmp);
        }
        return true;
    }

    QFile file(job.path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    return file.write(job.contents) == job.contents.size();
}
