/**
 * @file
 * Source: Spvreader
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
#include "io/spvreader.h"
#include <stdio.h>
#include <string.h>
#include <QMessageBox>
#include <QPushButton>
#include <QFile>
#include <QDataStream>
#include <QTextStream>
#include <QElapsedTimer>
#include <QDebug>

#include "app/globals.h"
#include "project/spv.h"
#include "io/spvfilecheck.h"
#include "surfacing/marchingcubes.h"
#include "zlib.h"
#include "project/svobject.h"
#include "project/compressedslice.h"
#include "gui/mainwindow/mainwindow.h"
#include "ui_mainwindow.h"
#include "io/vaxml.h"
#include "app/staticfunctions.h"
#include "project/project.h"

/**
 * @brief SPVReader::SPVReader
 */
SPVReader::SPVReader(Project &project)
    : m_project(project)
{
    m_isOpeningPart = false;
    replaceIndex = -1;
}

/**
 * @brief SPVReader::processFileReplacement
 * @param filename
 * @param SPVindex
 * @return
 */
int SPVReader::processFileReplacement(QString filename, int spvIndex)
{
    currentFilename = filename;

    // Events are processed while reading: nothing may remove or export the objects meanwhile
    mainWindow->DisableRenderCommands();

    replaceIndex = spvIndex;
    const bool wasSP2 = m_project.fileState().isSP2;
    if (!internalProcessFile(currentFilename))
    {
        m_project.fileState().isSP2 = wasSP2; // what is open stays as it was
        replaceIndex = -4;
    }
    mainWindow->EnableRenderCommands();
    return replaceIndex; //may well be an error code -2 = multipart, -3 = too old, -4 = could not be read (the user has been told)
}

/**
 * @brief SPVReader::processFile
 * @param filename
 * @return false if nothing could be read (the user has been told why)
 */
bool SPVReader::processFile(QString filename)
{
    //The old processfile stuff. This is the only external API function to the class
    //set the class-level globals
    currentFilename = filename;

    // Events are processed while reading: nothing may remove or export the objects meanwhile
    mainWindow->DisableRenderCommands();

    //call internal version with messier interface
    const bool wasSP2 = m_project.fileState().isSP2;
    const bool isRead = internalProcessFile(currentFilename);
    if (!isRead) // what is open stays as it was
    {
        m_project.fileState().isSP2 = wasSP2;
        m_project.fileState().sp2Lock = false;
    }

    mainWindow->EnableRenderCommands();
    return isRead;
}

/**
 * @brief SPVReader::fixKeyCodeData
 * Bodge to fix up any problems with key codes
 */
void SPVReader::fixKeyCodeData()
{
    //Fix any odd characters in keys
    for (int i = 0; i < m_project.objects().count(); i++)
    {
        int key = static_cast<int>(m_project.objects()[i]->Key.toLatin1());
        if (key >= 97 && key <= 122) m_project.objects()[i]->Key = (QChar(key - 64)); //to Upper
        if (key < 48 || key > 90) m_project.objects()[i]->Key = QChar(0);
        if (key >= 58 && key <= 64) m_project.objects()[i]->Key = QChar(0);
    }
}



/**
 * @brief SPVReader::fileReadFailed
 * @param fname
 * @param write
 * @param n
 */
void SPVReader::fileReadFailed(QString fname, bool write, int n)
{
    //qDebug() << "[Where I'm I?] In fileReadFailed";

    QString message;
    if (write)
        message = QString("Error code %1 - could not open file %2 for writing - it may be write-protected").arg(n).arg(fname);
    else
        message = QString("Error code %1 - could not open file %2 - does it exist?").arg(n).arg(fname);


    //qDebug() << "[Where I'm I?] In fileReadFailed - something has gone wrong, exiting! | meesage = " << message;
    QMessageBox::warning(static_cast<QWidget *>(mainWindow), "File Error", message);
}

/**
 * @brief SPVReader::sp2IsEmpty
 * @param filename
 */
void SPVReader::sp2IsEmpty(const QString &filename)
{
    QMessageBox::warning(static_cast<QWidget *>(mainWindow), "File Error",
                         QString("%1 cannot be opened: it does not list any SPV files.").arg(QFileInfo(filename).fileName()));
}

/**
 * @brief SPVReader::isOpeningPartAccepted
 * Tells the user that a file is damaged. One that only ends too early can still
 * be opened, with the missing slices blank, if they want what is there.
 * @param filename
 * @param problem from spvFileProblem()
 * @param canOpenPart
 * @return true to open it
 */
bool SPVReader::isOpeningPartAccepted(const QString &filename, const QString &problem, bool canOpenPart)
{
    const QString name = QFileInfo(filename).fileName();
    if (!canOpenPart)
    {
        QMessageBox::warning(static_cast<QWidget *>(mainWindow), "File Error", QString("%1 cannot be opened.\n\n%2").arg(name, problem));
        return false;
    }

    QMessageBox question(QMessageBox::Warning, "File Error",
                         QString("%1 is damaged.\n\n%2\n\nYou can open what is there: the missing slices will be blank.").arg(name, problem),
                         QMessageBox::NoButton, static_cast<QWidget *>(mainWindow));
    QPushButton *openButton = question.addButton("Open What Is There", QMessageBox::AcceptRole);
    question.setDefaultButton(question.addButton(QMessageBox::Cancel));
    question.exec();
    return question.clickedButton() == openButton;
}

/**
 * @brief SPVReader::internalProcessFile
 * This function checks the file exension to see if it is an SP2 or SPV file. If SP2
 * the file is processed to extract the SPV file names. Each SPV is then processed in turn.
 * If SPV the single file is processed.
 * @param filename
 * @return false if nothing could be read
 */
