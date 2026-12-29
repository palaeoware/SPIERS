/**
 * @file
 * Source: Import of the settings file of SPIERS 1.1 (the last Visual Basic version)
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

#include "app/globals.h"
#include "app/workprogress.h"
#include "io/fileio.h"
#include "io/spe/legacysettings.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/projectmanager.h"
#include "project/segment.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QString>
#include <QtDebug>

#include <optional>

// A SPIERS 1.1 settings file holds fixed-size tables, whatever the dataset uses
static constexpr int LEGACY_CURVES = 255;            /// Curves in the curve tables
static constexpr int LEGACY_CURVE_POINTS = 100;      /// Points of a curve on a slice (the spline files)
static constexpr int LEGACY_MASKS = 256;             /// Masks in the mask tables (a mask number is one byte)
static constexpr int LEGACY_OUTPUT_OBJECTS = 201;    /// Output objects in the output tables
static constexpr int LEGACY_POLYNOMIAL_TERMS = 10;   /// Terms of a segment's polynomial for each colour
static constexpr int LEGACY_SEGMENTS = 8;            /// Segments in the segment tables

int GetShort(QDataStream *in, int &readErrors)
{
    qint16 val;
    * in >> val;
    if (in->status())
    {
        //qDebug() << "getshort" << in->status();
        readErrors++;
    }
    return static_cast<int>(val);
}

static int GetInt(QDataStream *in, int &readErrors)
{
    qint32 val;
    *in >> val;           // extract int - hope endianness is correct!
    if (in->status())
    {
        //qDebug() << "getint" << in->status();
        readErrors++;
    }
    return val;
}

static int GetBool(QDataStream *in, int &readErrors)
{
    qint16 val;
    *in >> val;           // extract int - hope endianness is correct!
    if (in->status())
    {
        //qDebug() << "getbool" << in->status();
        readErrors++;
    }
    if (val < 0) return true;
    else return false;
}

static int GetVariantInt(QDataStream *in, int &readErrors)
{
    int test;
    test = GetShort(in, readErrors);
    if (test == 0)
    {
        if (in->status()) readErrors++;
        return 0;
    }
    else
    {
        test = GetShort(in, readErrors);
        if (in->status())
        {
            //qDebug() << "getvariantint" << in->status();
            readErrors++;
        };
        return test;
    }
}

static double GetDouble(QDataStream *in, int &readErrors)
{
    double test;
    *in >> test;
    if (in->status())
    {
        //qDebug() << "getdouble" << in->status();
        readErrors++;
    };
    return test;
}

static void GetBytes(QDataStream *in, char *ptr, int bytes, int &readErrors)
{
    in->readRawData(ptr, bytes);
    if (in->status())
    {
        //qDebug() << "getbytes" << in->status();
        readErrors++;
    };
    return;
}

static QString GetString(QDataStream *in, int &readErrors)
//All strings have a double terminator - it's something <32 followed by 0.
//Nope, have found a case where it's a legitimate character followed by a 0!

{
    qint8 a;
    QString text = "";
    do
    {
        *in >> a;
        text.append(QChar::fromLatin1(char(a)));
    }
    while (a != 0);
    *in >> a;
    if (a == 0) //2nd 0 - lose first as well
    {
        text = text.left(text.size() - 1);
    }
    else
        //oops, we've read into next string
    {
        qint64 pos = in->device()->pos();
        in->device()->seek(pos - 1);
        text = text.left(text.size() - 2);
    }

    if (in->status())
    {
        //qDebug() << "getstring" << in->status();
        readErrors++;
    };
    return text;
}


/**
 *
 * Why a settings file whose first field is @p storedVersion cannot be
 * imported; empty for version -6 (SPIERS 1.1), the one that can. The file
 * versions are stored negated; 0 or more is a file from before versions.
 *
 **/
