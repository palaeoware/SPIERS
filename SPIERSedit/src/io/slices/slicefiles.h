/**
 * @file
 * Header: Reading and writing a whole working slice, and the slice cache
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

#ifndef SLICEFILES_H
#define SLICEFILES_H

extern void LoadAllData(int fnum);
extern void WriteAllData(int fnum);
extern void InvalidateAllGreyCaches(); //use after segment delete
extern void ClearCache();
extern int CacheIndex(int fnum);
extern int GetCacheIndex(int fnum);

#endif // SLICEFILES_H