bool SPVReader::internalProcessFile(QString filename)
{
    //qDebug() << "[Where I'm I?] In internalProcessFile";

    QFileInfo fi(filename);

    QString path = fi.absolutePath();
    QString fname = fi.fileName();

    m_project.fileState().isSP2 = (fi.suffix() == "sp2");
    if (!m_project.fileState().isSP2)
    {
        //qDebug() << "[Where I'm I?] In internalProcessFile - about to call processSPV with NON .sp2 file | filecount = 0 | matrix = nullptr";
        return processSPV(filename, nullptr);
    }
    else
    {
        char buffer[1024];
        m_project.fileState().sp2Lock = true; //lock all interactions
        QFile in(filename);
        if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            fileReadFailed(filename, false, 13);
            return false;
        }

        bool isAnyRead = false;
        int filecount = 0;
        //Read main array of SPVs, brights and matrices
        do
        {
            do
            {
                if (in.readLine(buffer, 200) <= 0) //get line - error if nothing returned
                {
                    m_project.fileState().sp2Lock = false;
                    if (filecount == 0) sp2IsEmpty(filename);
                    return isAnyRead;
                }
            }
            while (buffer[0] == '\n' || buffer[0] == ' ' || buffer[0] == '\r'); //if it's just a return try again

            while (buffer[strlen(buffer) - 1] == '\n' || buffer[strlen(buffer) - 1] == '\r')
                buffer[strlen(buffer) - 1] = 0; //lose the newline character

            char namebuff[200];
#ifdef Q_OS_WIN
            strncpy_s(namebuff, sizeof(namebuff), buffer, _TRUNCATE);
#else
            strncpy(namebuff, buffer, sizeof(namebuff) - 1);
            namebuff[sizeof(namebuff) - 1] = '\0';
#endif

            if (strcmp("END", buffer) == 0 && filecount == 0) //Error - sp2 file does not refer to any spv files
            {
                sp2IsEmpty(filename);
                return false;
            }
            if (strcmp("END", buffer) != 0)
            {
                //float bright;
                float matrix[16];
                QString d(in.readLine());
                //bright = d.toFloat();
                for (int m = 0; m < 16; m++)
                {
                    QString d(in.readLine());
                    matrix[m] = d.toFloat();
                }

                QString spvname = path + "/" + QString(namebuff);

                //qDebug() << "[Where I'm I?] In internalProcessFile - about to call processSPV with .sp2 file | filecount = " << filecount << " | matrix = " << matrix;
                if (processSPV(spvname, matrix)) isAnyRead = true;
            }
            filecount++;
        }
        while (strcmp(buffer, "END"));

        m_project.fileState().sp2Lock = false;
        if (!isAnyRead) return false; // each file has had its own message

        //work out proper scale - from FIRST Spv (maybe this one, maybe not)
        m_project.geometry().mmPerUnit = (static_cast<float>(m_project.spvs()[0]->iDim) / static_cast<float>(SCALE)) / static_cast<float>(m_project.spvs()[0]->PixPerMM);

        return true;
    }
}

/**
 * @brief SPVReader::processSPV
 * @param filename
 * @param index
 * @param PassedMatrix
 * @return false if the file could not be opened or is damaged (the user has been told)
 */
bool SPVReader::processSPV(QString filename, float *passedMatrix = nullptr)
{
    //qDebug() << "[Where I'm I?] In processSPV | filename = " << filename << "; index = " << index << "; passedMatrix = " << PassedMatrix;

    int version = 1;
    double p1;
    FILE *file;
    int errnum = 0;

#ifdef Q_OS_WIN
    errno_t fopenErr = fopen_s(&file, filename.toLocal8Bit().constData(), "rb");
    if (fopenErr != 0 || file == nullptr)
    {
        fileReadFailed(filename, false, errnum);
        return false;
    }
#else
    file = fopen(filename.toLocal8Bit().constData(), "rb");
    if (file == nullptr)
    {
        fileReadFailed(filename, false, errnum);
        return false;
    }
#endif

    // Check the whole file before any of it is loaded, so a damaged one cannot
    // crash SPIERSview, open with parts missing or disturb what is already open
    bool canOpenPart = false;
    const QString problem = spvFileProblem(filename, &canOpenPart);
    m_isOpeningPart = canOpenPart;
    if (!problem.isEmpty() && !isOpeningPartAccepted(filename, problem, canOpenPart))
    {
        fclose(file);
        return false;
    }

    //read all the parameters in
    fread(&p1, 8, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p1), 8);

    // v1 SPV files lacked a versioning system...
    // ... so work around is for first param to be negative in v2 and up. For v2
    // and up, next param is int version followed by real p1.
    // Note 1: version numbers >= 1000 are reserved for SPIERSedit generated files
    // that have not yet been resaved by SPIERSview
    // Note 2: v5 was first QT one; v4 was last one from VB; v3 is last Mac one;
    // v6 includes grid/flag support. (this note is out fo date)
    if (p1 < 0)
    {
        fread(&version, sizeof(int), 1, file);
        StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&version), 4);
        fread(&p1, 8, 1, file);
        StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p1), 8);
    }
    //qDebug() << "[Version] " << version;
    fclose(file);

    // We have two main types of SPV file, <= v5 uses the older style, while
    // >= v6 uses the newer style. Here we use the worked out version to select
    // which function to call.
    if (version > 5 && version < 1000)
    {
        //qDebug() << "[Version] Reading >= v6 SPV file";
        version6Plus(filename);
        return true;
    }
    else
    {
        //qDebug() << "[Version] Reading <= v5 SPV file";
        version5Below(filename, passedMatrix);
        return true;
    }
}

/**
 * @brief SPVReader::version6Plus
 * This function reads and processes all <= v5 SPV files.
 * @param Filename
 */