static QString unsupportedVersionMessage(int storedVersion)
{
    if (storedVersion >= 0)
    {
        return QStringLiteral("Import from this version of SPIERS not implemented - convert to most recent VB version, then try again");
    }
    switch (storedVersion)
    {
    case -1:
    case -2:
    case -4:
    case -5:
        return QString("Import from this version of SPIERS (file version %1) not implemented - convert to most recent VB version, then try again").arg(-storedVersion);
    case -3:
        return QStringLiteral("ERROR - file version 3 not supported");
    case -6:
        return QString();
    default:
        return QString::asprintf("Settings file is version %d - too recent for this version of SPIERSedit, sorry!", storedVersion);
    }
}

static void GetSettingsMinus6(Project &project, QDataStream *in)
{

    //Import from last VB version of SPIERS. This is a painful series of bodges, but if it works it works!
    int n, m, o;
    bool temp;
    QString stemp;
    int itemp;
    double dtemp;

    int readErrors = 0; /// Reads that went past the end of the file
    // A file that ends early (the user chose to import it anyway): a setting it does not
    // reach keeps its default, rather than the 0 the stream gives past the end
    auto reached = [in]()
    {
        return in->status() == QDataStream::Ok;
    };
    auto shortOr = [in, &readErrors](int fallback)
    {
        const int value = GetShort(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto intOr = [in, &readErrors](int fallback)
    {
        const int value = GetInt(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto boolOr = [in, &readErrors](bool fallback)
    {
        const bool value = GetBool(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    auto doubleOr = [in, &readErrors](double fallback)
    {
        const double value = GetDouble(in, readErrors);
        return in->status() == QDataStream::Ok ? value : fallback;
    };
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenUp = shortOr(brushSettings.brightenUp);
    });
    project.updateBrushSettings([&](ProjectBrushSettings &brushSettings)
    {
        brushSettings.brightenDown = shortOr(brushSettings.brightenDown);
    });
    project.setSegmentCount(shortOr(project.segmentCount()));

    //set up segment structures - clear any existing
    qDeleteAll(project.takeSegments());
    for (n = 0; n < project.segmentCount(); n++)
    {
        project.addSegment(new Segment(project, QString::asprintf("Segment %d", n + 1)));
    }


    //two dummys
    stemp = GetString(in, readErrors);
    stemp = GetString(in, readErrors);

    //get segment names
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        stemp = GetString(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->Name = stemp;
    }

    //now seg colours - a 2D variant array - yuck! This seems to work...

    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->Colour[0] = itemp;
    }

    itemp = GetVariantInt(in, readErrors); //dummy - should be 0
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->Colour[1] = itemp;
    }

    itemp = GetVariantInt(in, readErrors); //dummy - should be 0
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetVariantInt(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->Colour[2] = itemp;
    }

    //now LinPercents
    for (n = 0; n < LEGACY_SEGMENTS; n++)
        for (m = 0; m < 3; m++)
        {
            itemp = GetShort(in, readErrors);
            if (n < project.segmentCount() && reached()) project.segments()[n]->LinPercent[m] = itemp;
        }


    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->LinGlobal = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        temp = GetBool(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->LinInvert = temp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->NeighbourBright = dtemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetInt(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->NeighbourSparse = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        temp = GetBool(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->NeighbourSingle = temp;
    }


    const int sampleArraySize = GetInt(in, readErrors);
    QByteArray sampleArray(qMax(0, sampleArraySize) * 4, 0);
    GetBytes(in, sampleArray.data(), static_cast<int>(sampleArray.size()), readErrors); // past the end: none, one read error as before
    if (reached())
    {
        project.setSampleArraySize(sampleArraySize);
        project.setSampleArray(sampleArray);
    }

    //a dummy
    stemp = GetString(in, readErrors);

    //Now Masks!
    //First problem - MaxUsedMask (MasksCount) is NOT the first item, so
    //read all into local fixed size arrays - then do the object creation and copying
    //note that the 255 limit will have to stay - Masks array is bytes - so could actually create static arrays here! Will be simpler!
    //No, stick to dynamic.


    // Each value read from the file; where the file ends early, empty: the new mask's own
    std::optional<QString> MaskNames[LEGACY_MASKS];
    std::optional<int> MaskForeColours[LEGACY_MASKS][3];
    std::optional<int> MaskBackColours[LEGACY_MASKS][3];
    std::optional<bool> MaskShow[LEGACY_MASKS];
    std::optional<bool> MaskWrite[LEGACY_MASKS];
    std::optional<int> MaskContrasts[LEGACY_MASKS];
    std::optional<bool> MaskLock[LEGACY_MASKS];

    for (n = 0; n < LEGACY_MASKS - 1; n++) //Does only seem to want 255 - no idea why, but it works
    {
        stemp = GetString(in, readErrors);
        if (reached()) MaskNames[n] = stemp;
    }

    for (m = 0; m < 3; m++) for (n = 0; n < LEGACY_MASKS; n++)
        {
            itemp = GetInt(in, readErrors);
            if (reached()) MaskForeColours[n][m] = itemp;
        }
    for (m = 0; m < 3; m++) for (n = 0; n < LEGACY_MASKS; n++)
        {
            itemp = GetInt(in, readErrors);
            if (reached()) MaskBackColours[n][m] = itemp;
        }
    for (n = 0; n < LEGACY_MASKS; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskShow[n] = temp;
    }
    for (n = 0; n < LEGACY_MASKS; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskWrite[n] = temp;
    }
    for (n = 0; n < LEGACY_MASKS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (reached()) MaskContrasts[n] = itemp;
    }
    for (n = 0; n < LEGACY_MASKS; n++)
    {
        temp = GetBool(in, readErrors);
        if (reached()) MaskLock[n] = temp;
    }

    project.setMaxUsedMask(shortOr(project.maxUsedMask()));
    project.setSelectedMask(shortOr(project.selectedMask()));
    project.setSelectedRightMask(shortOr(project.selectedRightMask()));

    //NOW we can put them into mask settings structure
    qDeleteAll(project.takeMaskSettings());
    for (n = 0; n <= project.maxUsedMask(); n++)
    {
        project.addMaskSetting(new Mask(project, QString::asprintf("Mask %d", n + 1)));
        Mask *mask = project.maskSettings()[n];
        if (MaskNames[n]) mask->Name = *MaskNames[n];
        for (m = 0; m < 3; m++) if (MaskForeColours[n][m]) mask->ForeColour[m] = *MaskForeColours[n][m]; //r,g,b
        for (m = 0; m < 3; m++) if (MaskBackColours[n][m]) mask->BackColour[m] = *MaskBackColours[n][m]; //r,g,b
        if (MaskShow[n]) mask->Show = *MaskShow[n];
        if (MaskWrite[n]) mask->Write = *MaskWrite[n];
        if (MaskContrasts[n]) mask->Contrast = *MaskContrasts[n];
        if (MaskLock[n]) mask->Lock = *MaskLock[n];
        //MasksSettings[n]->ListOrder=n;
    }

    //Next up is polynomial generation settings for segments.
    for (m = 0; m < LEGACY_POLYNOMIAL_TERMS; m++) for (n = 0; n < LEGACY_SEGMENTS; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < project.segmentCount() && reached()) project.segments()[n]->PolyRedConsts[m] = dtemp;
        }
    for (m = 0; m < LEGACY_POLYNOMIAL_TERMS; m++) for (n = 0; n < LEGACY_SEGMENTS; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < project.segmentCount() && reached()) project.segments()[n]->PolyGreenConsts[m] = dtemp;
        }
    for (m = 0; m < LEGACY_POLYNOMIAL_TERMS; m++) for (n = 0; n < LEGACY_SEGMENTS; n++)
        {
            dtemp = GetDouble(in, readErrors);
            if (n < project.segmentCount() && reached()) project.segments()[n]->PolyBlueConsts[m] = dtemp;
        }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyKall = dtemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyOrder = static_cast<int>(dtemp);
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolySparse = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyRetries = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyConverge = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyScale = dtemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->PolyContrast = itemp;
    }
    //all seems to work fine here... as if I care!

    //Curves. All easy I hope.
    project.setCurveCount(shortOr(project.curveCount()));
    //qDeleteAll(Curves.begin(), Curves.end());
    //Curves.clear();

    project.updateSlices([](ProjectSlices &slices)
    {
        slices.fullFiles = slices.files;
    }); //need this for appending a curve.... might do some harm later, so will clear it
    for (n = 0; n < project.curveCount(); n++)
    {
        project.addCurve(new Curve(project, QString::asprintf("Curve %d", n + 1)));
    }

    //a dummy - don't ask why
    stemp = GetString(in, readErrors);
    for (n = 0; n < LEGACY_CURVES - 1; n++) //Does only seem to want 255 - no idea why, but it works
    {
        stemp = GetString(in, readErrors);
        if (n < project.curveCount() && reached()) project.curves()[n]->Name = stemp;
    }


    for (m = 0; m < 3; m++) for (n = 0; n < LEGACY_CURVES; n++) //There are 255 not 256 curves
        {
            itemp = GetInt(in, readErrors);
            if (n < project.curveCount() && reached()) project.curves()[n]->Colour[m] = itemp;
        }
    for (n = 0; n < LEGACY_CURVES; n++) //There are 255 not 256 curves
    {
        temp = GetBool(in, readErrors);
        if (n < project.curveCount() && reached()) project.curves()[n]->Closed = temp;
    }
    for (n = 0; n < LEGACY_CURVES; n++) //There are 255 not 256 curves
    {
        temp = GetBool(in, readErrors);
        if (n < project.curveCount() && reached()) project.curves()[n]->Filled = temp;
    }
    for (n = 0; n < LEGACY_CURVES; n++) //There are 255 not 256 curves
    {
        itemp = GetShort(in, readErrors);
        if (n < project.curveCount() && reached()) project.curves()[n]->Segment = itemp;
    }
    project.setSelectedCurve(shortOr(project.selectedCurve()));

    for (n = 0; n < project.curveCount(); n++) project.curves()[n]->ListOrder = n;

    //Now Output Objects. Again, need to buffer to local arrays.
    //Currently DON'T store any of these - not importing output objects
    int OutKeys[LEGACY_OUTPUT_OBJECTS];
    int OutResamples[LEGACY_OUTPUT_OBJECTS];
    Q_UNUSED(OutKeys);
    Q_UNUSED(OutResamples);


    for (n = 0; n < LEGACY_OUTPUT_OBJECTS; n++)
        OutKeys[n] = GetShort(in, readErrors);
    for (n = 0; n < LEGACY_OUTPUT_OBJECTS; n++)
        OutResamples[n] = GetShort(in, readErrors);


    itemp = GetShort(in, readErrors);

    qDeleteAll(project.takeOutputObjects());
    project.setOutputObjectsCount(0);

    //  for (n=0; n<OutputObjectsCount; n++)
//      {sstring.sprintf("Output Object %d",n+1); OutputObjects.append(new OutputObject(sstring));}

    //stash keys and resamples
    /*  for (n=0; n<project.outputObjectsCount(); n++)
        {
            project.outputObjects()[n]->Key=static_cast<uchar>(OutKeys[n]);
            project.outputObjects()[n]->Resample=static_cast<int>(OutResamples[n]);
        }
    */
    for (o = 0; o < LEGACY_MASKS; o++) for (m = 0; m < LEGACY_SEGMENTS; m++) for (n = 0; n < LEGACY_OUTPUT_OBJECTS; n++)
            {
                temp = GetBool(in, readErrors);
                /*      if (n<project.outputObjectsCount())
                        {
                            if (temp) //mask o and seg m are a pair for object n
                            {
                                project.outputObjects()[n]->ComponentMasks.append(o);
                                project.outputObjects()[n]->ComponentSegments.append(m);
                                project.outputObjects()[n]->ComponentCount++;
                            }
                            //OutputObjects[n]->ListOrder=n;

                        }
                */
            }

    project.setPixPerMM(doubleOr(project.pixPerMM()));
    project.setSlicePerMM(doubleOr(project.slicePerMM()));
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.skewDown = doubleOr(display.skewDown);
        display.skewLeft = doubleOr(display.skewLeft);
    });

    project.updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.lastOutputFile = shortOr(output.lastOutputFile);
        output.firstOutputFile = shortOr(output.firstOutputFile);
    });

    for (m = 0; m < 3; m++) for (n = 0; n < LEGACY_OUTPUT_OBJECTS; n++)
        {
            itemp = GetShort(in, readErrors);
            if (n < project.outputObjectsCount()) project.outputObjects()[n]->Colour[m] = itemp;
        }

    temp = GetBool(in, readErrors); // show toolbox setting - don't keep
    temp = GetBool(in, readErrors); // show gen toolbox setting - don't keep
    //now some Zoom Mode stuff - ignore
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);

    //now some GUI settings - again ignore
    itemp = GetShort(in, readErrors); //Brush Mode
    itemp = GetShort(in, readErrors); //Mode
    itemp = GetShort(in, readErrors); //Square/round

    itemp = GetShort(in, readErrors); //Various menu checks
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors); //trans setting
    itemp = GetShort(in, readErrors); //position in dataset


    project.updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.maxTriangles = intOr(output.maxTriangles);
        if (output.maxTriangles < 5) output.maxTriangles = 2000;
    });


    //5 more booleans for menu state
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);
    itemp = GetShort(in, readErrors);

    //v4 now
    const int colMonoScale = shortOr(1); // not reached: no binning (a new project's 0 would divide by zero)
    project.updateGeometry([colMonoScale](ProjectGeometry &geometry)
    {
        geometry.colMonoScale = colMonoScale;
    });

    itemp = GetShort(in, readErrors); //allows for 0 base of RangeBases array - which appears to be an error
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->RangeBase = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        itemp = GetShort(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->RangeTop = itemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->RangeCenter = dtemp;
    }
    for (n = 0; n < LEGACY_SEGMENTS; n++)
    {
        dtemp = GetDouble(in, readErrors);
        if (n < project.segmentCount() && reached()) project.segments()[n]->RangeGradient = dtemp;
    }

    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeHardFill = boolOr(generation.rangeHardFill);
    });
    project.updateGenerationSettings([&](ProjectGenerationSettings &generation)
    {
        generation.rangeSelectedOnly = boolOr(generation.rangeSelectedOnly);
    });


    //v5 now
    project.updateDisplaySettings([&](ProjectDisplaySettings &display)
    {
        display.contrastMin = shortOr(display.contrastMin);
        display.contrastMax = shortOr(display.contrastMax);
    });
    project.updateOutputSettings([&](ProjectOutputSettings &output)
    {
        output.zDownsample = shortOr(output.zDownsample);
        output.xyDownsample = shortOr(output.xyDownsample);
        output.pixelSensitivity = shortOr(output.pixelSensitivity);

        output.mirroring = boolOr(output.mirroring);
    });


    for (m = 0; m < LEGACY_CURVES; m++) for (n = 0; n < LEGACY_OUTPUT_OBJECTS; n++) //out curves
        {
            temp = GetBool(in, readErrors);
            /*      if (temp) //curve m is in object n
                    {
                        project.outputObjects()[n]->CurveComponents.append(m);
                        project.outputObjects()[n]->CurveComponentCount++;
                    }
            */
        }

    project.updateSlices([](ProjectSlices &slices)
    {
        slices.stretches.clear();
        for (int i = 0; i <= slices.files.count(); i++) slices.stretches.append(i);

        slices.fullStretches = slices.stretches;
    });

    if (readErrors > 0)
    {
        QString Mess = QString::asprintf("Warning - %d read errors encountered in settings file", readErrors);
        Message(Mess);
        DumpSettings(project);
    }

