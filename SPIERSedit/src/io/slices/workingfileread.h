/**
 * @file
 * Header: What a direct load of a masks or locks file found (WorkingFileRead)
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

#ifndef WORKINGFILEREAD_H
#define WORKINGFILEREAD_H

/**
 *
 * What a direct load of a slice's masks or locks file found.
 *
 **/
enum class WorkingFileRead
{
    Read,      /// The file was read into the array
    Missing,   /// There is no file (or it is empty): the slice has none
    Unreadable /// The file could not be read and the user went on without it (reportReadFailure())
};

#endif // WORKINGFILEREAD_H
