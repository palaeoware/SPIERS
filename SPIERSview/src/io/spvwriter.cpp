/**
 * @file
 * Source: Spvwriter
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
#include <QFile>

#include "io/spvwriter.h"
#include "app/failurereport.h"
#include "app/workprogress.h"
#include "app/globals.h"
#include "io/vaxml.h"
#include "project/svobject.h"
#include "app/staticfunctions.h"
#include "gui/mainwindow/mainwindow.h"
#include "ui_mainwindow.h"
#include "project/project.h"

/**
 * @brief SPVWriter::SPVWriter
 */
SPVWriter::SPVWriter(Project &project, WorkProgress &progress)
    : m_project(project), m_progress(progress)
{
}


/**
 * @brief SPVWriter::writeFile
 * @param withpd
 */
bool SPVWriter::writeFile(bool withPolydata)
{
    return writeSPV(withPolydata);
}

/**
 * @brief writeFinalised
 */
void SPVWriter::writeFinalised()
{
    QFile OutputFile(m_project.fileState().fileName);
    if (OutputFile.open(QIODevice::WriteOnly) == false)
    {
        reportFailure(FailureSeverity::Warning, "File Error", "Can't open SPV file for writing - is it set to read-only?");
        return;
    }

    VAXML v(m_project, m_progress);
    if (v.writeVAXML(m_project.fileState().fileName, true) == false) return;

    //Add the STLs
    //2. Write VAXML in text mode
    //3. Write compressed STLs
}

/**
 * @brief SPVWriter::writeSPV
 * Write new version of SPV out
 * @param withPolydata
 * @return false if the file could not be opened (the user has been told)
 */