//  qDebug()<<"Finished Import";
    return;
}

bool GetSettings(Project &project, QDir srcdir)
//This is old Vb import one
{
    //returns false if it can't find a settings file
    int tempint;

    ApplyDefaultSettings(project); //will be overridden by anything we can read in

    QString Fname = srcdir.canonicalPath() + "/" +  "settings.dat";

    //Files.at(CurrentFile);
    //int lastsep=Fname.lastIndexOf("\\");  //this is last separator in path
    //QString sfname=Fname.left(lastsep);
    //sfname.append("/"+SettingsFileName+"/settings.dat");

    QFile file(Fname);
    if (!file.open(QIODevice::ReadOnly))
    {
        Message("No settings file - using defaults");
        return false;
    }

    QDataStream in(&file);    // Set up the datastream object
    in.setByteOrder(QDataStream::LittleEndian);  //Windows is LE, so will keep ALL our datafiles LE
    int readErrors = 0; // the version field only: GetSettingsMinus6(project) counts its own
    tempint = GetShort(&in, readErrors);

    // Import checks the version first (legacySettingsUnsupported()); the defaults stay for another version
    const QString unsupported = unsupportedVersionMessage(tempint);
    if (!unsupported.isEmpty())
    {
        Message(unsupported);
        return true;
    }
    GetSettingsMinus6(project, &in);
    file.close();
    return true;
}

