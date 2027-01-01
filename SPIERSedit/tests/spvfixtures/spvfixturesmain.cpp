/**
 * @file
 * Source: Writes the SPV files SPIERSview's tests open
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

#include "io/outputmodel.h"
#include "io/slicecomposer.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/project.h"
#include "project/segment.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTextStream>

#include <functional>

namespace {

/// The mask number of working pixel (x, y) on slice z; y = 0 is the top row
using MaskFunction = std::function<int(int x, int y, int z)>;
/// The value of segment @p segment at working pixel (x, y) on slice z
using SegmentFunction = std::function<int(int segment, int x, int y, int z)>;

/// An output object of a fixture, in the project's list order
struct FixtureObject
{
    QString name;
    int parent = -1;         /// Place of its group in the fixture's list, or -1
    int listOrder = 0;
    bool isGroup = false;
    bool merge = false;
    bool show = true;
    uchar key = OutputObject::NO_KEY;
    int colour[3] = {128, 128, 128};
    int resample = 100;
    QList<int> masks;
    QList<int> segments;
};

/// One SPV file: a stack of slices with its settings, masks, segments and objects
struct Fixture
{
    QString fileName;
    QString description;
    int width = 48;
    int height = 40;
    int slices = 24;
    double pixPerMM = 1.0;
    double slicePerMM = 1.0;
    double skewDown = 0.0;
    double skewLeft = 0.0;
    QList<double> spacings;       /// Distance from each slice to the one before, in slices; empty: 1 for every slice
    ProjectOutputSettings output; /// firstOutputFile and lastOutputFile left at 0 and 0: every slice
    QStringList maskNames;        /// Mask 0 first
    QStringList segmentNames;
    QList<bool> segmentsActive;   /// Empty: all on
    MaskFunction maskAt;
    SegmentFunction segmentAt;    /// Unset: 255 everywhere for every segment
    QList<FixtureObject> objects;
};

bool inBox(int x, int y, int z, int x0, int x1, int y0, int y1, int z0, int z1)
{
    return x >= x0 && x <= x1 && y >= y0 && y <= y1 && z >= z0 && z <= z1;
}

/// Whether the centre of voxel (x, y, z) lies inside the sphere of radius @p radius about (cx, cy, cz)
bool inSphere(int x, int y, int z, double cx, double cy, double cz, double radius)
{
    const double dx = x - cx;
    const double dy = y - cy;
    const double dz = z - cz;
    return dx * dx + dy * dy + dz * dz <= radius * radius;
}

FixtureObject object(const QString &name, const QList<int> &masks, const QList<int> &segments, int red, int green, int blue, char key = 0)
{
    FixtureObject made;
    made.name = name;
    made.masks = masks;
    made.segments = segments;
    made.colour[0] = red;
    made.colour[1] = green;
    made.colour[2] = blue;
    made.key = static_cast<uchar>(key);
    return made;
}

FixtureObject group(const QString &name, bool merge)
{
    FixtureObject made;
    made.name = name;
    made.isGroup = true;
    made.merge = merge;
    return made;
}

/**
 *
 * The fixtures. Shapes are in working pixels, y = 0 the top row. Each object's voxel count, as
 * written, goes in manifest.txt.
 *
 **/