void SPVReader::version5Below(QString filename, float *passedMatrix = nullptr)
{
    double p1;
    double p2;
    double p3;
    double p4;
    int n;
    int version = 1;
    int dummyint;
    int fwidth; //these need to be 32 bit ints
    int fheight; //these need to be 32 bit ints
    int filesused; //these need to be 32 bit ints
    int items; //these need to be 32 bit ints
    int bsize; //these need to be 32 bit ints
    unsigned char *tarray;
    unsigned char *fullarray; //this is legacy
    uLongf size;
    double temp;
    char dummy[4096];
    int slen;
    FILE *file;
    short OutKeys[201]; // these must be 16 bit ints
    short OutResamples[201]; // these must be 16 bit ints
    short OutColours[201 * 3]; // these must be 16 bit ints
    int BaseIndex;
    int firstgroup;
    int errnum = 0;

#ifdef Q_OS_WIN
    errno_t fopenErr2 = fopen_s(&file, filename.toLocal8Bit().constData(), "rb");
    if (fopenErr2 != 0 || file == nullptr)
    {
        fileReadFailed(filename, false, errnum);
        return;
    }
#else
    file = fopen(filename.toLocal8Bit().constData(), "rb");
    if (file == nullptr)
    {
        fileReadFailed(filename, false, errnum);
        return;
    }
#endif

    // Read all the parameters in
    fread(&p1, 8, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p1), 8);

    // v1 SPV files lacked a versioning system...
    // ... so work around is for first param to be negative in v2 and up. For v2
    // and up, next param is int version followed by real p1.
    // Note 1: version numbers >= 1000 are reserved for SPIERSedit generated files
    // that have not yet been resaved by SPIERSview
    // Note 2: v5 was first QT one; v4 was last one from VB; v3 is last Mac one;
    // v6 includes grid/flag support. (this note is out fo date)
    if (p1 < 0)
    {
        fread(&version, sizeof(int), 1, file);
        StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&version), 4);
        fread(&p1, 8, 1, file);
        StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p1), 8);
    }

    if (replaceIndex >= 0)
    {
        // Can't replace with a pre-v6 spv return -3 error code
        replaceIndex = -3;
        return;
    }

    fread(&p2, 8, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p2), 8);
    fread(&p3, 8, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p3), 8);
    fread(&p4, 8, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&p4), 8);
    fread(&fwidth, 4, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&fwidth), 4);
    fread(&fheight, 4, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&fheight), 4);
    fread(&filesused, 4, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&filesused), 4);
    fread(&items, 4, 1, file);
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&items), 4);

    SPV *thisspv = new SPV(m_project.spvs().count(), version, fwidth, fheight, filesused);
    m_project.spvs().append(thisspv);
    thisspv->filename = filename;

    // Get filename without path
    QString fn = filename;
    fn = fn.mid(qMax(fn.lastIndexOf("\\"), fn.lastIndexOf("/")) + 1);
    thisspv->filenamenopath = fn;

    // Store these in the SPV object
    thisspv->PixPerMM = p1;
    thisspv->SlicePerMM = p2;
    thisspv->SkewDown = -p3 * p1;
    thisspv->SkewLeft = -p4 * p1;

    m_project.geometry().mmPerUnit = (static_cast<float>(fwidth) / static_cast<float>(SCALE)) / static_cast<float>(thisspv->PixPerMM);

    // Create and append all the SVObjects
    for (int i = 0; i < items; i++)
    {
        SVObject *newobj = new SVObject(m_project, m_project.objects().count());
        newobj->spv = thisspv; //pointer in object to SPV
        thisspv->ComponentObjects.append(newobj); //pointer in SPV to object
        m_project.objects().append(newobj); //put it in my general list
        newobj->Index = m_project.objects().count() - 1;
    }

    // Keys array - currently there are 201
    fread(OutKeys, sizeof(OutKeys), 1, file);
    for (n = 0; n < 201; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&OutKeys[n]), 2);
    fread(OutColours, sizeof(OutColours), 1, file);
    for (n = 0; n < 201 * 3; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&OutColours[n]), 2);
    fread(OutResamples, sizeof(OutResamples), 1, file);
    for (n = 0; n < 201; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&OutResamples[n]), 2);

    // Put these in the new structures
    for (int i = 0; i < items; i++)
    {
        thisspv->ComponentObjects[i]->Key = static_cast<QChar>(OutKeys[i]);
        thisspv->ComponentObjects[i]->Colour[0] = static_cast<uchar>(OutColours[i]);
        thisspv->ComponentObjects[i]->Colour[1] = static_cast<uchar>(OutColours[i + 201]);
        thisspv->ComponentObjects[i]->Colour[2] = static_cast<uchar>(OutColours[i + 201 * 2]);
        thisspv->ComponentObjects[i]->Resample = static_cast<int>(OutResamples[i]);
        if (passedMatrix)
            for (int j = 0; j < 16; j++)
            {
                thisspv->ComponentObjects[i]->matrix[j] = passedMatrix[j];
            }
        StaticFunctions::transposeMatrix(thisspv->ComponentObjects[i]->matrix);

        for (int j = 0; j < 16; j++)
            thisspv->ComponentObjects[i]->defaultmatrix[j] = thisspv->ComponentObjects[i]->matrix[j];

        thisspv->ComponentObjects[i]->gotdefaultmatrix = true;
    }
    if (objectsMade) objectsMade(thisspv);

    // Handle stretch array (v2+ only)
    double *stretches = reinterpret_cast<double *>(malloc((static_cast<unsigned long long>(filesused) + 1) * sizeof(double)));
    thisspv->stretches = stretches;
    if (version > 1)
    {
        //Read stretches array
        fread(stretches, static_cast<unsigned long long>(filesused) * sizeof(double), 1, file);
        for (n = 0; n < filesused; n++)
            StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&stretches[n]), sizeof(double));
        temp = stretches[n];
    }
    else // V1.0 - must construct a stretcharray with no changes
    {
        temp = 0; //construct a no-stretch array
        for (n = 0; n < filesused; n++) stretches[n] = temp++;
    }

    // Extra stretches item
    stretches[filesused] = stretches[filesused - 1] + 1;

    // v3 and up: model mirrored in y to correct for BMP inversion.
    if (version > 2) thisspv->MirrorFlag = true;
    else thisspv->MirrorFlag = false;

    if (version < 5) // old file, need old style large array
    {
        //alloc the main array
        if ((fullarray = reinterpret_cast<unsigned char *>(calloc(static_cast<size_t>(filesused), static_cast<size_t>(fwidth) * static_cast<size_t>(fheight)))) == nullptr)
        {
            QMessageBox::warning(static_cast<QWidget *>(mainWindow), "Memory Error", "Fatal Error - could not obtain enough memory to reconstruct volume.\nTry exporting from a newer version of SPIERSview");
            QCoreApplication::quit();
        }

        //ensure top and bottom are blank
        for (int i = 0; i < fwidth * fheight; i++)
            fullarray[i] = 0;

        unsigned char *endfullarray = fullarray + (fwidth * fheight) * (filesused - 1);

        for (int i = 0; i < fwidth * fheight; i++)
            endfullarray[i] = 0;
    }
    else fullarray = nullptr; //no fullarrray

    // Previously made blank slices here - now we just have a blank flag in the compressedslices object
    for (int m = 0; m < items; m++) //for each item in the file
    {
        QString status;
        status = QString::asprintf("Processing object %d of %d", m + 1, items);
        mainWindow->ui->OutputLabelOverall->setText(status);
        mainWindow->ui->ProgBarOverall->setValue((m * 100) / items);

        mainWindow->setSpecificLabel("Preprocessing Data");
        qApp->processEvents();

        SVObject *thisobj = thisspv->ComponentObjects[m];

        if (version < 4) thisobj->buggedData = true;
        if (version > 4)
        {
            //Chunked compression - build into fullarray
            int pieces;

            //read the number of pieces of the file - ought to be same as file count, but no chances!
            if (fread(&pieces, 4, 1, file) == 1)
                StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&pieces), 4);
            else
                pieces = filesused - 2; // the file is cut short: blank slices from here

            CompressedSlice *blankslice = new CompressedSlice(thisobj, true);
            (thisobj->compressedslices).append(blankslice);
            int SlicePointer = 1;

            for (int p = 0; p < pieces; p++)
            {
                mainWindow->setSpecificProgress((p * 100) / pieces);
                if (p % 10 == 0) qApp->processEvents();
                if (p >= filesused - 2 && feof(file)) break; // the file is cut short: every slice has its blank

                if (p % (filesused - 2) == 0) SlicePointer = 1; // reached a restart from merge

                //read the size
                if (fread(&bsize, 4, 1, file) == 1)
                    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&bsize), 4);
                else
                    bsize = -1;

                CompressedSlice *s = new CompressedSlice(thisobj, false);

                if (bsize == -1) //No data - flag as empty
                    s->empty = true;
                else
                {
                    tarray = reinterpret_cast<unsigned char *>(malloc(static_cast<size_t>(bsize)));
                    bool isWhole = tarray != nullptr && fread(tarray, static_cast<size_t>(bsize), 1, file) == 1;
                    s->datasize = bsize;
                    s->data = tarray;

                    if (version >= 1000) //read the grid
                        isWhole = isWhole && fread(s->grid, static_cast<size_t>(thisspv->GridSize), 1, file) == 1;
                    //if no grid all grid squares are on
                    else for (int i = 0; i < thisspv->GridSize; i++) s->grid[i] = static_cast<uchar>(255);

                    if (!isWhole) // the file is cut short here
                    {
                        fseek(file, 0, SEEK_END);
                        delete s;
                        s = new CompressedSlice(thisobj, true);
                    }
                }

                if (p < (filesused - 2)) //no merge complications
                {

                    (thisobj->compressedslices).append(s);
                }
                else
                {
                    thisobj->compressedslices[SlicePointer]->merge(s);
                    delete s;
                }
                SlicePointer++;
            }

            blankslice = new CompressedSlice(thisobj, true);
            (thisobj->compressedslices).append(blankslice);
        }
        else
        {
            //old style - one chunk
            //get the compressed file size

            if (fread(&bsize, 4, 1, file) == 1)
                StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&bsize), 4);
            else
                bsize = 1;

            //alloc and read in
            tarray = reinterpret_cast<unsigned char *>(calloc(static_cast<size_t>(bsize), 1));
            const int bytesRead = tarray ? static_cast<int>(fread(tarray, 1, static_cast<size_t>(bsize), file)) : 0;
            if (bytesRead < bsize)
            {
                // The file is cut short: keep the slices that are there, and none of the last object's.
                // At least one byte, as a size of 0 could not be saved and opened again
                bsize = qMax(bytesRead, 1);
                if (!tarray) tarray = reinterpret_cast<unsigned char *>(calloc(1, 1));
                memset(fullarray, 0, static_cast<size_t>(filesused) * static_cast<size_t>(fwidth) * static_cast<size_t>(fheight));
            }

            //uncompress it
            size = static_cast<unsigned long>(filesused * fwidth * fheight);
            uncompress(fullarray, &size, tarray, static_cast<unsigned long>(bsize));
            thisobj->AllSlicesCompressed = tarray;
            thisobj->AllSlicesSize = bsize;
            thisspv->fullarray = fullarray;
        }

        int TrigCount;
        double *TrigArray = nullptr;
        if (version > 3) //contains spline info
        {
            if (fread(&TrigCount, 4, 1, file) == 1)
                StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&TrigCount), 4);
            else
                TrigCount = 0;
            if (TrigCount > 0)
            {
                TrigArray = reinterpret_cast<double *>(malloc(6 * static_cast<unsigned long long>(TrigCount) * sizeof(double)));
                if (TrigArray) fread(TrigArray, 6 * static_cast<unsigned long long>(TrigCount) * sizeof(double), 1, file);

                //Now worry about endianism - note loop is skipped on Win32 for speed
                //#ifdef _BIG_ENDIAN
                //for (ii=0; ii<TrigCount*6; ii++)
                //StaticFunctions::invertEndian((unsigned char *)(&(TrigArray[TrigCount])),sizeof(double));
                //#endif
            }


        }
        else TrigCount = 0;

        //Make isosurface
        MarchingCubes surfacer(m_project, thisobj); //create surfacer object
        surfacer.surfaceObject();

        //Next job - do isosurface stretching and convert into VTK format
        thisobj->MakePolyData();
        thisobj->ForceUpdates(-1, -1);
        mainWindow->UpdateGL();
        fixKeyCodeData();
        mainWindow->RefreshObjects();
        if (TrigCount > 0) free(TrigArray);
    }

    // Reset in the object
    if (fullarray) free(fullarray);
    thisspv->fullarray = nullptr;

    // Now ready to read panel arrays
    int ttrig = 0;
    for (int i = 0; i < m_project.objects().count(); i++) ttrig += m_project.objects()[i]->Triangles;
    QString status;
    status = QString::asprintf("Completed");
    mainWindow->ui->OutputLabelOverall->setText(status);
    mainWindow->ui->ProgBarOverall->setValue(100);
    qApp->processEvents();

    // Now back at end with all data stored for later writing.
    // Attempt to read arrays - expect errors - these will indicate that they weren't there!

    // Set a default ListCount to flag failure
    int ListCount = -1;

    if (fread(&dummyint, sizeof(int), 1, file) != 1) goto out;
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&dummyint), sizeof(int));

    if (dummyint != 10000) goto out; //10000 is code for listcount stuff follows...

    if (fread(&ListCount, sizeof(ListCount), 1, file) != 1) goto out;
    StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&ListCount), sizeof(ListCount));


    // If Listcount > count of objects in the SPV create new blank group objects
    // Convert so reads these into the objects in SPV (thisspv->Objects[i] etc.)
    firstgroup = thisspv->ComponentObjects.count();
    if (ListCount >= (thisspv->ComponentObjects.count()))
    {
        //Extra objects (must be groups)
        for (int i = thisspv->ComponentObjects.count(); i < ListCount; i++)
        {
            SVObject *group = new SVObject(m_project, m_project.objects().count());
            group->IsGroup = true;
            m_project.objects().append(group);
            thisspv->ComponentObjects.append(group);
        }

    }

    int ObjNumbers[201];
    bool IsGroup[201];
    int InGroup[201];
    bool ShowGroups[201];
    unsigned char ListKeys[201];

    //For now just read these as fixed size arrays. Need an alternative to read arbitrary numbers of them in
    if (fread(&(ObjNumbers[0]), sizeof(int)*static_cast<unsigned long long>(ListCount), 1, file) != 1) goto out;
    for (n = 0; n < ListCount; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&ObjNumbers[n]), sizeof(int));
    if (fread(&(InGroup[0]), sizeof(int)*static_cast<unsigned long long>(ListCount), 1, file) != 1) goto out;
    for (n = 0; n < ListCount; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&InGroup[n]), sizeof(int));
    if (fread(&(IsGroup[0]), sizeof(bool)*static_cast<unsigned long long>(ListCount), 1, file) != 1) goto out;
    for (n = 0; n < ListCount; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&IsGroup[n]), sizeof(bool));
    if (fread(&(ShowGroups[0]), sizeof(bool)*static_cast<unsigned long long>(ListCount), 1, file) != 1) goto out;
    for (n = 0; n < ListCount; n++) StaticFunctions::invertEndian(reinterpret_cast<unsigned char *>(&ShowGroups[n]), sizeof(bool));
    if (fread(&(ListKeys[0]), static_cast<size_t>(ListCount), 1, file) != 1) goto out;

    // OK, old style had funny order - groups may not be at end - I think it's actually display order
    // ObjNumbers gives the read-in number for these objects... for non-groups anyway

    BaseIndex = thisspv->ComponentObjects[0]->Index; //first item - might not be 0 if this is not first spv
    for (int i = 0; i < ListCount; i++)
    {
        // Loop round all of these old nasty things
        // is it a group? If so fix up it's ObjNumber, currently 0
        if (IsGroup[i]) ObjNumbers[i] = BaseIndex + firstgroup++;
        else ObjNumbers[i] += BaseIndex;
    }

    for (int i = 0; i < ListCount; i++)
    {
        // OK, this time round can assign all the ingroups etc properly
        int realindex = ObjNumbers[i] - BaseIndex;
        if ((InGroup[i]) == -1)
            thisspv->ComponentObjects[realindex]->InGroup = -1;
        else
            thisspv->ComponentObjects[realindex]->InGroup = ObjNumbers[InGroup[i]];

        thisspv->ComponentObjects[realindex]->Key = static_cast<QChar>(ListKeys[i]);
    }

    // Now read strings
    for (n = 0; n < ListCount; n++)
    {
        if (fread(&slen, sizeof(int), 1, file) != 1) goto out;
        //read this many characters
        if (fread(dummy, static_cast<size_t>(slen), 1, file) != 1) goto out;
        dummy[slen] = '\0'; //terminate it
        QString readinname = dummy;

        //strip the key off the front if there
        if (readinname.mid(1, 3) == " - ")
            readinname = readinname.mid(4);

        thisspv->ComponentObjects[ObjNumbers[n] - BaseIndex]->Name = readinname;
    }

    // Finally, there may be some re-ordering to do. Write positions in.
    for (int i = 0; i < ListCount; i++)
    {
        thisspv->ComponentObjects[ObjNumbers[i] - BaseIndex]->Position = i + BaseIndex;
    }