QString legacySettingsUnsupported(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        return QString(); // GetSettings(project) uses the defaults
    }
    QDataStream in(&file);
    in.setByteOrder(QDataStream::LittleEndian);
    int readErrors = 0;
    return unsupportedVersionMessage(GetShort(&in, readErrors));
}

/**
 *
 * Whether the SPIERS 1.1 settings file @p fileName (version -6) ends before
 * everything GetSettingsMinus6() reads: it reads the file the same way, with
 * the same helpers in the same order, and keeps nothing. Import asks before
 * it changes anything (GetSettingsMinus6() would report read errors). False
 * for a file it cannot open or of another version: those have their own
 * messages.
 *
 **/
bool LegacySettingsEndEarly(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    QDataStream *in = &stream;
    int readErrors = 0;
    if (GetShort(in, readErrors) != -6) return false;

    auto shorts = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetShort(in, readErrors);
    };
    auto ints = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetInt(in, readErrors);
    };
    auto doubles = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetDouble(in, readErrors);
    };
    auto strings = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetString(in, readErrors);
    };
    auto variants = [in, &readErrors](int count)
    {
        for (int i = 0; i < count; i++) GetVariantInt(in, readErrors);
    };
    auto bools = shorts; // GetBool() reads a short

    shorts(3); // brighten up, down, segment count
    strings(2 + LEGACY_SEGMENTS); // two dummies, segment names
    variants(LEGACY_SEGMENTS + 1 + LEGACY_SEGMENTS + 1 + LEGACY_SEGMENTS); // segment colours
    shorts(LEGACY_SEGMENTS * 3 + LEGACY_SEGMENTS); // linear percentages, global
    bools(LEGACY_SEGMENTS); // linear invert
    doubles(LEGACY_SEGMENTS); // neighbour brightness
    ints(LEGACY_SEGMENTS); // neighbour sparseness
    bools(LEGACY_SEGMENTS); // neighbour single
    const int sampleArraySize = GetInt(in, readErrors);
    if (sampleArraySize > 0 && in->status() == QDataStream::Ok
            && in->skipRawData(sampleArraySize * 4) != sampleArraySize * 4)
    {
        readErrors++;
    }
    strings(1 + LEGACY_MASKS - 1); // dummy, mask names
    ints(3 * LEGACY_MASKS * 2); // mask colours
    bools(LEGACY_MASKS * 2); // show, write
    shorts(LEGACY_MASKS); // contrast
    bools(LEGACY_MASKS); // lock
    shorts(3); // highest mask, selected masks
    doubles(3 * LEGACY_POLYNOMIAL_TERMS * LEGACY_SEGMENTS + LEGACY_SEGMENTS + LEGACY_SEGMENTS); // polynomial constants, Kall, order
    shorts(LEGACY_SEGMENTS * 3); // sparse, retries, converge
    doubles(LEGACY_SEGMENTS); // scale
    shorts(LEGACY_SEGMENTS); // contrast
    shorts(1); // curve count
    strings(1 + LEGACY_CURVES - 1); // dummy, curve names
    ints(3 * LEGACY_CURVES); // curve colours
    bools(LEGACY_CURVES * 2); // closed, filled
    shorts(LEGACY_CURVES + 1); // segment, selected curve
    shorts(LEGACY_OUTPUT_OBJECTS * 2 + 1); // output keys, resampling, count
    bools(LEGACY_MASKS * LEGACY_SEGMENTS * LEGACY_OUTPUT_OBJECTS); // output object components
    doubles(4); // pixels and slices per mm, skews
    shorts(2 + 3 * LEGACY_OUTPUT_OBJECTS); // last and first output file, output colours
    bools(2); // toolbox settings
    shorts(5 + 3 + 6); // zoom, brush and menu settings
    ints(1); // maximum triangles
    shorts(5); // menu settings
    shorts(2 + LEGACY_SEGMENTS + LEGACY_SEGMENTS); // colour scale, dummy, range base, top
    doubles(LEGACY_SEGMENTS * 2); // range centre, gradient
    bools(2); // range hard fill, selected only
    shorts(2 + 3); // contrast, downsampling, pixel sensitivity
    bools(1 + LEGACY_CURVES * LEGACY_OUTPUT_OBJECTS); // mirroring, output curves
    return readErrors > 0;
}