QList<Fixture> fixtures()
{
    QList<Fixture> list;

    {
        Fixture fixture;
        fixture.fileName = QStringLiteral("shapes.spv");
        fixture.description = QStringLiteral("A 16 voxel cube and a sphere of radius 7.5, one mm a voxel, no downsampling");
        fixture.width = 48;
        fixture.height = 40;
        fixture.slices = 24;
        fixture.maskNames = {QStringLiteral("Background"), QStringLiteral("Cube"), QStringLiteral("Sphere")};
        fixture.segmentNames = {QStringLiteral("Everything")};
        fixture.maskAt = [](int x, int y, int z)
        {
            if (inBox(x, y, z, 4, 19, 4, 19, 4, 19)) return 1;
            if (inSphere(x, y, z, 34.0, 24.0, 12.0, 7.5)) return 2;
            return 0;
        };
        fixture.objects = {object(QStringLiteral("Cube"), {1}, {0}, 200, 60, 60, 'C'),
                           object(QStringLiteral("Sphere"), {2}, {0}, 60, 200, 60, 'S')};
        fixture.objects[1].listOrder = 1;
        list.append(fixture);
    }

    {
        Fixture fixture;
        fixture.fileName = QStringLiteral("groups.spv");
        fixture.description = QStringLiteral("A group (two separate blobs, a closed hollow box at 50% fidelity), a merged group (rod and plate), "
                                             "a hidden object");
        fixture.width = 48;
        fixture.height = 40;
        fixture.slices = 20;
        fixture.maskNames = {QStringLiteral("Background"), QStringLiteral("Blobs"), QStringLiteral("Hollow"), QStringLiteral("Rod"),
                             QStringLiteral("Plate"), QStringLiteral("Hidden")};
        fixture.segmentNames = {QStringLiteral("Everything")};
        fixture.maskAt = [](int x, int y, int z)
        {
            if (inBox(x, y, z, 4, 8, 4, 8, 4, 8) || inBox(x, y, z, 14, 18, 4, 8, 10, 14)) return 1;
            if (inBox(x, y, z, 28, 41, 20, 33, 5, 14) && !inBox(x, y, z, 30, 39, 22, 31, 7, 12)) return 2;
            if (inBox(x, y, z, 4, 7, 28, 31, 2, 17)) return 3;
            if (inBox(x, y, z, 10, 25, 26, 35, 9, 10)) return 4;
            if (inBox(x, y, z, 30, 40, 2, 12, 2, 6)) return 5;
            return 0;
        };
        FixtureObject pair = group(QStringLiteral("Pair"), false);
        pair.listOrder = 0;
        FixtureObject blobs = object(QStringLiteral("Blobs"), {1}, {0}, 230, 180, 40, 'B');
        blobs.parent = 0;
        blobs.listOrder = 0;
        FixtureObject hollow = object(QStringLiteral("Hollow"), {2}, {0}, 40, 120, 230);
        hollow.parent = 0;
        hollow.listOrder = 1;
        hollow.resample = 50;
        FixtureObject merged = group(QStringLiteral("Merged"), true);
        merged.listOrder = 1;
        merged.colour[0] = 150;
        merged.colour[1] = 90;
        merged.colour[2] = 200;
        FixtureObject rod = object(QStringLiteral("Rod"), {3}, {0}, 255, 0, 0);
        rod.parent = 3;
        rod.listOrder = 0;
        FixtureObject plate = object(QStringLiteral("Plate"), {4}, {0}, 0, 255, 0);
        plate.parent = 3;
        plate.listOrder = 1;
        FixtureObject hidden = object(QStringLiteral("Hidden"), {5}, {0}, 90, 90, 90);
        hidden.listOrder = 2;
        hidden.show = false;
        fixture.objects = {pair, blobs, hollow, merged, rod, plate, hidden};
        list.append(fixture);
    }

    {
        Fixture fixture;
        fixture.fileName = QStringLiteral("scaled.spv");
        fixture.description = QStringLiteral("10 pixels and 4 slices a mm, skewed, uneven slice spacing, mirrored, XY downsampled by 2, "
                                             "slices 3 to 26 of 30 exported");
        fixture.width = 60;
        fixture.height = 44;
        fixture.slices = 30;
        fixture.pixPerMM = 10.0;
        fixture.slicePerMM = 4.0;
        fixture.skewDown = 0.25;
        fixture.skewLeft = -0.5;
        for (int i = 0; i < fixture.slices; i++)
        {
            fixture.spacings.append(1.0 + 0.25 * (i % 5));
        }
        fixture.output.mirroring = true;
        fixture.output.xyDownsample = 2;
        fixture.output.zDownsample = 1;
        fixture.output.pixelSensitivity = 2;
        fixture.output.firstOutputFile = 3;
        fixture.output.lastOutputFile = 26;
        fixture.maskNames = {QStringLiteral("Background"), QStringLiteral("Box"), QStringLiteral("Ball")};
        fixture.segmentNames = {QStringLiteral("Everything")};
        fixture.maskAt = [](int x, int y, int z)
        {
            if (inBox(x, y, z, 6, 35, 6, 27, 5, 24)) return 1;
            if (inSphere(x, y, z, 47.0, 30.0, 10.0, 8.0)) return 2;
            return 0;
        };
        fixture.objects = {object(QStringLiteral("Box"), {1}, {0}, 180, 140, 100, '1'),
                           object(QStringLiteral("Ball"), {2}, {0}, 100, 140, 180, '2')};
        fixture.objects[1].listOrder = 1;
        list.append(fixture);
    }

    {
        Fixture fixture;
        fixture.fileName = QStringLiteral("segments.spv");
        fixture.description = QStringLiteral("Objects made by segments rather than masks: a slab in the left half and a cylinder that outranks it; "
                                             "a switched off segment that would fill everything; Z downsampled by 2");
        fixture.width = 48;
        fixture.height = 40;
        fixture.slices = 16;
        fixture.output.zDownsample = 2;
        fixture.maskNames = {QStringLiteral("Background")};
        fixture.segmentNames = {QStringLiteral("Slab"), QStringLiteral("Cylinder"), QStringLiteral("Switched off")};
        fixture.segmentsActive = {true, true, false};
        fixture.maskAt = [](int, int, int)
        {
            return 0;
        };
        fixture.segmentAt = [](int segment, int x, int y, int z)
        {
            switch (segment)
            {
            case 0:
                return x < 24 && y >= 4 && y < 36 && z >= 1 && z < 15 ? 200 : 0;
            case 1:
                return inSphere(x, y, 0, 20.0, 20.0, 0.0, 8.0) && z >= 2 && z < 14 ? 220 : 0;
            default:
                return 255;
            }
        };
        fixture.objects = {object(QStringLiteral("Slab"), {0}, {0}, 220, 220, 220),
                           object(QStringLiteral("Cylinder"), {0}, {1}, 250, 120, 0, 'Y')};
        fixture.objects[1].listOrder = 1;
        list.append(fixture);
    }

    return list;
}

