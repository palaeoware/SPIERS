/**
 * @file
 * Header: Holds a file open so that nothing else can read or write it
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

#ifndef EXCLUSIVEFILELOCK_H
#define EXCLUSIVEFILELOCK_H

#include <QString>

/**
 *
 * Holds a file open, sharing nothing, for as long as it lives: copying,
 * reading or writing the file fails meanwhile. Tests use it to make a file
 * operation fail. Windows only: elsewhere locked() is false.
 *
 **/
class ExclusiveFileLock
{
public:
    explicit ExclusiveFileLock(const QString &path);
    ~ExclusiveFileLock();
    ExclusiveFileLock(const ExclusiveFileLock &) = delete;
    ExclusiveFileLock &operator=(const ExclusiveFileLock &) = delete;

    /// Whether the file is held
    bool locked() const;

private:
    void *m_handle = nullptr; /// The open file's handle (a Windows HANDLE), or null
};

#endif // EXCLUSIVEFILELOCK_H
