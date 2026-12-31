/**
 * @file
 * Header: ExportProgress, what the SPIERSview exporter shows to the user and asks of them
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

#ifndef EXPORTPROGRESS_H
#define EXPORTPROGRESS_H

#include <QString>

/**
 *
 * What the SPIERSview exporter (ExportSPV) shows to the user and asks of
 * them, without knowing the window that does it (the GUI's ExportSPVDialog):
 * the output file name, a title, a progress bar and a line of text, and
 * whether the user has asked the work to stop (Escape or the close button).
 * GUI thread only.
 *
 **/
class ExportProgress
{
public:
    virtual ~ExportProgress() = default;

    /// Asks the user for the .spv file to write; empty if they cancel
    virtual QString askOutputFile() = 0;
    /// Gives the text line a fixed width of @p pixels
    virtual void fixTextWidth(int pixels) = 0;
    /// The work starts: shows @p title; a stop asked for before now is forgotten
    virtual void begin(const QString &title) = 0;
    /// The number of steps
    virtual void setMaximum(int maximum) = 0;
    /// The step reached
    virtual void setValue(int value) = 0;
    /// The line of text under the progress bar
    virtual void setText(const QString &text) = 0;
    /// Lets the user's input through (Escape, the close button), then tells whether they asked the work to stop
    virtual bool stopRequested() = 0;
    /// Whether the user has asked the work to stop, without letting more input through
    virtual bool stopped() const = 0;
    /// The work has ended: closes the window
    virtual void end() = 0;
};

#endif // EXPORTPROGRESS_H