bool SPVWriter::writeSPV(bool withPolydata)
{
    bool tempbool;

    QFile OutputFile(m_project.fileState().fileName);
    if (OutputFile.open(QIODevice::WriteOnly) == false)
    {
        reportFailure(FailureSeverity::Warning, "File Error", "Can't open SPV file for writing - is it set to read-only?");
        return false;
    }

    QDataStream out(&OutputFile);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setVersion(QDataStream::Qt_4_4);

    // SPV v1 files do not have a versioning system.
    // All versions >= 2 start with a -1 followed by the real
    // version number.
    out << static_cast<double>(-1);
    out << static_cast<int>(SPVFILEVERSION);

    // Total count of objects (for progress bar)
    int c = 0;
    out << (int)m_project.spvs().count();
    for (int i = 0; i < m_project.spvs().count(); i++)
        c += m_project.spvs()[i]->ComponentObjects.count();
    out << c;

    // Save memory is checked
    out << m_project.options().saveMemory;

    // Some global settings... maybe just matrix for now
    for (int i = 0; i < m_project.spvs().count(); i++) //NEW - do each SPV
    {
        SPV *s = m_project.spvs()[i];
        out << s->filenamenopath; //NEW
        out << (int)s->ComponentObjects.count();
        out << s->PixPerMM;
        out << s->SlicePerMM;
        out << s->SkewDown / s->PixPerMM;;
        out << s->SkewLeft / s->SlicePerMM;
        out << s->iDim;
        out << s->jDim;
        out << s->kDim;
        out << s->MirrorFlag;

        for (int i = 0; i < s->kDim + 1; i++)
            out << s->stretches[i];

        //NEW - removed matrix for SPV
        //Now the component object details
        for (int i = 0; i < s->ComponentObjects.count(); i++)
        {
            SVObject *o = s->ComponentObjects[i];
            out << o->Name;
            out << o->Key;
            out << o->Colour[0];
            out << o->Colour[1];
            out << o->Colour[2];
            if (o->Transparency < 0)
                out << static_cast<int>(0);
            else
                out << o->Transparency; //bodge for backward compatibility
            out << o->IsGroup;
            out << o->InGroup;
            out << o->Position;
            out << o->Visible;
            out << o->Resample;
            if (o->IslandRemoval < 0)
                out << static_cast<int>(0);
            else
                out << o->IslandRemoval; //bodge for backward compatibility
            if (o->Smoothing < 0)
                out << static_cast<int>(0);
            else
                out << o->Smoothing; //bodge for backward compatibility

            if (o->buggedData) out << o->ResampleType - 10000;
            else out << o->ResampleType;

            // Write martix - transpose it to write
            StaticFunctions::transposeMatrix(o->matrix);
            for (int i = 0; i < 16; i++)
                out << o->matrix[i];
            // ... and Transpose it back so we can keep using it
            StaticFunctions::transposeMatrix(o->matrix);

            out << o->Index;
            out << o->scale;
        }

        //Now the data
        for (int i = 0; i < s->ComponentObjects.count(); i++)
        {
            SVObject *o = s->ComponentObjects[i];
            if (!(o->IsGroup))
            {
                if (o->AllSlicesCompressed) //Not done by slice
                {
                    out << -3;
                    out << o->AllSlicesSize;
                    OutputFile.write(reinterpret_cast<char *>(o->AllSlicesCompressed), o->AllSlicesSize);
                }
                else
                {
                    out << (s->kDim - 2); //this is the number of pieces thing - always kdim -2 on a writeback
                    //we know how many slice there will be - it's Kdim

                    for (int j = 0; j < s->kDim - 2; j++) //allow for two end caps
                    {
                        if (o->compressedslices.count() == 0) //<v5, no comp slices
                            out << static_cast<int>(-1);
                        else
                        {
                            CompressedSlice *sl = o->compressedslices[j + 1];

                            if (sl->empty)
                            {
                                //no data, just write a -1
                                out << static_cast<int>(-1);
                            }
                            else
                            {
                                out << static_cast<int>(0); //code for there is a grid and then data
                                //write the grid
                                out.writeRawData(reinterpret_cast<char *>(sl->grid), s->GridSize);
                                //now write the compressed data
                                out << sl->datasize;
                                out.writeRawData(reinterpret_cast<char *>(sl->data), sl->datasize);
                            }
                        }

                    }
                }
                //and now optionally write the polydata object too
                out << withPolydata;
                if (withPolydata) o->WritePD(m_progress, &OutputFile);
            }
        }

    }

    //Now the orphan objects - which can only be groups
    QList <SVObject *> AllObs;
    AllObs = m_project.objects();
    for (int i = 0; i < m_project.spvs().count(); i++)
        for (int j = 0; j < m_project.spvs()[i]->ComponentObjects.count(); j++)
        {
            int p = AllObs.indexOf(m_project.spvs()[i]->ComponentObjects[j]);
            if (p == -1) exit(20);
            AllObs.removeAt(p);
        }

    // AllObs should now just list orphan groups
    out << (int)AllObs.count();
    for (int i = 0; i < AllObs.count(); i++)
    {
        SVObject *o = AllObs[i];
        out << o->Name;
        out << o->Key;
        out << o->IsGroup;
        out << o->InGroup;
        out << o->Position;
        out << o->Visible;
        out << o->Index;
    }

    // Info lists
    out << QString("InfoLists");
    out << m_project.information().comments;
    out << m_project.information().references;
    out << m_project.information().authors;
    out << m_project.information().specimens;
    out << m_project.information().provenances;
    out << m_project.information().classificationNames;
    out << m_project.information().classificationRanks;
    out << m_project.information().titles;

    // Scale ball color and matrix - this is no longer needed as scale ball has been removed
    out << m_project.viewSettings().scaleBallColour[0];
    out << m_project.viewSettings().scaleBallColour[1];
    out << m_project.viewSettings().scaleBallColour[2];
    out << m_project.viewSettings().scaleBallScale; //resize applied to ball - for scale calc
    for (int i = 0; i < 16; i++) out << m_project.viewSettings().scaleMatrix[i];

    // Is Quadric fedelity checked?
    tempbool = m_project.options().quadricFidelityReduction;
    out << tempbool;

    // Is Scale ball shown? - this is no longer needed as scale ball has been removed
    tempbool = m_project.viewSettings().showScaleBall;
    out << tempbool;

    // Background colour
    out << m_project.viewSettings().colorBackgroundRed << m_project.viewSettings().colorBackgroundGreen << m_project.viewSettings().colorBackgroundBlue;

    // Scale Grid - colour, options, fonts
    out << m_project.viewSettings().colorGridRed << m_project.viewSettings().colorGridGreen << m_project.viewSettings().colorGridBlue;
    out << m_project.viewSettings().colorGridMinorRed << m_project.viewSettings().colorGridMinorGreen << m_project.viewSettings().colorGridMinorBlue;
    out << int(3) << m_project.viewSettings().showMinorGridLines << m_project.viewSettings().showMinorGridValues << m_project.viewSettings().showScaleGrid;

    //int(0) was font size, no longer used

    // This tagged on the end to keep some sort of file compatibility
    for (int i = 0; i < m_project.spvs().count(); i++) //NEW - do each SPV
    {
        SPV *s = m_project.spvs()[i];
        for (int i = 0; i < s->ComponentObjects.count(); i++)
        {
            SVObject *o = s->ComponentObjects[i];
            out << o->Shininess;
            out << o->Transparency; //these might now be <0
            out << o->IslandRemoval; //these might now be <0
            out << o->Smoothing; //these might now be <0
        }
    }

    //lighting block

    out << m_project.viewSettings().mainLightXYAngle;
    out << m_project.viewSettings().mainLightZPos;
    out << m_project.viewSettings().mainLightPower;
    out << m_project.viewSettings().mainLightColour;
    out << m_project.viewSettings().secondaryLightActive;
    out << m_project.viewSettings().headlightActive;
    out << m_project.viewSettings().secondaryLightXYAngle;
    out << m_project.viewSettings().secondaryLightZPos;
    out << m_project.viewSettings().secondaryLightPower;
    out << m_project.viewSettings().secondaryLightColour;
    out << m_project.viewSettings().headlightPower;
    out << m_project.viewSettings().headlightColour;
    out << m_project.viewSettings().mainLightShadows;
    out << m_project.viewSettings().secondaryLightShadows;
    out << m_project.viewSettings().headlightShadows;

    return true;
}
