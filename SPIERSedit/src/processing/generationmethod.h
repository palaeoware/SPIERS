/**
 * @file
 * Header: The generation methods, one for each tab of the Generation panel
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

#ifndef GENERATIONMETHOD_H
#define GENERATIONMETHOD_H

/**
 *
 * How the grey levels of a segment are made: the generation method. The
 * values are the indexes of the Generation panel's tabs (these were the tab
 * index ints): keep them in the tabs' order.
 *
 **/
enum class GenerationMethod
{
    Linear = 0,          /// Linear: weights of the red, green and blue channels
    MachineLearning = 1, /// Machine learning (the old polynomial tab)
    Range = 2,           /// Range: a band of grey levels
    LCE = 3,             /// Local contrast enhancement
    Radial = 4,          /// Radial (beam hardening) correction
    Gradient = 5         /// Gradient
};

#endif // GENERATIONMETHOD_H