out:
    fixKeyCodeData();
    mainWindow->RefreshObjects();
    fclose(file);
}

/**
 * @brief SPVReader::readSlice
 * Reads the grid and data of one slice of a v6+ file.
 * @param in
 * @param object
 * @return the slice, or nullptr if the file ends before the end of it
 */
CompressedSlice *SPVReader::readSlice(QDataStream &in, SVObject *object)
{
    const int gridSize = object->spv->GridSize;
    CompressedSlice *slice = new CompressedSlice(object, false);
    bool isWhole = in.readRawData(reinterpret_cast<char *>(slice->grid), gridSize) == gridSize;

    int size = 0;
    in >> size;
    isWhole = isWhole && in.status() == QDataStream::Ok && size > 0 && size <= in.device()->bytesAvailable();
    if (isWhole)
    {
        slice->data = static_cast<unsigned char *>(malloc(static_cast<size_t>(size)));
        slice->datasize = size;
        isWhole = slice->data && in.readRawData(reinterpret_cast<char *>(slice->data), size) == size;
    }
    if (isWhole) return slice;

    // Go to the end, so that nothing after this reads the rest of the slice as something else
    delete slice;
    in.device()->seek(in.device()->size());
    in.setStatus(QDataStream::ReadPastEnd);
    return nullptr;
}

