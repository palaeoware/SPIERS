/**
 * @file
 * Header: SV (SPEIRSview) Object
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

#ifndef SVOBJECT_H
#define SVOBJECT_H

#include <QList>
#include <QMap>
#include <QString>
#include <QDataStream>
#include <QDir>
#include <QVector>
#include <QVector3D>
#include <QObject>
#include <QFile>
#include <QTreeWidgetItem>

#include "surfacing/isosurface.h"
#include "project/spv.h"
#include "project/compressedslice.h"
#include "project/meshdata.h"
#include "surfacing/meshfilters.h"
#include "surfacing/slicesurfacer.h"
#include "surfacing/surfacelayout.h"
#include "surfacing/surfacepatches.h"

class Project;

/**
 * @brief The SVObject class
 */
class WorkProgress;
class SVObject
{

public:
    SVObject(Project &project, int index);
    ~SVObject();

    const int id; /// Run-time number from Project::newObjectId(), never reused in a project: the view keys its buffers by it
    void MakePolyData();
    void WritePD(WorkProgress &progress, QFile *outfile);
    bool ReadPD(QFile *infile);
    int WriteDXFfaces(WorkProgress &progress, QFile *outfile);
    int WriteSTLfaces(WorkProgress &progress, QDir stldir, QString fname);
    void UnCompressPolyData(WorkProgress &progress);
    void CompressPolyData(WorkProgress &progress, bool flag);
    void ForceUpdates(WorkProgress &progress, int thisobj, int totalobj);
    int Parent();
    void MakeDlists(WorkProgress &progress);
    int AppendCompressedFaces(WorkProgress &progress, QString mainfile, QString internalfile, QDataStream *main);
    void MakeVBOs(WorkProgress &progress);
    void setMesh(const MeshData &mesh); // used by vaxml.cpp to inject imported geometry
    void ResetMatrix();
    SliceSurfacer::SliceLoader sliceLoader() const;
    bool queueSlice(int slice, CompressedSlice *newSlice);
    void applyQueuedSlices(WorkProgress &progress);

    int Index;
    QString Name;
    QChar Key;
    uchar Colour[3]; //r,g,b
    QList <Isosurface *> Isosurfaces;   // surface of an old file held as one array, until MakePolyData()
    QVector<SurfaceSlab> surfaceSlabs;  // surface of an object held as compressed slices, before filters
    QList <CompressedSlice *> compressedslices;
    unsigned char *AllSlicesCompressed;
    int AllSlicesSize;
    int Transparency;
    bool IsGroup;
    int InGroup;
    int Position;
    bool Visible;
    int Resample;
    int ResampleType;
    bool Dirty;
    int IslandRemoval;
    int Smoothing;
    int Triangles;
    qint64 voxels;
    int Shininess;  //codes 0-3
    QTreeWidgetItem *widgetitem;
    bool Expanded;
    SurfaceLayout drawnLayout;          // the surface as drawn: its groups and bounds (the view holds the buffers, SurfaceUploads)

    double objectxmin, objectymin, objectzmin, objectxmax, objectymax, objectzmax;
    bool donebox;
    QVector3D surfaceLowest;  // limits of the surface as it is now, before the object's matrix (the box above may be older)
    QVector3D surfaceHighest;
    bool hasSurfaceLimits = false; // false if it has no surface

    SPV *spv;
    float matrix[16];
    float defaultmatrix[16];
    bool gotdefaultmatrix;

    QByteArray compressedPolyData;
    bool polyDataCompressed;
    bool SurfaceMe;
    bool killme;
    double scale;
    bool buggedData;
    bool isSurfacing;
    bool isApplyingSlices = false; // applyQueuedSlices() is at work, perhaps processing events
    int linkEntry = -1;    // its place in the list of the model SPIERSedit sent over the live link, or -1
    int linkId = 0;        // SPIERSedit's number for it, the same from one model to the next
    int linkResample = 0;  // its fidelity as SPIERSedit sent it

    MeshData localMesh;   // surface, before filters, of an object with no surfaceSlabs: imported, stored in the file, or from an old one
    MeshData finalMesh;   // surface after filters, for the OBJ, FBX and Blender exports only: GetFinalPolyData() makes it

    void GetFinalPolyData(WorkProgress &progress);

    bool isDrawnFromSlabs() const;
    void clearDrawnSurface();

private:
    Project &m_project; /// The project whose object it is
    MeshData unfilteredMesh() const;
    void keepOnlyCompressed();
    MeshData makeFinalMesh(WorkProgress &progress);
    SurfacePatches::VertexPlacer vertexPlacer() const;
    void updateSurface(const QVector<int> &changedSlices);
    void showBounds(const double *limits);
    void MakePolyVerts(const int *surfaceVertices, int count, float *meshVertices) const;
    QString DoMatrixDXFoutput(int v, float x, float y, float z);

    QMap<int, CompressedSlice *> queuedSlices; // edited slices not yet in the surface, by number: the newest of each
    int object_ktr;

};


#endif // SVOBJECT_H
