/**
 * @file
 * Source: Holds a file open so that nothing else can read or write it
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

#include "exclusivefilelock.h"

#include <QDir>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

ExclusiveFileLock::ExclusiveFileLock(const QString &path)
{
#ifdef Q_OS_WIN
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    HANDLE handle = CreateFileW(native.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE) m_handle = handle;
#else
    Q_UNUSED(path);
#endif
}

ExclusiveFileLock::~ExclusiveFileLock()
{
#ifdef Q_OS_WIN
    if (m_handle) CloseHandle(static_cast<HANDLE>(m_handle));
#endif
}

bool ExclusiveFileLock::locked() const
{
    return m_handle != nullptr;
}