void buildProject(Project &project, const Fixture &fixture)
{
    ProjectGeometry geometry;
    geometry.fwidth = fixture.width;
    geometry.fheight = fixture.height;
    geometry.fwidth4 = ProjectGeometry::paddedWidth(fixture.width);
    geometry.cwidth = fixture.width;
    geometry.cheight = fixture.height;
    geometry.cwidth4 = geometry.fwidth4;
    geometry.colMonoScale = 1;
    project.setGeometry(geometry);

    // Slice positions, as SPIERSedit keeps them (stretches): a new project numbers them 1, 2, 3...
    ProjectSlices slices;
    double position = 0.0;
    for (int i = 0; i < fixture.slices; i++)
    {
        slices.files.append(QStringLiteral("slice%1.png").arg(i, 3, 10, QLatin1Char('0')));
        position += fixture.spacings.isEmpty() ? 1.0 : fixture.spacings.at(i);
        slices.stretches.append(position);
    }
    slices.fullFiles = slices.files;
    slices.fullStretches = slices.stretches;
    slices.fileCount = fixture.slices;
    slices.zsparsity = 1;
    project.setSlices(slices);
    project.setPixPerMM(fixture.pixPerMM);
    project.setSlicePerMM(fixture.slicePerMM);

    ProjectDisplaySettings display = project.displaySettings();
    display.skewDown = fixture.skewDown;
    display.skewLeft = fixture.skewLeft;
    project.setDisplaySettings(display);

    ProjectOutputSettings output = fixture.output;
    if (output.firstOutputFile == 0 && output.lastOutputFile == 0)
    {
        output.lastOutputFile = fixture.slices - 1;
    }
    if (output.xyDownsample == 0)
    {
        output.xyDownsample = 1;
    }
    if (output.zDownsample == 0)
    {
        output.zDownsample = 1;
    }
    if (output.pixelSensitivity == 0)
    {
        output.pixelSensitivity = 1;
    }
    project.setOutputSettings(output);

    for (const QString &name : fixture.maskNames)
    {
        project.addMaskSetting(new Mask(project, name));
    }
    for (int i = 0; i < fixture.segmentNames.count(); i++)
    {
        Segment *segment = new Segment(project, fixture.segmentNames.at(i));
        segment->activated = fixture.segmentsActive.isEmpty() || fixture.segmentsActive.at(i);
        project.addSegment(segment);
    }
    project.setSegmentCount(static_cast<int>(fixture.segmentNames.count()));

    for (const FixtureObject &wanted : fixture.objects)
    {
        OutputObject *made = new OutputObject(project, wanted.name);
        made->parent = wanted.parent;
        made->listOrder = wanted.listOrder;
        made->isGroup = wanted.isGroup;
        made->merge = wanted.merge;
        made->show = wanted.show;
        made->key = wanted.key;
        made->resample = wanted.resample;
        for (int i = 0; i < 3; i++)
        {
            made->colour[i] = wanted.colour[i];
        }
        made->componentMasks = wanted.masks;
        made->componentSegments = wanted.segments;
        project.addOutputObject(made);
        project.setOutputObjectsCount(static_cast<int>(project.outputObjects().count()));
    }
}

