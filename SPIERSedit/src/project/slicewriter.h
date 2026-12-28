/**
 * @file
 * Header: Background writer for the working slice files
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

#ifndef SLICEWRITER_H
#define SLICEWRITER_H

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMutex>
#include <QString>
#include <QWaitCondition>

#include <functional>

enum class WriteFailureChoice;

class QThread;

/**
 *
 * Writes the working slice files (grey images, masks and locks) on a thread
 * of its own, so the editor does not wait for the disk when it saves a slice.
 * One per Project.
 *
 * Rules that keep the files right:
 *  - Writes happen in the order they were queued. A queued write that has not
 *    started is replaced by a newer write to the same file.
 *  - A reader that finds no copy in the slice cache asks pendingImage() or
 *    pendingBytes() before reading the file: a queued write is the latest data.
 *  - Anything else that reads, copies, renames or rewrites working files
 *    (exports, Save As, resample, segment changes, compression, closing) calls
 *    flush() first.
 *  - A write that fails is held: kept, still found by pendingImage() and
 *    pendingBytes(), and tried again by flush() (each save) until it works,
 *    the user gives it up, or a newer write of the same file replaces it.
 *    The first failure is reported (reportWriteFailure()) and no other until
 *    the user has answered; Retry now tries the held writes at once, Stop
 *    trying drops them. flush() never waits for a held write to work.
 * The writer thread takes no lock but the queue's own, which comes last in
 * the lock order (pixel buffers lock, slice cache mutex, then this).
 *
 **/
class SliceWriter
{
public:
    SliceWriter();
    /// Writes everything still queued, then stops the thread
    ~SliceWriter();

    SliceWriter(const SliceWriter &) = delete;
    SliceWriter &operator=(const SliceWriter &) = delete;

    /// Queue a grey image: saved as @p basePath + ".bmp" (compression 0) or ".png", removing the other
    void writeImage(const QString &basePath, const QImage &image, int fileCompressionLevel);
    /// Queue a file's exact contents (masks and locks, compressed or not)
    void writeBytes(const QString &path, const QByteArray &contents);

    /// The image queued for @p basePath, if any (thread-safe)
    bool pendingImage(const QString &basePath, QImage *image) const;
    /// The contents queued for @p path, if any (thread-safe)
    bool pendingBytes(const QString &path, QByteArray *contents) const;

    /// Wait until every queued write is on disk
    void flush();
    /// Writes queued or in progress
    int pendingCount() const;
    /// Total writes that failed since the writer was made
    int failedWrites() const;

    /// Tests only: wait this long before each write (also SPIERS_TEST_WRITE_DELAY_MS)
    void setWriteDelay(int milliseconds);

    /// Writes that failed and are held to try again (not counted in pendingCount())
    int heldCount() const;
    /// Gives up every held write: their data is lost
    void dropHeld();

    /// Acts on the user's answer to the reported failure (GUI thread)
    void failureAnswered(WriteFailureChoice choice);

private:
    struct Job
    {
        QString key;           /// Normalised path, without the extension for images
        QString path;          /// Path as given
        bool isImage = false;
        QImage image;
        int compressionLevel = 0;
        QByteArray contents;
        qint64 bytes = 0;      /// Memory held, for the queue limit
    };

    static QString keyFor(const QString &path);
    void enqueue(Job job);
    void run();
    bool write(const Job &job) const;
    const Job *findPending(const QString &key) const;
    /// Queues every held write again (unless a newer write of its file is queued); the mutex is held
    void requeueHeldLocked();

    mutable QMutex m_mutex;
    QWaitCondition m_wake;              /// Work queued, or stopping
    QWaitCondition m_changed;           /// A write finished
    QList<Job> m_queue;                 /// Not started, oldest first
    QList<Job> m_held;                  /// Failed, kept to try again; one per file
    bool m_failureReported = false;     /// A failure is reported and not yet answered
    Job m_current;                      /// Being written
    bool m_writing = false;             /// m_current is valid
    bool m_stopping = false;
    qint64 m_queuedBytes = 0;
    int m_failed = 0;
    int m_delay = 0;
    QThread *m_thread = nullptr;
};

#endif // SLICEWRITER_H