/**
 * @brief SPVReader::version6Plus
 * This function reads and processes all v6+ SPV files. Once read this function calls
 * update on the GlWidget to show the model.
 * @param Filename
 */
void SPVReader::version6Plus(QString filename)
{
    // qDebug() << "[Where I'm I?] In version6Plus | filename = " << Filename;

    int BaseIndex;
    double dummy;
    int version;
    int objectcount;
    double PixPerMM, SlicePerMM, SkewDown, SkewLeft;
    int iDim, jDim, kDim;
    QString filenamenopath;

    //Read in new version of SPV out
    QFile InputFile(filename);
    if (InputFile.open(QIODevice::ReadOnly) == false)
    {
        // qDebug() << "[Where I'm I?] In version6Plus | File Error = Fatal - Can't open SPV file for reading";
        QMessageBox::warning(mainWindow, "File Error", "Fatal - Can't open SPV file for reading");
        QCoreApplication::quit();
    }

    BaseIndex = -1;
    for (int i = 0; i < m_project.objects().count(); i++) //non 0 for imports
        if (m_project.objects()[i]->Index > BaseIndex) BaseIndex = m_project.objects()[i]->Index;

    // qDebug() << "[Where I'm I?] In version6Plus | BaseIndex = " << BaseIndex;

    BaseIndex++; //will now be first free index number
    const int firstNewObject = m_project.objects().count();
    const int firstNewPiece = static_cast<int>(m_project.spvs().count());

    QDataStream in(&InputFile);
    in.setByteOrder(QDataStream::LittleEndian);
    in.setVersion(QDataStream::Qt_4_4);

    in >> dummy; //will be -1
    in >> version;

    // qDebug() << "[Where I'm I?] In version6Plus | Version = " << version;

    int spvcount = 1;
    int totalobjcount;
    if (version > 6) //single SPV version
    {
        in >> spvcount;
        if (spvcount > 1 && replaceIndex >= 0)
        {
            replaceIndex = -2;    //error - can't replace one piece with a multipiece!
            return;
        }
        in >> totalobjcount;
        bool t;
        in >> t;
        mainWindow->ui->actionSave_Memory->setChecked(t);
    }

    // qDebug() << "[Where I'm I?] In version6Plus | Reading file... | spvcount = " << spvcount;

    mainWindow->setSpecificLabel("Reading file...");
    mainWindow->setSpecificProgress(0);
    qApp->processEvents();

    // For loop - for each
    for (int spv_i = 0; spv_i < spvcount; spv_i++) //for each spv
    {
        if (version > 6)
            in >> filenamenopath; //NEW

        in >> objectcount;

        if (version == 6)
            totalobjcount = objectcount;

        in >> PixPerMM;
        in >> SlicePerMM;
        in >> SkewDown;
        in >> SkewLeft;
        in >> iDim;
        in >> jDim;
        in >> kDim;

        //Now make the SPV
        SPV *thisspv = new SPV(m_project.spvs().count(), version, iDim, jDim, kDim);
        m_project.spvs().append(thisspv);
        thisspv->filename = filename;
        thisspv->filenamenopath = filenamenopath;

        //work out proper scale - from FIRST Spv (maybe this one, maybe not)

        //store these in the SPV object
        thisspv->PixPerMM = PixPerMM;
        thisspv->SlicePerMM = SlicePerMM;
        thisspv->SkewDown = -SkewDown * PixPerMM;
        thisspv->SkewLeft = -SkewLeft * PixPerMM;
        m_project.geometry().mmPerUnit = ((static_cast<float>(m_project.spvs()[0]->iDim) / static_cast<float>(SCALE)) / static_cast<float>(m_project.spvs()[0]->PixPerMM));

        // Create and append all the SVObjects
        for (int i = 0; i < objectcount; i++)
        {
            SVObject *newobj = new SVObject(m_project, m_project.objects().count());
            newobj->spv = thisspv; //pointer in object to SPV
            thisspv->ComponentObjects.append(newobj); //pointer in SPV to object
            m_project.objects().append(newobj); //put it in my general list
            newobj->Index = m_project.objects().count() - 1;
        }

        // Mirrow flag
        in >> thisspv->MirrorFlag;
        // qDebug() << "Just mirror " << thisspv->MirrorFlag;

        float Mat[16];
        if (version == 6) //matrix now
        {
            for (int i = 0; i < 16; i++) in >> Mat[i];
            for (int i = 0; i < objectcount; i++)
            {
                for (int j = 0; j < 16; j++)
                    thisspv->ComponentObjects[i]->matrix[j] = Mat[j];

                // Transpose this matrix
                StaticFunctions::transposeMatrix(thisspv->ComponentObjects[i]->matrix);

                for (int j = 0; j < 16; j++)
                    thisspv->ComponentObjects[i]->defaultmatrix[j] = thisspv->ComponentObjects[i]->matrix[j];

                thisspv->ComponentObjects[i]->gotdefaultmatrix = true;
            }
        }

        thisspv->stretches = static_cast<double *>(malloc((static_cast<unsigned long long>(kDim) + 1) * sizeof(double)));
        for (int i = 0; i < thisspv->kDim + 1; i++)
            in >> thisspv->stretches[i];

        //Now the component object details
        for (int i = 0; i < objectcount; i++)
        {
            SVObject *o = thisspv->ComponentObjects[i];
            in >> o->Name;
            in >> o->Key;
            in >> o->Colour[0];
            in >> o->Colour[1];
            in >> o->Colour[2];
            in >> o->Transparency;
            in >> o->IsGroup;
            in >> o->InGroup; //this may cause trouble...
            if (o->InGroup >= 0) o->InGroup += BaseIndex; //offset for import
            in >> o->Position;
            o->Position += BaseIndex;
            in >> o->Visible;
            in >> o->Resample;
            in >> o->IslandRemoval;
            in >> o->Smoothing;
            in >> o->ResampleType;

            //And a loveley bodge - if this is negative it means data is old (pre v4).
            //Merged in here to avoid a new file version
            if (o->ResampleType < 0)
            {
                o->ResampleType = 10000 + o->ResampleType;
                o->buggedData = true;
            }

            if (version >= 7) for (int i = 0; i < 16; i++) in >> o->matrix[i];

            StaticFunctions::transposeMatrix(o->matrix);

            for (int j = 0; j < 16; j++)
                thisspv->ComponentObjects[i]->defaultmatrix[j] = thisspv->ComponentObjects[i]->matrix[j];

            thisspv->ComponentObjects[i]->gotdefaultmatrix = true;

            if (version >= 7)
            {
                in >> o->Index;
                o->Index += BaseIndex;
            }

            if (version >= 7)
            {
                in >> o->scale;
            }
        }

        if (replaceIndex >= 0) //we are replacing something
        {
            for (int i = 0; i < objectcount; i++)
            {
                SVObject *o = thisspv->ComponentObjects[i];
                //Find matching part in old SPV
                int match = -1;
                for (int j = 0; j < m_project.spvs()[replaceIndex]->ComponentObjects.count(); j++)
                {
                    if (m_project.spvs()[replaceIndex]->ComponentObjects[j]->Name == o->Name) match = j;
                }
                if (match >= 0)
                {
                    //put it into the correct group
                    o->InGroup = m_project.spvs()[replaceIndex]->ComponentObjects[match]->InGroup;
                    o->Transparency = m_project.spvs()[replaceIndex]->ComponentObjects[match]->Transparency;
                    o->Position = m_project.spvs()[replaceIndex]->ComponentObjects[match]->Position;
                    o->Visible = m_project.spvs()[replaceIndex]->ComponentObjects[match]->Visible;
                    o->Resample = m_project.spvs()[replaceIndex]->ComponentObjects[match]->Resample;
                    o->Smoothing = m_project.spvs()[replaceIndex]->ComponentObjects[match]->Smoothing;
                    o->IslandRemoval = m_project.spvs()[replaceIndex]->ComponentObjects[match]->IslandRemoval;

                    for (int j = 0; j < 16; j++) o->matrix[j] = m_project.spvs()[replaceIndex]->ComponentObjects[match]->matrix[j];
                }
                else //take matrix from first object and cross fingers
                {
                    for (int j = 0; j < 16; j++) o->matrix[j] = m_project.spvs()[replaceIndex]->ComponentObjects[0]->matrix[j];
                }
            }
        }

        //Now the data
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < objectcount; i++)
        {
            SVObject *o = thisspv->ComponentObjects[i];

            mainWindow->setSpecificLabel("Preprocessing Data");
            qApp->processEvents();
            if (!(o->IsGroup))
            {

                int pieces;

                in >> pieces; //this is the number of pieces thing - always kdim -2 on a writeback
                if (in.status() != QDataStream::Ok) pieces = thisspv->kDim - 2; // the file is cut short: blank slices from here
                //but for a merged object it could be more on first read from edit-generated SPV

                if (pieces == -3) //Code for 'single compressed thing
                {
                    in >> o->AllSlicesSize;
                    // In a file cut short keep what is there: at least one byte, as a size of 0 could not be saved and opened again
                    o->AllSlicesSize = static_cast<int>(qMax<qint64>(1, qMin<qint64>(o->AllSlicesSize, InputFile.bytesAvailable())));
                    o->AllSlicesCompressed = static_cast<unsigned char *>(calloc(static_cast<size_t>(o->AllSlicesSize), 1));
                    InputFile.read(reinterpret_cast<char *>(o->AllSlicesCompressed), o->AllSlicesSize);
                }
                else
                {
                    CompressedSlice *BlankSlice = new CompressedSlice(o, true);
                    (o->compressedslices).append(BlankSlice);
                    int ThisSlice = 1;
                    //qDebug() << "pieces" << pieces;
                    for (int j = 0; j < pieces; j++)
                    {

                        mainWindow->setSpecificProgress((j * 100) / pieces);
                        if (j % 10 == 0) qApp->processEvents();
                        if (j >= thisspv->kDim - 2 && in.status() != QDataStream::Ok) break; // the file is cut short: every slice has its blank

                        if (j % (thisspv->kDim - 2) == 0) ThisSlice = 1; // reached a restart from merge

                        int EmptyFlag;
                        in >> EmptyFlag;

                        CompressedSlice *newslice = nullptr;
                        if (in.status() == QDataStream::Ok && EmptyFlag != -1) newslice = readSlice(in, o);
                        if (!newslice) //empty, or the file is cut short here
                        {
                            if (j < (thisspv->kDim - 2)) //no merge complications
                            {
                                CompressedSlice *blankslice = new CompressedSlice(o, true);
                                o->compressedslices.append(blankslice);
                            }
                            //do nothing if it's a merge job
                            ThisSlice++;

                        }
                        else //not empty
                        {
                            if (j < (thisspv->kDim - 2)) //no merge complications
                            {
                                (o->compressedslices).append(newslice);
                                //qDebug() << "h1";
                            }
                            else
                            {
                                o->compressedslices[ThisSlice]->merge(newslice);
                                delete newslice;
                                //qDebug() << "h2";
                            }
                            ThisSlice++;
                            //qDebug() << "2." << t.elapsed();
                        }
                    }

                    BlankSlice = new CompressedSlice(o, true);
                    (o->compressedslices).append(BlankSlice);
                }
                bool withpd;
                in >> withpd;
                if (withpd && o->ReadPD(&InputFile)) // a stored surface that is cut short is made again from the slices
                {
                    m_project.fileState().containsPresurfaced = true;
                    o->Dirty = true;
                    o->SurfaceMe = false;

                }
                else
                {
                    m_project.fileState().containsNonPresurfaced = true;
                    o->SurfaceMe = true;

                }
            }
            //qDebug() << "3." << t.elapsed();
        }
    }

    //qDebug() << "[Where I'm I?] In version6Plus | Now the orphan objects - which can only be groups";

    // Now the orphan objects - which can only be groups
    if (version >= 8)
    {
        int newobs;
        in >> newobs;
        for (int i = 0; i < newobs; i++)
        {
            SVObject *o = new SVObject(m_project, 0);
            in >> o->Name;
            in >> o->Key;
            in >> o->IsGroup;
            in >> o->InGroup;
            in >> o->Position;
            in >> o->Visible;
            in >> o->Index;
            if (in.status() != QDataStream::Ok) // the file is cut short here
            {
                delete o;
                break;
            }

            // Offset for import, as for the objects above
            o->Index += BaseIndex;
            o->Position += BaseIndex;
            if (o->InGroup >= 0) o->InGroup += BaseIndex;
            m_project.objects().append(o);
        }
    }

    // Groups come after the slices, so a file that is cut short has lost some. Free the objects that were in
    // them, and number the others without gaps, as they would be in a whole file
    if (m_isOpeningPart)
    {
        QList<int> oldNumbers;
        for (int i = firstNewObject; i < m_project.objects().count(); i++) oldNumbers.append(m_project.objects()[i]->Index);
        for (int i = firstNewObject; i < m_project.objects().count(); i++)
        {
            SVObject *o = m_project.objects()[i];
            o->Index = BaseIndex + i - firstNewObject;
            if (o->InGroup < BaseIndex) continue; // in no group, or (a replacement) in one that was already open
            const int place = oldNumbers.indexOf(o->InGroup);
            o->InGroup = place == -1 ? -1 : BaseIndex + place;
        }
    }

    if (!(in.atEnd()))
    {
        //qDebug() << "[Where I'm I?] In version6Plus | checking for InfoLists";

        QString check;
        in >> check;
        if (check == "InfoLists")
        {
            in >> m_project.information().comments;
            in >> m_project.information().references;
            in >> m_project.information().authors;
            in >> m_project.information().specimens;
            in >> m_project.information().provenances;
            in >> m_project.information().classificationNames;
            in >> m_project.information().classificationRanks;
            in >> m_project.information().titles;
        }
    }

    //Now scale stuff and a few interface things
    if (!(in.atEnd()))
    {
        // qDebug() << "[Where I'm I?] In version6Plus | checking for scaleball data";

        in >> m_project.viewSettings().scaleBallColour[0];
        in >> m_project.viewSettings().scaleBallColour[1];
        in >> m_project.viewSettings().scaleBallColour[2];
        in >> m_project.viewSettings().scaleBallScale; //resize applied to ball - for scale calc
        for (int i = 0; i < 16; i++) in >> m_project.viewSettings().scaleMatrix[i];

        bool tempbool;
        in >> tempbool;
        mainWindow->ui->actionQuadric_Fidelity_Reduction->setChecked(tempbool);
        in >> tempbool;
        mainWindow->ui->actionShow_Ball_2->setChecked(tempbool);
    }


    if (!(in.atEnd()))
    {
        in >> m_project.viewSettings().colorBackgroundRed;
        in >> m_project.viewSettings().colorBackgroundGreen;
        in >> m_project.viewSettings().colorBackgroundBlue;
    }

    if (!(in.atEnd()))
    {
        in >> m_project.viewSettings().colorGridRed;
        in >> m_project.viewSettings().colorGridGreen;
        in >> m_project.viewSettings().colorGridBlue;
        in >> m_project.viewSettings().colorGridMinorRed;
        in >> m_project.viewSettings().colorGridMinorGreen;
        in >> m_project.viewSettings().colorGridMinorBlue;

        if (version >= 11)
        {
            int dummy;
            in >> dummy; //was font size
            in >> m_project.viewSettings().showMinorGridLines;
            mainWindow->ui->actionShow_Minor_Scale_Lines->setChecked(m_project.viewSettings().showMinorGridLines);
            in >> m_project.viewSettings().showMinorGridValues;
            mainWindow->ui->actionShow_Minor_Values->setChecked(m_project.viewSettings().showMinorGridValues);
            in >> m_project.viewSettings().showScaleGrid;
            mainWindow->ui->actionShow_Scale_Grid->setChecked(m_project.viewSettings().showScaleGrid);
        }
    }

    if (!(in.atEnd()))
        for (int i = firstNewPiece; i < m_project.spvs().count(); i++) // the pieces in this file, not those already open
        {
            SPV *s = m_project.spvs()[i];
            for (int i = 0; i < s->ComponentObjects.count(); i++)
            {
                SVObject *o = s->ComponentObjects[i];
                in >> o->Shininess;
                in >> o->Transparency; //these might now be <0
                in >> o->IslandRemoval; //these might now be <0
                in >> o->Smoothing; //these might now be <0
            }
        }

    if (!(in.atEnd())) //lighting block
    {
        in >> m_project.viewSettings().mainLightXYAngle;
        in >> m_project.viewSettings().mainLightZPos;
        in >> m_project.viewSettings().mainLightPower;
        in >> m_project.viewSettings().mainLightColour;
        in >> m_project.viewSettings().secondaryLightActive;
        in >> m_project.viewSettings().headlightActive;
        in >> m_project.viewSettings().secondaryLightXYAngle;
        in >> m_project.viewSettings().secondaryLightZPos;
        in >> m_project.viewSettings().secondaryLightPower;
        in >> m_project.viewSettings().secondaryLightColour;
        in >> m_project.viewSettings().headlightPower;
        in >> m_project.viewSettings().headlightColour;
        in >> m_project.viewSettings().mainLightShadows;
        in >> m_project.viewSettings().secondaryLightShadows;
        in >> m_project.viewSettings().headlightShadows;
    }
    //qDebug() << "[Where I'm I?] In version6Plus calling fixKeyCodeData();";
    fixKeyCodeData();

    //qDebug() << "[Where I'm I?] In version6Plus calling RefreshObjects();";
    mainWindow->RefreshObjects();

    //qDebug() << "[Where I'm I?] In version6Plus calling RefreshInfo()";
    mainWindow->RefreshUIFromData();

    int items = 0;
    for (int z = firstNewObject; z < m_project.objects().count(); z++) // not BaseIndex: ungrouping leaves gaps in the numbers
        if (!(m_project.objects()[z]->IsGroup))
            items++;

    int icount = 1;

    //Now do all the processing
    //qDebug() << "[Where I'm I?] In version6Plus starting processing...";
    for (int i = firstNewObject; i < m_project.objects().count(); i++)
    {
        if (!(m_project.objects()[i]->IsGroup))
        {
            QString status;
            QTextStream ts(&status);

            //qDebug() << "Processing...'" << SVObjects[i]->Name << "', " << icount << " of " << items;
            ts << "Processing '" << m_project.objects()[i]->Name << "', " << icount << " of " << items;

            mainWindow->ui->OutputLabelOverall->setText(status);
            mainWindow->ui->ProgBarOverall->setValue((icount++ * 100) / items);
            if (m_project.objects()[i]->SurfaceMe)
            {
                MarchingCubes surfacer(m_project, m_project.objects()[i]); //create surfacer object

                unsigned char *fullarray = nullptr;
                if (m_project.objects()[i]->AllSlicesCompressed)
                {

                    int size = m_project.objects()[i]->spv->size;
                    if ((fullarray = static_cast<unsigned char *>(calloc(static_cast<size_t>(size), static_cast<size_t>(m_project.objects()[i]->spv->kDim)))) == nullptr)
                    {
                        QMessageBox::warning(static_cast<QWidget *>(mainWindow), "Memory Error", "Fatal Error - could not obtain enough memory to reconstruct volume.\nTry exporting from a newer version of SPIERSview");
                        QCoreApplication::quit();
                    }

                    //ensure top and bottom are blank
                    for (int z = 0; z < size; z++)
                        fullarray[z] = 0;

                    unsigned char *endfullarray = fullarray + (m_project.objects()[i]->spv->size) * (m_project.objects()[i]->spv->kDim - 1);

                    for (int z = 0; z < size; z++)
                        endfullarray[z] = 0;

                    m_project.objects()[i]->spv->fullarray = fullarray;
                    uLongf s = static_cast<uLongf>(size * m_project.objects()[i]->spv->kDim);
                    uncompress(fullarray, &s, m_project.objects()[i]->AllSlicesCompressed, static_cast<uLong>(m_project.objects()[i]->AllSlicesSize));

                    int count = 0;
                    for (int iii = 0; iii < size * m_project.objects()[i]->spv->kDim; iii++)
                        if (fullarray[iii]) count++;

                }
                surfacer.surfaceObject();
                if (fullarray)
                {
                    free(fullarray);
                    m_project.objects()[i]->spv->fullarray = nullptr;
                }

                //qDebug() << "[Where I'm I?] In version6Plus - calling MakePolyData()";
                m_project.objects()[i]->MakePolyData();
            }

            //Next job - do isosurface stretching and convert into VTK format
            m_project.objects()[i]->ForceUpdates(-1, -1);
            mainWindow->UpdateGL();
        }
    }

    int ttrig = 0;
    for (int i = 0; i < m_project.objects().count(); i++)
        ttrig += m_project.objects()[i]->Triangles;

    //qDebug() << "[Where I'm I?] In version6Plus - Completed " << (ttrig / 1000);
    QString status = QString("Completed");
    mainWindow->ui->OutputLabelOverall->setText(status);
    mainWindow->ui->ProgBarOverall->setValue(100);

    //qDebug() << "[Where I'm I?] In version6Plus calling UpdateGL() at function end.";
    mainWindow->UpdateGL();
}
