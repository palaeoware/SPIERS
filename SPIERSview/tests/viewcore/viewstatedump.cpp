/**
 * @file
 * Source: Text dumps of SPIERSview's state for golden file comparison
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

#include "viewstatedump.h"
#include "viewgolden.h"

#include "app/globals.h"
#include "gui/mainwindow/mainwindow.h"
#include "project/spv.h"
#include "project/svobject.h"
#include "ui_mainwindow.h"
#include "project/projectmanager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QListWidget>
#include <QTreeWidget>

#include <cmath>

namespace {

QString workFolderPrefix;

/// @p text with the work folder and the program version replaced by placeholders
QString neutral(QString text)
{
    if (!workFolderPrefix.isEmpty())
    {
        text.replace(workFolderPrefix, QStringLiteral("<work>"), Qt::CaseInsensitive);
        text.replace(QDir::toNativeSeparators(workFolderPrefix), QStringLiteral("<work>"), Qt::CaseInsensitive);
    }
    text.replace(QStringLiteral(SOFTWARE_VERSION), QStringLiteral("<version>"));
    return text;
}

QString yesNo(bool value)
{
    return value ? QStringLiteral("yes") : QStringLiteral("no");
}

QString list(const QStringList &values)
{
    return values.isEmpty() ? QStringLiteral("(none)") : QStringLiteral("[") + values.join(QStringLiteral("] [")) + QStringLiteral("]");
}

QString roundedList(const float *values, int count)
{
    QStringList texts;
    for (int i = 0; i < count; i++)
    {
        texts.append(rounded(values[i]));
    }
    return texts.join(QLatin1Char(' '));
}

QString roundedList(const double *values, int count)
{
    QStringList texts;
    for (int i = 0; i < count; i++)
    {
        texts.append(rounded(values[i]));
    }
    return texts.join(QLatin1Char(' '));
}

/// Hash of floats rounded to 3 decimals
QString roundedHash(const QVector<float> &values)
{
    QCryptographicHash hash(QCryptographicHash::Sha1);
    for (float value : values)
    {
        qint64 step = std::llround(static_cast<double>(value) * 1000.0);
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(&step), sizeof(step)));
    }
    return QString::fromLatin1(hash.result().toHex().left(16));
}

QString intHash(const QVector<int> &values)
{
    return QString::fromLatin1(QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(values.constData()),
                                                                       values.size() * static_cast<qsizetype>(sizeof(int))),
                                                        QCryptographicHash::Sha1).toHex().left(16));
}

QString keyText(QChar key)
{
    if (key.unicode() == 0)
    {
        return QStringLiteral("none");
    }
    return QString(key);
}

QStringList dumpTreeItem(const QTreeWidgetItem *item, int depth)
{
    QStringList lines;
    QStringList columns;
    for (int column = 0; column < item->columnCount(); column++)
    {
        columns.append(item->text(column));
    }
    lines << QString(depth * 2, QLatin1Char(' ')) + QStringLiteral("- ") + columns.join(QStringLiteral(" | "))
          + (item->isSelected() ? QStringLiteral(" (selected)") : QString()) + (item->isExpanded() ? QStringLiteral(" (expanded)") : QString());
    for (int child = 0; child < item->childCount(); child++)
    {
        lines << dumpTreeItem(item->child(child), depth + 1);
    }
    return lines;
}

}

QString rounded(double value)
{
    QString text = QString::number(value, 'f', 4);
    if (text == QStringLiteral("-0.0000"))
    {
        text = QStringLiteral("0.0000");
    }
    return text;
}

QStringList dumpModel(const QString &workFolder)
{
    const ProjectPtr project = requireProject();
    workFolderPrefix = QDir::fromNativeSeparators(workFolder);
    QStringList lines;
    lines << QStringLiteral("[model]");
    lines << QStringLiteral("fname = %1").arg(neutral(QDir::fromNativeSeparators(project->fileState().fileName)));
    lines << QStringLiteral("window title = %1").arg(neutral(mainWindow->windowTitle()));
    lines << QStringLiteral("isFileLoaded = %1").arg(yesNo(project->fileState().isFileLoaded));
    lines << QStringLiteral("isFileDirty = %1").arg(yesNo(project->fileState().isFileDirty));
    lines << QStringLiteral("isSP2 = %1, sp2Lock = %2").arg(yesNo(project->fileState().isSP2), yesNo(project->fileState().sp2Lock));
    lines << QStringLiteral("isVaxmlMode = %1").arg(yesNo(project->fileState().isVaxmlMode));
    lines << QStringLiteral("containsPresurfaced = %1, containsNonPresurfaced = %2").arg(yesNo(project->fileState().containsPresurfaced), yesNo(project->fileState().containsNonPresurfaced));
    lines << QStringLiteral("globalRescale = %1, mmPerUnit = %2").arg(rounded(project->geometry().globalRescale), rounded(project->geometry().mmPerUnit));
    lines << QStringLiteral("limits x %1 %2, y %3 %4, z %5 %6").arg(rounded(project->geometry().minX), rounded(project->geometry().maxX), rounded(project->geometry().minY), rounded(project->geometry().maxY), rounded(project->geometry().minZ), rounded(project->geometry().maxZ));
    lines << QStringLiteral("scaleBallScale = %1, scaleMatrix = %2").arg(rounded(project->viewSettings().scaleBallScale), roundedList(project->viewSettings().scaleMatrix, 16));
    lines << QStringLiteral("rotation %1 %2 %3, transform %4 %5 %6").arg(rounded(mainWindow->gl3widget->viewState().rotationX), rounded(mainWindow->gl3widget->viewState().rotationY), rounded(mainWindow->gl3widget->viewState().rotationZ))
          .arg(rounded(mainWindow->gl3widget->viewState().transformX), rounded(mainWindow->gl3widget->viewState().transformY), rounded(mainWindow->gl3widget->viewState().transformZ));
    lines << QStringLiteral("globalMatrix = %1").arg(roundedList(project->geometry().globalMatrix.constData(), 16));
    lines << QStringLiteral("totalTriangles = %1, modelKTr = %2").arg(project->triangleCounts().totalTriangles).arg(project->triangleCounts().modelKTr);
    lines << QStringLiteral("stlHash = %1").arg(project->fileState().stlHash);
    lines << QStringLiteral("info title = %1").arg(list(project->information().titles));
    lines << QStringLiteral("info author = %1").arg(list(project->information().authors));
    lines << QStringLiteral("info specimen = %1").arg(list(project->information().specimens));
    lines << QStringLiteral("info provenance = %1").arg(list(project->information().provenances));
    lines << QStringLiteral("info classification = %1 / %2").arg(list(project->information().classificationNames), list(project->information().classificationRanks));
    lines << QStringLiteral("info reference = %1").arg(list(project->information().references));
    lines << QStringLiteral("info comments = %1").arg(list(project->information().comments));
    lines << QStringLiteral("scale grid = %1, minor values = %2, minor lines = %3").arg(yesNo(project->viewSettings().showScaleGrid), yesNo(project->viewSettings().showMinorGridValues), yesNo(project->viewSettings().showMinorGridLines));
    lines << dumpView();

    lines << QStringLiteral("[pieces] %1").arg(project->spvs().count());
    for (const SPV *spv : std::as_const(project->spvs()))
    {
        lines << QStringLiteral("piece %1: %2, version %3").arg(spv->index).arg(neutral(spv->filenamenopath)).arg(spv->FileVersion);
        lines << QStringLiteral("  dims %1 x %2 x %3, grid %4, size %5").arg(spv->iDim).arg(spv->jDim).arg(spv->kDim).arg(spv->GridSize).arg(spv->size);
        lines << QStringLiteral("  pixPerMM %1, slicePerMM %2, skewDown %3, skewLeft %4, mirror %5")
              .arg(rounded(spv->PixPerMM), rounded(spv->SlicePerMM), rounded(spv->SkewDown), rounded(spv->SkewLeft), yesNo(spv->MirrorFlag));
        QStringList stretches;
        if (spv->stretches != nullptr)
        {
            for (int i = 0; i < spv->kDim; i++)
            {
                stretches.append(rounded(spv->stretches[i]));
            }
        }
        lines << QStringLiteral("  stretches %1").arg(stretches.join(QLatin1Char(' ')));
        QStringList components;
        for (const SVObject *object : spv->ComponentObjects)
        {
            components.append(QString::number(object->Index));
        }
        lines << QStringLiteral("  objects %1").arg(components.join(QLatin1Char(' ')));
    }
    return lines;
}

QStringList dumpView()
{
    const ProjectPtr project = requireProject();
    // currentFOV and applicationScaleX/Y are left out: they follow the window's size and the screen
    QStringList lines;
    lines << QStringLiteral("[view]");
    lines << QStringLiteral("background %1 %2 %3, grid %4 %5 %6, minor grid %7 %8 %9")
          .arg(project->viewSettings().colorBackgroundRed).arg(project->viewSettings().colorBackgroundGreen).arg(project->viewSettings().colorBackgroundBlue)
          .arg(project->viewSettings().colorGridRed).arg(project->viewSettings().colorGridGreen).arg(project->viewSettings().colorGridBlue)
          .arg(project->viewSettings().colorGridMinorRed).arg(project->viewSettings().colorGridMinorGreen).arg(project->viewSettings().colorGridMinorBlue);
    lines << QStringLiteral("scale ball colour %1 %2 %3")
          .arg(project->viewSettings().scaleBallColour[0]).arg(project->viewSettings().scaleBallColour[1]).arg(project->viewSettings().scaleBallColour[2]);
    lines << QStringLiteral("main light angle %1, z %2, power %3, colour %4, shadows %5")
          .arg(project->viewSettings().mainLightXYAngle).arg(project->viewSettings().mainLightZPos).arg(project->viewSettings().mainLightPower).arg(project->viewSettings().mainLightColour.name()).arg(static_cast<int>(project->viewSettings().mainLightShadows));
    lines << QStringLiteral("secondary light %1, angle %2, z %3, power %4, colour %5, shadows %6")
          .arg(yesNo(project->viewSettings().secondaryLightActive)).arg(project->viewSettings().secondaryLightXYAngle).arg(project->viewSettings().secondaryLightZPos).arg(project->viewSettings().secondaryLightPower)
          .arg(project->viewSettings().secondaryLightColour.name()).arg(static_cast<int>(project->viewSettings().secondaryLightShadows));
    lines << QStringLiteral("headlight %1, power %2, colour %3, shadows %4")
          .arg(yesNo(project->viewSettings().headlightActive)).arg(project->viewSettings().headlightPower).arg(project->viewSettings().headlightColour.name()).arg(static_cast<int>(project->viewSettings().headlightShadows));
    lines << QStringLiteral("linkName = %1, currentfile = %2, isFirstObject = %3")
          .arg(mainWindow->linkName(), neutral(QDir::fromNativeSeparators(project->fileState().currentFile)), yesNo(project->geometry().isFirstObject));
    const ProjectOptions &options = project->options();
    lines << QStringLiteral("quadric reduction %1, show ball %2, save memory %3, auto resurface %4")
          .arg(yesNo(options.quadricFidelityReduction), yesNo(project->viewSettings().showScaleBall),
               yesNo(options.saveMemory), yesNo(options.autoResurface));
    // The menus show the project's switches: a line only when a tick disagrees
    const Ui::MainWindow *ui = mainWindow->ui;
    const ProjectViewSettings &view = project->viewSettings();
    const QList<std::pair<const char *, bool>> ticks{
        {"auto resurface", ui->actionAuto_Resurface->isChecked() == options.autoResurface},
        {"save memory", ui->actionSave_Memory->isChecked() == options.saveMemory},
        {"quadric reduction", ui->actionQuadric_Fidelity_Reduction->isChecked() == options.quadricFidelityReduction},
        {"export hidden", ui->actionExport_Hidden_Objects->isChecked() == options.exportHiddenObjects},
        {"show ball", ui->actionShow_Ball_2->isChecked() == view.showScaleBall},
        {"scale grid", ui->actionShow_Scale_Grid->isChecked() == view.showScaleGrid},
        {"minor values", ui->actionShow_Minor_Values->isChecked() == view.showMinorGridValues},
        {"minor lines", ui->actionShow_Minor_Scale_Lines->isChecked() == view.showMinorGridLines}};
    for (const auto &tick : ticks)
    {
        if (!tick.second) lines << QStringLiteral("menu tick differs from the project: %1").arg(QLatin1String(tick.first));
    }
    return lines;
}

QStringList dumpObjects()
{
    const ProjectPtr project = requireProject();
    QStringList lines;
    lines << QStringLiteral("[objects] %1").arg(project->objects().count());
    for (SVObject *object : std::as_const(project->objects()))
    {
        const QString colour = QStringLiteral("%1 %2 %3").arg(object->Colour[0]).arg(object->Colour[1]).arg(object->Colour[2]);
        lines << QStringLiteral("object %1 \"%2\" key %3 colour %4%5").arg(object->Index).arg(object->Name, keyText(object->Key), colour,
                                                                           object->IsGroup ? QStringLiteral(" group") : QString());
        lines << QStringLiteral("  piece %1, inGroup %2, position %3, visible %4, expanded %5")
              .arg(object->spv != nullptr ? object->spv->index : -1).arg(object->InGroup).arg(object->Position)
              .arg(yesNo(object->Visible), yesNo(object->Expanded));
        lines << QStringLiteral("  resample %1 type %2, smoothing %3, islands %4, transparency %5, shininess %6, scale %7")
              .arg(object->Resample).arg(object->ResampleType).arg(object->Smoothing).arg(object->IslandRemoval)
              .arg(object->Transparency).arg(object->Shininess).arg(rounded(object->scale));
        lines << QStringLiteral("  dirty %1, triangles %2, voxels %3, buggedData %4, polyDataCompressed %5")
              .arg(yesNo(object->Dirty)).arg(object->Triangles).arg(object->voxels).arg(yesNo(object->buggedData), yesNo(object->polyDataCompressed));
        lines << QStringLiteral("  matrix %1").arg(roundedList(object->matrix, 16));
        lines << QStringLiteral("  default matrix %1 %2").arg(yesNo(object->gotdefaultmatrix), object->gotdefaultmatrix ? roundedList(object->defaultmatrix, 16) : QString());
        if (object->donebox)
        {
            lines << QStringLiteral("  box %1 %2 %3 to %4 %5 %6").arg(rounded(object->objectxmin), rounded(object->objectymin), rounded(object->objectzmin))
                  .arg(rounded(object->objectxmax), rounded(object->objectymax), rounded(object->objectzmax));
        }
        else
        {
            lines << QStringLiteral("  box none");
        }
        if (object->hasSurfaceLimits)
        {
            lines << QStringLiteral("  surface limits %1 %2 %3 to %4 %5 %6")
                  .arg(rounded(object->surfaceLowest.x()), rounded(object->surfaceLowest.y()), rounded(object->surfaceLowest.z()))
                  .arg(rounded(object->surfaceHighest.x()), rounded(object->surfaceHighest.y()), rounded(object->surfaceHighest.z()));
        }
        else
        {
            lines << QStringLiteral("  surface limits none");
        }

        // What was sent to the graphics card: the surface's groups and the bounding box
        QStringList groups;
        const SurfaceBuffers *uploaded = mainWindow->gl3widget->surfaceBuffers(object->id);
        const QVector<SurfaceBuffers::GroupSummary> summary = uploaded ? uploaded->summary() : QVector<SurfaceBuffers::GroupSummary>();
        for (const SurfaceBuffers::GroupSummary &group : summary)
        {
            groups << QStringLiteral("%1-%2: %3 patches, %4 indices, %5 vertices").arg(group.firstSlab).arg(group.endSlab)
                      .arg(group.patchCount).arg(group.indexCount).arg(group.vertexCount);
        }
        double uploadedLimits[6] = {};
        const bool hasUploaded = uploaded && uploaded->bounds(uploadedLimits);
        lines << QStringLiteral("  uploaded %1 groups%2%3, bounds %4, box buffer %5").arg(groups.size())
              .arg(groups.isEmpty() ? QString() : QStringLiteral(" "), groups.join(QStringLiteral("; ")))
              .arg(hasUploaded ? roundedList(uploadedLimits, 6) : QStringLiteral("none"), yesNo(mainWindow->gl3widget->hasBoxBuffer(object->id)));

        // The stored voxels
        int emptySlices = 0;
        QCryptographicHash sliceHash(QCryptographicHash::Sha1);
        for (const CompressedSlice *slice : std::as_const(object->compressedslices))
        {
            if (slice == nullptr || slice->empty)
            {
                emptySlices++;
                sliceHash.addData(QByteArrayView("-"));
                continue;
            }
            sliceHash.addData(QByteArrayView(reinterpret_cast<const char *>(slice->data), slice->datasize));
        }
        lines << QStringLiteral("  compressed slices %1 (%2 empty) %3").arg(object->compressedslices.count()).arg(emptySlices)
              .arg(QString::fromLatin1(sliceHash.result().toHex().left(16)));

        // The surface before filters: marching cubes slabs (integers, exact), or a mesh of its own
        if (!object->surfaceSlabs.isEmpty())
        {
            QVector<int> vertices;
            QVector<int> triangles;
            qint64 voxels = 0;
            int inPlane = 0;
            for (const SurfaceSlab &slab : std::as_const(object->surfaceSlabs))
            {
                vertices += slab.vertices;
                triangles += slab.triangles;
                voxels += slab.voxelCount;
                inPlane += slab.inPlaneVertexCount;
            }
            lines << QStringLiteral("  slabs %1: %2 vertices (%3 in plane), %4 triangles, %5 voxels, vertices %6, triangles %7")
                  .arg(object->surfaceSlabs.count()).arg(vertices.size() / 3).arg(inPlane).arg(triangles.size() / 3).arg(voxels)
                  .arg(intHash(vertices), intHash(triangles));
        }
        else
        {
            lines << QStringLiteral("  slabs none");
        }
        lines << QStringLiteral("  local mesh %1 vertices, %2 triangles, vertices %3, triangles %4")
              .arg(object->localMesh.vertexCount()).arg(object->localMesh.triangleCount())
              .arg(roundedHash(object->localMesh.vertices), intHash(object->localMesh.triangles));

        // The surface as shown, after filters, as the exports take it
        if (!object->IsGroup)
        {
            object->GetFinalPolyData(*mainWindow);
            const MeshData &mesh = object->finalMesh;
            lines << QStringLiteral("  final mesh %1 vertices, %2 triangles, vertices %3, normals %4, triangles %5")
                  .arg(mesh.vertexCount()).arg(mesh.triangleCount()).arg(roundedHash(mesh.vertices), roundedHash(mesh.normals), intHash(mesh.triangles));
            object->finalMesh.clear();
        }
    }
    return lines;
}

QStringList dumpPanels()
{
    QStringList lines;
    const QTreeWidget *tree = mainWindow->ui->treeWidget;
    lines << QStringLiteral("[tree] %1").arg(tree->topLevelItemCount());
    for (int i = 0; i < tree->topLevelItemCount(); i++)
    {
        lines << dumpTreeItem(tree->topLevelItem(i), 0);
    }
    const QListWidget *pieces = mainWindow->ui->PiecesList;
    lines << QStringLiteral("[pieces list] %1").arg(pieces->count());
    for (int i = 0; i < pieces->count(); i++)
    {
        lines << QStringLiteral("- %1%2").arg(neutral(pieces->item(i)->text()), pieces->item(i)->isSelected() ? QStringLiteral(" (selected)") : QString());
    }
    return lines;
}

QStringList dumpEverything(const QString &workFolder)
{
    return dumpModel(workFolder) + dumpObjects() + dumpPanels();
}
