/**
 * @file
 * Header: Program-wide settings (Settings dialog)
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

#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QAtomicInt>
#include <QList>
#include <QString>

class QSettings;

/**
 * @brief The RecentFiles struct — entry in recent files list
 */
struct RecentFiles
{
    QString File;                           /// File path
    QString Notes;                          /// Associated notes
};

/**
 *
 * The program-wide settings from the Settings dialog: memory limits, timers,
 * compression levels and the 3D preview priority. They belong to the
 * program, not to a project, and are kept in QSettings ("Palaeoware",
 * "SPIERSedit") rather than in the .spe file.
 *
 * One instance, from appSettings(), lasts the whole run. Each value is atomic,
 * so worker threads (slice loading, SPV export, the 3D preview) may read it
 * while the Settings dialog changes it; no lock is taken. A function that
 * uses a value more than once should read it once. The recent files list is
 * not atomic: use it on the GUI thread only.
 *
 **/
class AppSettings
{
public:
    AppSettings();

    /// The program's settings
    static AppSettings &instance();

    // Ranges of the memory limits in the Settings dialog; load() keeps stored values within them.
    // Undo steps and the slice cache are held in memory, so the maximum stops one using up the computer's memory.
    static constexpr int UNDO_MEMORY_MIN_MB = 16;      /// Below this too few undo steps are kept to be useful
    static constexpr int UNDO_MEMORY_MAX_MB = 65536;   /// 64 GB
    static constexpr int CACHE_MEMORY_MIN_MB = 64;     /// Smallest slice cache
    static constexpr int CACHE_MEMORY_MAX_MB = 65536;  /// 64 GB, as the ML cache maximum

    /// Read every value and the recent files from settings; a missing key gives the default
    void load(QSettings &settings);
    /// Write every value and the recent files to settings
    void save(QSettings &settings) const;

    /// Slice cache memory limit (MB)
    int cacheMemoryMB() const;
    void setCacheMemoryMB(int megabytes);
    /// Machine learning cache memory limit (GB)
    int mlCacheMemoryGB() const;
    void setMlCacheMemoryGB(int gigabytes);
    /// Undo memory limit (MB)
    int undoMemoryMB() const;
    void setUndoMemoryMB(int megabytes);
    /// Interval of the undo timer that stores pending changes (seconds)
    int undoTimerSeconds() const;
    void setUndoTimerSeconds(int seconds);
    /// Autosave interval (minutes)
    int autoSaveMinutes() const;
    void setAutoSaveMinutes(int minutes);
    /// zlib level for slices held in the slice cache (0 none, 1 fast, 9 best)
    int cacheCompressionLevel() const;
    void setCacheCompressionLevel(int level);
    /// zlib level for slice files written to disk (0 none, 1 fast, 9 best)
    int fileCompressionLevel() const;
    void setFileCompressionLevel(int level);
    /// 3D preview rebuild priority: 0 low, 1 normal (both wait while painting), 2 high
    int previewPriority() const;
    void setPreviewPriority(int priority);
    /// Background cache filling (stored, but nothing uses it)
    bool backgroundCacheFilling() const;
    void setBackgroundCacheFilling(bool enabled);
    /// "Tune cache for rendering": the slice cache keeps no masks or locks
    bool renderCache() const;
    void setRenderCache(bool enabled);

    /// Recently opened projects, newest first (GUI thread only)
    QList<RecentFiles> recentFiles() const;
    /// Put a project first in the recent files, removing an earlier entry for it
    void addRecentFile(const QString &file, const QString &notes);
    /// Remove a project from the recent files; false if it was not there
    bool removeRecentFile(const QString &file);
    void clearRecentFiles();
    void setRecentFiles(const QList<RecentFiles> &files);

private:
    QList<RecentFiles> m_recentFiles;    /// Recently opened projects, newest first
    QAtomicInt m_cacheMemoryMB;          /// Slice cache memory limit (MB)
    QAtomicInt m_mlCacheMemoryGB;        /// ML cache memory limit (GB)
    QAtomicInt m_undoMemoryMB;           /// Undo memory limit (MB)
    QAtomicInt m_undoTimerSeconds;       /// Undo timer interval (seconds)
    QAtomicInt m_autoSaveMinutes;        /// Autosave interval (minutes)
    QAtomicInt m_cacheCompressionLevel;  /// Slice cache zlib level
    QAtomicInt m_fileCompressionLevel;   /// Slice file zlib level
    QAtomicInt m_previewPriority;        /// 3D preview rebuild priority (0-2)
    QAtomicInt m_backgroundCacheFilling; /// Background cache filling (0 or 1)
    QAtomicInt m_renderCache;            /// Tune cache for rendering (0 or 1)
};

/// The program's settings (AppSettings::instance())
AppSettings &appSettings();

#endif // APPSETTINGS_H
