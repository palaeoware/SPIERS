/**
 * @file
 * Header: SPV Writer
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

#ifndef SPVWRITER_H
#define SPVWRITER_H


class Project;
class WorkProgress;

class SPVWriter
{
public:
    SPVWriter(Project &project, WorkProgress &progress);
    void writeFile(bool);
    void writeFinalised();

private:
    Project &m_project;
    WorkProgress &m_progress; /// Where the work shows its progress

    void writeSPV(bool withPolydata);
};

#endif // SPVWRITER_H
