/**
 * @file
 * Source: Program-wide settings (Settings dialog)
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
#include "app/logging.h"

#include <QDebug>
#include <QSettings>
#include <QtGlobal>

/**
 *
 * The values before load(). They are the old globals' starting values; the
 * program loads the stored settings when the main window is built, and the
 * defaults in load() then apply (which differ for the compression levels).
 *
 **/
AppSettings::AppSettings()
    : m_cacheMemoryMB(512),
      m_mlCacheMemoryGB(2),
      m_undoMemoryMB(512),
      m_undoTimerSeconds(4),
      m_autoSaveMinutes(5),
      m_cacheCompressionLevel(1),
      m_fileCompressionLevel(9),
      m_previewPriority(0),
      m_backgroundCacheFilling(0),
      m_renderCache(0)
{
}

AppSettings &AppSettings::instance()
{
    static AppSettings settings;
    return settings;
}

AppSettings &appSettings()
{
    return AppSettings::instance();
}

/**
 *
 * The keys are those SPIERSedit has always used; changing one would lose the
 * value users have stored.
 *
 **/
void AppSettings::load(QSettings &settings)
{
    m_recentFiles.clear();
    const int size = settings.beginReadArray("RecentFiles");
    for (int i = 0; i < size; ++i)
    {
        settings.setArrayIndex(i);
        RecentFiles recent;
        recent.File = settings.value("FileName").toString();
        recent.Notes = settings.value("FileNotes").toString();
        m_recentFiles.append(recent);
    }
    settings.endArray();

    setCacheMemoryMB(qBound(CACHE_MEMORY_MIN_MB, settings.value("Cache Memory (Mb)", 512).toInt(), CACHE_MEMORY_MAX_MB));
    setUndoMemoryMB(qBound(UNDO_MEMORY_MIN_MB, settings.value("Undo Memory (Mb)", 512).toInt(), UNDO_MEMORY_MAX_MB));
    setUndoTimerSeconds(settings.value("Undo Timer (Secs)", 4).toInt());
    setBackgroundCacheFilling(settings.value("Background Cacheing", false).toBool());
    setAutoSaveMinutes(settings.value("AutoSaveFrequency", 5).toInt());
    setCacheCompressionLevel(settings.value("CacheCompressionLevel", 0).toInt());
    setFileCompressionLevel(settings.value("FileCompressionLevel", 0).toInt());
    setRenderCache(settings.value("RenderCache", false).toBool());
    setMlCacheMemoryGB(settings.value("CacheMemML(Gb)", 2).toInt());
    setPreviewPriority(qBound(0, settings.value("PreviewPriority", 0).toInt(), 2));

    qCDebug(lcApp) << "Read CacheMemMLGb" << mlCacheMemoryGB();
}

void AppSettings::save(QSettings &settings) const
{
    settings.beginWriteArray("RecentFiles");
    for (int i = 0; i < m_recentFiles.size(); ++i)
    {
        settings.setArrayIndex(i);
        settings.setValue("FileName", m_recentFiles.at(i).File);
        settings.setValue("FileNotes", m_recentFiles.at(i).Notes);
    }
    settings.endArray();

    settings.setValue("Cache Memory (Mb)", cacheMemoryMB());
    settings.setValue("Undo Memory (Mb)", undoMemoryMB());
    settings.setValue("Undo Timer (Secs)", undoTimerSeconds());
    settings.setValue("Background Cacheing", backgroundCacheFilling());
    settings.setValue("AutoSaveFrequency", autoSaveMinutes());
    settings.setValue("CacheCompressionLevel", cacheCompressionLevel());
    settings.setValue("FileCompressionLevel", fileCompressionLevel());
    settings.setValue("RenderCache", renderCache());
    settings.setValue("CacheMemML(Gb)", mlCacheMemoryGB());
    settings.setValue("PreviewPriority", previewPriority());
}

int AppSettings::cacheMemoryMB() const
{
    return m_cacheMemoryMB.loadRelaxed();
}

void AppSettings::setCacheMemoryMB(int megabytes)
{
    m_cacheMemoryMB.storeRelaxed(megabytes);
}

int AppSettings::mlCacheMemoryGB() const
{
    return m_mlCacheMemoryGB.loadRelaxed();
}

void AppSettings::setMlCacheMemoryGB(int gigabytes)
{
    m_mlCacheMemoryGB.storeRelaxed(gigabytes);
}

int AppSettings::undoMemoryMB() const
{
    return m_undoMemoryMB.loadRelaxed();
}

void AppSettings::setUndoMemoryMB(int megabytes)
{
    m_undoMemoryMB.storeRelaxed(megabytes);
}

int AppSettings::undoTimerSeconds() const
{
    return m_undoTimerSeconds.loadRelaxed();
}

void AppSettings::setUndoTimerSeconds(int seconds)
{
    m_undoTimerSeconds.storeRelaxed(seconds);
}

int AppSettings::autoSaveMinutes() const
{
    return m_autoSaveMinutes.loadRelaxed();
}

void AppSettings::setAutoSaveMinutes(int minutes)
{
    m_autoSaveMinutes.storeRelaxed(minutes);
}

int AppSettings::cacheCompressionLevel() const
{
    return m_cacheCompressionLevel.loadRelaxed();
}

void AppSettings::setCacheCompressionLevel(int level)
{
    m_cacheCompressionLevel.storeRelaxed(level);
}

int AppSettings::fileCompressionLevel() const
{
    return m_fileCompressionLevel.loadRelaxed();
}

void AppSettings::setFileCompressionLevel(int level)
{
    m_fileCompressionLevel.storeRelaxed(level);
}

int AppSettings::previewPriority() const
{
    return m_previewPriority.loadRelaxed();
}

void AppSettings::setPreviewPriority(int priority)
{
    m_previewPriority.storeRelaxed(priority);
}

bool AppSettings::backgroundCacheFilling() const
{
    return m_backgroundCacheFilling.loadRelaxed() != 0;
}

void AppSettings::setBackgroundCacheFilling(bool enabled)
{
    m_backgroundCacheFilling.storeRelaxed(enabled ? 1 : 0);
}

bool AppSettings::renderCache() const
{
    return m_renderCache.loadRelaxed() != 0;
}

void AppSettings::setRenderCache(bool enabled)
{
    m_renderCache.storeRelaxed(enabled ? 1 : 0);
}

QList<RecentFiles> AppSettings::recentFiles() const
{
    return m_recentFiles;
}

void AppSettings::addRecentFile(const QString &file, const QString &notes)
{
    removeRecentFile(file);
    RecentFiles recent;
    recent.File = file;
    recent.Notes = notes;
    m_recentFiles.prepend(recent);
}

bool AppSettings::removeRecentFile(const QString &file)
{
    for (int i = 0; i < m_recentFiles.count(); i++)
    {
        if (m_recentFiles[i].File == file)
        {
            m_recentFiles.removeAt(i);
            return true;
        }
    }
    return false;
}

void AppSettings::clearRecentFiles()
{
    m_recentFiles.clear();
}

void AppSettings::setRecentFiles(const QList<RecentFiles> &files)
{
    m_recentFiles = files;
}