/// Segment images of working slice @p z, as the editor holds them: 8 bits a pixel, top row first
QList<QImage> segmentImages(const Fixture &fixture, int z)
{
    QList<QImage> images;
    for (int segment = 0; segment < fixture.segmentNames.count(); segment++)
    {
        QImage image(fixture.width, fixture.height, QImage::Format_Indexed8);
        QList<QRgb> greys;
        for (int i = 0; i < 256; i++)
        {
            greys.append(qRgb(i, i, i));
        }
        image.setColorTable(greys);
        image.fill(0);
        for (int y = 0; y < fixture.height; y++)
        {
            uchar *line = image.scanLine(y);
            for (int x = 0; x < fixture.width; x++)
            {
                line[x] = static_cast<uchar>(fixture.segmentAt ? fixture.segmentAt(segment, x, y, z) : 255);
            }
        }
        images.append(image);
    }
    return images;
}

/// Masks of working slice @p z, as the editor holds them: one byte a pixel, bottom row first
QByteArray masks(const Fixture &fixture, int z)
{
    QByteArray bytes(fixture.width * fixture.height, '\0');
    for (int y = 0; y < fixture.height; y++)
    {
        for (int x = 0; x < fixture.width; x++)
        {
            bytes[(fixture.height - 1 - y) * fixture.width + x] = static_cast<char>(fixture.maskAt(x, y, z));
        }
    }
    return bytes;
}

/// Writes @p fixture into @p folder; adds its lines to @p manifest. False on failure.
bool writeFixture(const Fixture &fixture, const QString &folder, QStringList &manifest)
{
    Project project;
    buildProject(project, fixture);
    const OutputModel model = OutputModel::fromProject(project);
    if (model.isEmpty())
    {
        QTextStream(stderr) << fixture.fileName << ": nothing to export\n";
        return false;
    }

    SliceComposer composer = model.composer();
    QList<QList<ComposedSlice>> slices(model.objectCount());
    QList<qint64> voxels(model.objectCount(), 0);
    for (int slice = 0; slice < model.sliceCount(); slice++)
    {
        const QList<int> workingSlices = model.workingSlicesOf(slice);
        for (int place = 0; place < workingSlices.count(); place++)
        {
            const int workingSlice = workingSlices.at(place);
            composer.setWorkingSlice(place, segmentImages(fixture, workingSlice), masks(fixture, workingSlice), QList<ComposerCurve>());
        }
        for (int object = 0; object < model.objectCount(); object++)
        {
            const ComposedSlice composed = composer.compose(model.object(object).parts, COMPOSED_SLICE_COMPRESSION);
            slices[object].append(composed);
            if (!composed.data.isEmpty())
            {
                voxels[object] += qUncompress(composed.data).count(static_cast<char>(255));
            }
        }
    }

    const QString path = folder + QLatin1Char('/') + fixture.fileName;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QTextStream(stderr) << "Cannot write " << path << "\n";
        return false;
    }
    if (!model.write(file, slices) || !file.flush())
    {
        QTextStream(stderr) << "Writing " << path << " failed\n";
        return false;
    }
    file.close();

    manifest << QStringLiteral("%1: %2").arg(fixture.fileName, fixture.description);
    manifest << QStringLiteral("  %1 x %2 voxels, %3 slices").arg(composer.width()).arg(composer.height()).arg(model.sliceCount());
    for (int object = 0; object < model.objectCount(); object++)
    {
        manifest << QStringLiteral("  object %1 \"%2\": %3 voxels").arg(object).arg(model.object(object).name).arg(voxels.at(object));
    }
    return true;
}

}

/**
 *
 * make_spv_fixtures [FOLDER]: writes every fixture, and manifest.txt listing them with each object's voxel
 * count, into FOLDER (default: SPIERSview/tests/data/spv in the source tree).
 *
 **/
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments();
    const QString folder = arguments.count() > 1 ? arguments.at(1) : QStringLiteral(SPIERS_SPV_FIXTURES_DIR);
    if (!QDir().mkpath(folder))
    {
        QTextStream(stderr) << "Cannot make " << folder << "\n";
        return 1;
    }

    QStringList manifest;
    manifest << QStringLiteral("SPV fixtures written by SPIERSedit/tests/spvfixtures (make_spv_fixtures) with SPIERSedit's SPV writer.");
    manifest << QStringLiteral("Voxel counts are of the voxels written, after downsampling.");
    manifest << QString();
    for (const Fixture &fixture : fixtures())
    {
        if (!writeFixture(fixture, folder, manifest))
        {
            return 1;
        }
        manifest << QString();
    }

    QFile manifestFile(folder + QStringLiteral("/manifest.txt"));
    if (!manifestFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QTextStream(stderr) << "Cannot write manifest.txt\n";
        return 1;
    }
    manifestFile.write(manifest.join(QLatin1Char('\n')).toUtf8());
    QTextStream(stdout) << "Wrote " << fixtures().count() << " fixtures to " << QDir(folder).absolutePath() << "\n";
    return 0;
}