void importLegacyCurves(Project &project, WorkProgress &progress, QDir source)
{
    const int curveCount = project.curveCount();
    const QStringList FilesToCopy = source.entryList();
    const QString n1 = source.canonicalPath();
    int counter = 0; //for curves
    int readErrors = 0; /// Curve file reads that went past the end of the file
    for (const QString &str : FilesToCopy)
    {
        if (str.left(6) != "curves") continue;
        QFile f(n1 + "/" + str);
        if (f.size() == 408518)
        {

            if (!f.open(QIODevice::ReadOnly)) continue;
            QDataStream in(&f);    // Set up the datastream object
            in.setByteOrder(QDataStream::LittleEndian);  //Windows is LE, so will keep ALL our datafiles LE
            double dummy;
            in >> dummy; //should be -100000 - don't bother to check!
            //now read splinex (0 to 254, 0 to 99)
            //temp arrays first
            double SplineX[LEGACY_CURVES][LEGACY_CURVE_POINTS];
            double SplineY[LEGACY_CURVES][LEGACY_CURVE_POINTS];
            int SplineCount[LEGACY_CURVES];


            for (int j = 0; j < LEGACY_CURVE_POINTS; j++)
                for (int i = 0; i < LEGACY_CURVES; i++)
                {
                    in >> SplineX[i][j];
                }

            for (int j = 0; j < LEGACY_CURVE_POINTS; j++)
                for (int i = 0; i < LEGACY_CURVES; i++)
                {
                    in >> SplineY[i][j];
                }

            for (int i = 0; i < LEGACY_CURVES; i++)
                SplineCount[i] = GetShort(&in, readErrors);


            //OK, now we can try filling

            for (int i = 0; i < curveCount; i++)
            {


                project.curves()[i]->SplinePoints[counter]->Count = SplineCount[i];

                for (int j = 0; j < SplineCount[i]; j++)
                {
                    project.curves()[i]->SplinePoints[counter]->X.append(SplineX[i][j]);
                    project.curves()[i]->SplinePoints[counter]->Y.append(SplineY[i][j]);
                }
            }
            counter++;

        }
        else
        {

            //Curve files the wrong size - need to just blank all the curves
            for (int i = 0; i < curveCount; i++)
            {
                if (counter < project.curves()[i]->SplinePoints.count())
                {
                    project.curves()[i]->SplinePoints[counter]->Count = 0;
                    project.curves()[i]->SplinePoints[counter]->X.clear();
                    project.curves()[i]->SplinePoints[counter]->Y.clear();
                }
            }
            counter++;
        }
    }

    if (readErrors != 0)
    {
        if (progress.ask(QStringLiteral("Import Curves"), QStringLiteral("Errors encountered with curve import - should I reset curves to avoid crashes?"), WorkQuestion::YesNo))
            //clear all curves
        {
            const QList<Curve *> dead = project.takeCurves();
            for (const Curve *curve : dead) curve->markSegmentSlicesChanged(&project);
            qDeleteAll(dead);
            project.setCurveCount(0);
            project.setSelectedCurve(-1);
        }
    }
}
