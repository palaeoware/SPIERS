/**
 * @file
 * Source: Acceptance tests for SliceComposer and OutputModel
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
#include "processing/curveoutput.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/project.h"
#include "project/segment.h"

#include <QAtomicInt>
#include <QBuffer>
#include <QDataStream>
#include <QImage>
#include <QRandomGenerator>
#include <QtConcurrent>
#include <QtTest>
#include <QThread>

#include <algorithm>
#include <functional>

namespace {

constexpr int REFERENCE_GRID_SCALE = 32; /// Side of a grid square in voxels (GRID_SCALE of the program)
constexpr int RANDOM_CASES = 400;        /// Random cases compared with the reference

/// The data of one working slice
struct ReferenceSlice
{
    QList<QImage> images;
    QByteArray masks;
    QList<ComposerCurve> curves;
};

/// Everything a composer is given for one output slice
struct ReferenceCase
{
    ProjectGeometry geometry;
    ProjectOutputSettings output;
    QList<bool> activated;
    QList<ReferenceSlice> slices;
};

/**
 *
 * The reference: one part's voxels on one working slice, at working size, top row first. Written from the rules,
 * one pixel at a time.
 *
 **/
QByteArray referencePart(const ReferenceCase &testCase, const ReferenceSlice &slice, const ComposerPart &part)
{
    const int width = testCase.geometry.fwidth;
    const int height = testCase.geometry.fheight;
    QByteArray voxels(width * height, '\0');

    QList<bool> useMasks;
    for (int i = 0; i < 256; i++)
    {
        useMasks.append(part.masks.contains(i));
    }

    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            const int mask = static_cast<quint8>(slice.masks.at((height - 1 - y) * width + x));
            int winner = -1;
            int highest = 128;
            for (int segment = 0; segment < slice.images.count(); segment++)
            {
                if (!testCase.activated.at(segment))
                {
                    continue;
                }
                const int value = slice.images.at(segment).constScanLine(y)[x];
                if (value >= highest)
                {
                    highest = value;
                    winner = segment;
                }
            }
            if (useMasks.at(mask) && winner >= 0 && part.segments.contains(winner))
            {
                voxels[y * width + x] = static_cast<char>(255);
            }
        }
    }

    for (const ComposerCurve &curve : slice.curves)
    {
        const bool drawn = testCase.activated.at(curve.segment) && part.segments.contains(curve.segment);
        drawCurvePointsOutput(curve.points, curve.closed, curve.filled, width, height, reinterpret_cast<uchar *>(voxels.data()), useMasks, !drawn, slice.masks);
    }
    return voxels;
}

/// The reference: the output voxels of an object (after the border), top row first
QByteArray referenceVoxels(const ReferenceCase &testCase, const QList<ComposerPart> &parts)
{
    const int width = testCase.geometry.fwidth;
    const int height = testCase.geometry.fheight;
    const int xyDownsample = testCase.output.xyDownsample;
    const int zDownsample = testCase.output.zDownsample;
    const int outputWidth = width / xyDownsample;
    const int outputHeight = height / xyDownsample;

    // Each part apart, joined by OR
    QList<QByteArray> joined;
    for (int place = 0; place < zDownsample; place++)
    {
        QByteArray all(width * height, '\0');
        for (const ComposerPart &part : parts)
        {
            const QByteArray one = referencePart(testCase, testCase.slices.at(place), part);
            for (int i = 0; i < all.size(); i++)
            {
                if (one.at(i) != 0)
                {
                    all[i] = static_cast<char>(255);
                }
            }
        }
        joined.append(all);
    }

    QByteArray output(outputWidth * outputHeight, '\0');
    if (xyDownsample * zDownsample == 1)
    {
        output = joined.at(0);
    }
    else
    {
        const int needed = qMax(1, testCase.output.pixelSensitivity);
        for (int outputY = 0; outputY < outputHeight; outputY++)
        {
            for (int outputX = 0; outputX < outputWidth; outputX++)
            {
                int filled = 0;
                for (int place = 0; place < zDownsample; place++)
                {
                    for (int dy = 0; dy < xyDownsample; dy++)
                    {
                        for (int dx = 0; dx < xyDownsample; dx++)
                        {
                            if (joined.at(place).at((outputY * xyDownsample + dy) * width + outputX * xyDownsample + dx) != 0)
                            {
                                filled++;
                            }
                        }
                    }
                }
                if (filled >= needed)
                {
                    output[outputY * outputWidth + outputX] = static_cast<char>(255);
                }
            }
        }
    }

    // The border. One or two rows high: the rule names no row to keep apart from the blanked ones, and the
    // exporter before the composer blanked both rows of two
    if (outputHeight <= 2)
    {
        return QByteArray(outputWidth * outputHeight, '\0');
    }
    for (int x = 0; x < outputWidth; x++)
    {
        output[x] = 0;
    }
    for (int y = 1; y <= outputHeight - 3; y++)
    {
        output[y * outputWidth] = 0;
        output[y * outputWidth + outputWidth - 1] = 0;
    }
    for (int x = 0; x < outputWidth; x++)
    {
        output[(outputHeight - 2) * outputWidth + x] = 0;
    }
    return output;
}

/// The reference: the grid of @p voxels, or nothing if there are none
QByteArray referenceGrid(const QByteArray &voxels, int width, int height)
{
    const int gridWidth = width / REFERENCE_GRID_SCALE + 1;
    const int gridHeight = height / REFERENCE_GRID_SCALE + 1;
    QByteArray holds(gridWidth * gridHeight, '\0');
    bool any = false;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            if (voxels.at(y * width + x) != 0)
            {
                holds[(y / REFERENCE_GRID_SCALE) * gridWidth + x / REFERENCE_GRID_SCALE] = 1;
                any = true;
            }
        }
    }
    if (!any)
    {
        return QByteArray();
    }

    QByteArray grid(gridWidth * gridHeight, '\0');
    for (int gridY = 0; gridY < gridHeight; gridY++)
    {
        for (int gridX = 0; gridX < gridWidth; gridX++)
        {
            for (int dy = -1; dy <= 1; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nearX = gridX + dx;
                    const int nearY = gridY + dy;
                    if (nearX >= 0 && nearX < gridWidth && nearY >= 0 && nearY < gridHeight && holds.at(nearY * gridWidth + nearX) != 0)
                    {
                        grid[gridY * gridWidth + gridX] = static_cast<char>(255);
                    }
                }
            }
        }
    }
    return grid;
}

/// The reference: what compose() must give
ComposedSlice referenceCompose(const ReferenceCase &testCase, const QList<ComposerPart> &parts, int compressionLevel)
{
    const int outputWidth = testCase.geometry.fwidth / testCase.output.xyDownsample;
    const int outputHeight = testCase.geometry.fheight / testCase.output.xyDownsample;
    const QByteArray voxels = referenceVoxels(testCase, parts);
    ComposedSlice slice;
    slice.isMade = true;
    slice.grid = referenceGrid(voxels, outputWidth, outputHeight);
    if (!slice.grid.isEmpty())
    {
        slice.data = qCompress(voxels, compressionLevel);
    }
    return slice;
}

/// A grey value: mostly the values where ties and the 128 limit matter
int randomGrey(QRandomGenerator &random)
{
    static const int VALUES[] = {0, 0, 50, 127, 127, 128, 128, 128, 200, 255, 255};
    if (random.bounded(8) == 0)
    {
        return random.bounded(256);
    }
    return VALUES[random.bounded(static_cast<int>(sizeof(VALUES) / sizeof(VALUES[0])))];
}

/// A mask number, 255 among them
int randomMask(QRandomGenerator &random)
{
    static const int VALUES[] = {0, 0, 1, 2, 3, 255};
    return VALUES[random.bounded(6)];
}

/// A segment image; the unused bytes at the end of each row are filled too
QImage randomImage(QRandomGenerator &random, int width, int height)
{
    QImage image(width, height, QImage::Format_Indexed8);
    const int style = random.bounded(5);
    const int block = 2 + random.bounded(9);
    QList<int> blockValues;
    for (int i = 0; i < 4096; i++)
    {
        blockValues.append(randomGrey(random));
    }
    for (int y = 0; y < height; y++)
    {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < image.bytesPerLine(); x++)
        {
            int value = 0;
            if (x >= width)
            {
                value = 255;
            }
            else if (style == 0)
            {
                value = randomGrey(random);
            }
            else if (style == 1)
            {
                value = random.bounded(40) == 0 ? randomGrey(random) : 0;
            }
            else if (style == 2 || style == 3)
            {
                value = blockValues.at(((y / block) * 61 + x / block) % blockValues.count());
            }
            line[x] = static_cast<uchar>(value);
        }
    }
    return image;
}

QByteArray randomMasks(QRandomGenerator &random, int width, int height)
{
    QByteArray masks(width * height, '\0');
    const int style = random.bounded(4);
    const int block = 2 + random.bounded(9);
    const int single = randomMask(random);
    QList<int> blockValues;
    for (int i = 0; i < 4096; i++)
    {
        blockValues.append(randomMask(random));
    }
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            int value = single;
            if (style == 0)
            {
                value = randomMask(random);
            }
            else if (style == 1 || style == 2)
            {
                value = blockValues.at(((y / block) * 61 + x / block) % blockValues.count());
            }
            masks[y * width + x] = static_cast<char>(value);
        }
    }
    return masks;
}

/// A curve of a segment, some of it off the image
ComposerCurve randomCurve(QRandomGenerator &random, int width, int height, int segments)
{
    ComposerCurve curve;
    curve.segment = random.bounded(segments);
    curve.closed = random.bounded(2) == 0;
    curve.filled = random.bounded(2) == 0;
    const int count = random.bounded(9);
    for (int i = 0; i < count; i++)
    {
        curve.points.x.append(random.bounded(width + 20) - 10 + (random.bounded(2) == 0 ? 0.0 : 0.5));
        curve.points.y.append(random.bounded(height + 20) - 10 + (random.bounded(2) == 0 ? 0.0 : 0.25));
        curve.points.fixed.append('\0');
    }
    curve.points.count = count;
    return curve;
}

ReferenceSlice randomSlice(QRandomGenerator &random, const ReferenceCase &testCase)
{
    const int width = testCase.geometry.fwidth;
    const int height = testCase.geometry.fheight;
    ReferenceSlice slice;
    for (int i = 0; i < testCase.activated.count(); i++)
    {
        slice.images.append(randomImage(random, width, height));
    }
    slice.masks = randomMasks(random, width, height);
    const int curves = random.bounded(4);
    for (int i = 0; i < curves; i++)
    {
        slice.curves.append(randomCurve(random, width, height, testCase.activated.count()));
    }
    return slice;
}

ReferenceCase randomCase(QRandomGenerator &random)
{
    static const int WIDTHS[] = {5, 7, 13, 31, 32, 33, 37, 63, 64, 65, 70, 97, 131};
    static const int HEIGHTS[] = {3, 4, 5, 6, 9, 31, 32, 33, 40, 66, 97};
    ReferenceCase testCase;
    testCase.geometry.fwidth = WIDTHS[random.bounded(13)];
    testCase.geometry.fheight = HEIGHTS[random.bounded(11)];
    testCase.geometry.fwidth4 = ProjectGeometry::paddedWidth(testCase.geometry.fwidth);
    testCase.geometry.cwidth = testCase.geometry.fwidth;
    testCase.geometry.cheight = testCase.geometry.fheight;
    testCase.geometry.cwidth4 = testCase.geometry.fwidth4;
    testCase.geometry.colMonoScale = 1;

    testCase.output.xyDownsample = 1 + random.bounded(3);
    testCase.output.zDownsample = 1 + random.bounded(3);
    testCase.output.pixelSensitivity = random.bounded(6);
    testCase.output.firstOutputFile = 0;
    testCase.output.lastOutputFile = testCase.output.zDownsample - 1;

    const int segments = 1 + random.bounded(5);
    for (int i = 0; i < segments; i++)
    {
        testCase.activated.append(random.bounded(4) != 0);
    }
    for (int place = 0; place < testCase.output.zDownsample; place++)
    {
        testCase.slices.append(randomSlice(random, testCase));
    }
    return testCase;
}

/// What an object is made of: one to three parts
QList<ComposerPart> randomParts(QRandomGenerator &random, int segments)
{
    static const int MASKS[] = {0, 1, 2, 3, 255};
    QList<ComposerPart> parts;
    const int count = 1 + random.bounded(3);
    for (int i = 0; i < count; i++)
    {
        ComposerPart part;
        for (int mask : MASKS)
        {
            if (random.bounded(2) == 0)
            {
                part.masks.append(mask);
            }
        }
        for (int segment = 0; segment < segments; segment++)
        {
            if (random.bounded(2) == 0)
            {
                part.segments.append(segment);
            }
        }
        parts.append(part);
    }
    return parts;
}

SliceComposer composerFor(const ReferenceCase &testCase)
{
    SliceComposer composer(testCase.geometry, testCase.output, testCase.activated);
    for (int place = 0; place < testCase.slices.count(); place++)
    {
        const ReferenceSlice &slice = testCase.slices.at(place);
        composer.setWorkingSlice(place, slice.images, slice.masks, slice.curves);
    }
    return composer;
}

bool sameSlice(const ComposedSlice &first, const ComposedSlice &second)
{
    return first.isMade == second.isMade && first.data == second.data && first.grid == second.grid;
}

/// Where two slices differ, for a failure message
QString difference(const ComposedSlice &actual, const ComposedSlice &expected, int outputWidth)
{
    if (actual.isMade != expected.isMade)
    {
        return QStringLiteral("isMade %1, expected %2").arg(actual.isMade).arg(expected.isMade);
    }
    if (actual.data.isEmpty() != expected.data.isEmpty())
    {
        return QStringLiteral("data empty: %1, expected %2").arg(actual.data.isEmpty()).arg(expected.data.isEmpty());
    }
    if (actual.data.isEmpty())
    {
        return actual.grid.isEmpty() && expected.grid.isEmpty() ? QString() : QStringLiteral("a grid without data");
    }
    const QByteArray actualVoxels = qUncompress(actual.data);
    const QByteArray expectedVoxels = qUncompress(expected.data);
    if (actualVoxels.size() != expectedVoxels.size())
    {
        return QStringLiteral("%1 voxels, expected %2").arg(actualVoxels.size()).arg(expectedVoxels.size());
    }
    for (int i = 0; i < actualVoxels.size(); i++)
    {
        if (actualVoxels.at(i) != expectedVoxels.at(i))
        {
            return QStringLiteral("voxel x %1 y %2 is %3, expected %4").arg(i % outputWidth).arg(i / outputWidth)
                   .arg(static_cast<quint8>(actualVoxels.at(i))).arg(static_cast<quint8>(expectedVoxels.at(i)));
        }
    }
    if (actual.grid != expected.grid)
    {
        return QStringLiteral("grid ") + QString::fromLatin1(actual.grid.toHex()) + QStringLiteral(", expected ") + QString::fromLatin1(expected.grid.toHex());
    }
    if (actual.data != expected.data)
    {
        return QStringLiteral("same voxels, compressed differently");
    }
    return QString();
}

QString describe(const ReferenceCase &testCase, const QList<ComposerPart> &parts)
{
    QString text = QStringLiteral("%1 x %2, xy %3, z %4, sensitivity %5, %6 segments, parts:")
                   .arg(testCase.geometry.fwidth).arg(testCase.geometry.fheight).arg(testCase.output.xyDownsample)
                   .arg(testCase.output.zDownsample).arg(testCase.output.pixelSensitivity).arg(testCase.activated.count());
    for (const ComposerPart &part : parts)
    {
        text += QStringLiteral(" [masks");
        for (int mask : part.masks)
        {
            text += QStringLiteral(" %1").arg(mask);
        }
        text += QStringLiteral("; segments");
        for (int segment : part.segments)
        {
            text += QStringLiteral(" %1").arg(segment);
        }
        text += QStringLiteral("]");
    }
    int curves = 0;
    for (const ReferenceSlice &slice : testCase.slices)
    {
        curves += slice.curves.count();
    }
    text += QStringLiteral(", %1 curves").arg(curves);
    return text;
}

// ---------------------------------------------------------------------------------------------
// A project with output objects of every kind, for the OutputModel tests
// ---------------------------------------------------------------------------------------------

/// Places of the fixture's output objects in the project's list
enum FixtureObject
{
    OBJECT_A = 0,        /// Top level, shown, third in order
    GROUP_G = 1,         /// Top level group, first in order
    OBJECT_B = 2,        /// In G, after H
    GROUP_H = 3,         /// Group in G
    OBJECT_C = 4,        /// In H
    MERGED_M = 5,        /// Top level merged group, second in order
    OBJECT_D = 6,        /// In M, second
    OBJECT_E = 7,        /// In M, first
    OBJECT_F = 8,        /// In M, hidden
    HIDDEN_X = 9,        /// Top level, hidden
    EMPTY_MERGED = 10,   /// Shown merged group with nothing in it
    HIDDEN_GROUP = 11,   /// Hidden group
    OBJECT_I = 12,       /// Shown, in the hidden group
    EMPTY_GROUP = 13,    /// Shown group whose only member is hidden
    OBJECT_J = 14        /// Hidden, in EMPTY_GROUP
};

constexpr int FIXTURE_SEGMENTS = 5; /// The last is used by no object
constexpr int FIXTURE_MASKS = 4;    /// The last is used by no object
constexpr int FIXTURE_SLICES = 11;

OutputObject *addObject(Project &project, const QString &name, int parent, int listOrder, bool isGroup, const QList<int> &masks, const QList<int> &segments)
{
    OutputObject *object = new OutputObject(project, name);
    object->parent = parent;
    object->listOrder = listOrder;
    object->isGroup = isGroup;
    object->componentMasks = masks;
    object->componentSegments = segments;
    project.addOutputObject(object);
    project.setOutputObjectsCount(project.outputObjects().count());
    return object;
}

void buildProject(Project &project, int width = 40, int height = 36)
{
    ProjectGeometry geometry;
    geometry.fwidth = width;
    geometry.fheight = height;
    geometry.fwidth4 = ProjectGeometry::paddedWidth(width);
    geometry.cwidth = width;
    geometry.cheight = height;
    geometry.cwidth4 = geometry.fwidth4;
    geometry.colMonoScale = 1;
    project.setGeometry(geometry);

    ProjectSlices slices;
    for (int i = 0; i < FIXTURE_SLICES; i++)
    {
        slices.files.append(QStringLiteral("slice%1.png").arg(i));
        slices.stretches.append(1.5 * (i + 1));
    }
    slices.fullFiles = slices.files;
    slices.fullStretches = slices.stretches;
    slices.fileCount = FIXTURE_SLICES;
    slices.zsparsity = 1;
    project.setSlices(slices);
    project.setPixPerMM(10.0);
    project.setSlicePerMM(4.0);

    ProjectOutputSettings output;
    output.firstOutputFile = 1;
    output.lastOutputFile = 9;
    output.xyDownsample = 1;
    output.zDownsample = 2;
    output.pixelSensitivity = 1;
    output.mirroring = false;
    project.setOutputSettings(output);

    for (int i = 0; i < FIXTURE_MASKS; i++)
    {
        project.addMaskSetting(new Mask(project, QStringLiteral("mask %1").arg(i)));
    }
    for (int i = 0; i < FIXTURE_SEGMENTS; i++)
    {
        Segment *segment = new Segment(project, QStringLiteral("segment %1").arg(i));
        segment->activated = i != 2;
        project.addSegment(segment);
    }
    project.setSegmentCount(FIXTURE_SEGMENTS);

    addObject(project, QStringLiteral("A"), -1, 2, false, {0, 1}, {0});
    addObject(project, QStringLiteral("G"), -1, 0, true, {}, {});
    addObject(project, QStringLiteral("B"), GROUP_G, 1, false, {1}, {1});
    addObject(project, QStringLiteral("H"), GROUP_G, 0, true, {}, {});
    addObject(project, QStringLiteral("C"), GROUP_H, 0, false, {0}, {2});
    addObject(project, QStringLiteral("M"), -1, 1, true, {}, {})->merge = true;
    addObject(project, QStringLiteral("D"), MERGED_M, 1, false, {2}, {0, 1});
    addObject(project, QStringLiteral("E"), MERGED_M, 0, false, {0}, {3});
    addObject(project, QStringLiteral("F"), MERGED_M, 2, false, {1}, {2})->show = false;
    addObject(project, QStringLiteral("X"), -1, 3, false, {0}, {0})->show = false;
    addObject(project, QStringLiteral("EM"), -1, 4, true, {}, {})->merge = true;
    addObject(project, QStringLiteral("HG"), -1, 5, true, {}, {})->show = false;
    addObject(project, QStringLiteral("I"), HIDDEN_GROUP, 0, false, {0}, {0});
    addObject(project, QStringLiteral("EG"), -1, 6, true, {}, {});
    addObject(project, QStringLiteral("J"), EMPTY_GROUP, 0, false, {0}, {0})->show = false;

    project.outputObjects().at(MERGED_M)->resample = 50;
    project.outputObjects().at(OBJECT_A)->key = 'K';
    project.outputObjects().at(OBJECT_A)->colour[0] = 10;
    project.outputObjects().at(OBJECT_A)->colour[1] = 20;
    project.outputObjects().at(OBJECT_A)->colour[2] = 30;
    project.outputObjects().at(OBJECT_C)->colour[1] = 99;
}

/// A part with its lists sorted, so that parts compare whatever order they were listed in
ComposerPart sortedPart(QList<int> masks, QList<int> segments)
{
    std::sort(masks.begin(), masks.end());
    std::sort(segments.begin(), segments.end());
    ComposerPart part;
    part.masks = masks;
    part.segments = segments;
    return part;
}

/// The parts of an entry as text, in a fixed order
QString partsText(const QList<ComposerPart> &parts)
{
    QStringList texts;
    for (const ComposerPart &given : parts)
    {
        const ComposerPart part = sortedPart(given.masks, given.segments);
        QString text = QStringLiteral("m");
        for (int mask : part.masks)
        {
            text += QString::number(mask) + QLatin1Char(',');
        }
        text += QStringLiteral("s");
        for (int segment : part.segments)
        {
            text += QString::number(segment) + QLatin1Char(',');
        }
        texts.append(text);
    }
    texts.sort();
    return texts.join(QLatin1Char('|'));
}

}

/**
 *
 * Acceptance tests of SliceComposer and OutputModel, written from their headers and rules by someone other than
 * their author.
 *
 **/
class TestSliceComposer : public QObject
{
    Q_OBJECT

private slots:
    void referenceKnowsTheRules();
    void randomCasesMatchReference();
    void composeFromSeveralThreads();
    void composeOrderDoesNotMatter();
    void setWorkingSliceReplacesTheOld();

    void modelListsVisibleObjects();
    void modelIsEmptyWithNothingToExport();
    void modelSlicesMatchEachWay();
    void sameBuildOnlyWhenNothingThatMattersChanged();
    void keepActivationUsesTheEarlierSegments();
    void segmentCurvesAreCopied();
    void writtenFileReadsBack();
};

/**
 *
 * Hand-made cases with known answers: checks the reference itself, and the composer on the same.
 *
 **/
void TestSliceComposer::referenceKnowsTheRules()
{
    ReferenceCase testCase;
    testCase.geometry.fwidth = 6;
    testCase.geometry.fheight = 6;
    testCase.geometry.fwidth4 = 8;
    testCase.geometry.colMonoScale = 1;
    testCase.output.xyDownsample = 1;
    testCase.output.zDownsample = 1;
    testCase.output.pixelSensitivity = 3;
    testCase.activated = {true, true, false};

    ReferenceSlice slice;
    for (int i = 0; i < 3; i++)
    {
        QImage image(6, 6, QImage::Format_Indexed8);
        image.fill(0);
        slice.images.append(image);
    }
    slice.masks = QByteArray(36, '\0');
    // (1,1): segments 0 and 1 tie at 128: the last wins
    slice.images[0].scanLine(1)[1] = 128;
    slice.images[1].scanLine(1)[1] = 128;
    // (2,1): 127 is not enough
    slice.images[0].scanLine(1)[2] = 127;
    // (3,1): segment 2 is highest but off: segment 0 wins
    slice.images[0].scanLine(1)[3] = 200;
    slice.images[2].scanLine(1)[3] = 255;
    // (4,2): segment 0, but under mask 255 (image row 2 is mask row 3)
    slice.images[0].scanLine(2)[4] = 255;
    slice.masks[3 * 6 + 4] = static_cast<char>(255);
    // (2,2): segment 0, mask 0
    slice.images[0].scanLine(2)[2] = 255;
    // Rows 0, 4 and the sides of rows 1 to 3 go with the border; row 5 stays
    slice.images[0].scanLine(0)[2] = 255;
    slice.images[0].scanLine(4)[2] = 255;
    slice.images[0].scanLine(5)[0] = 255;
    slice.images[0].scanLine(3)[0] = 255;
    slice.images[0].scanLine(3)[5] = 255;
    testCase.slices.append(slice);

    ComposerPart segmentZero;
    segmentZero.masks = {0};
    segmentZero.segments = {0};
    ComposerPart segmentOne;
    segmentOne.masks = {0};
    segmentOne.segments = {1};
    ComposerPart underMask;
    underMask.masks = {255};
    underMask.segments = {0, 1, 2};

    auto filled = [&testCase](const QList<ComposerPart> &parts)
    {
        const QByteArray voxels = referenceVoxels(testCase, parts);
        QStringList places;
        for (int i = 0; i < voxels.size(); i++)
        {
            if (voxels.at(i) != 0)
            {
                places.append(QStringLiteral("%1,%2").arg(i % 6).arg(i / 6));
            }
        }
        return places.join(QLatin1Char(' '));
    };
    QCOMPARE(filled({segmentZero}), QStringLiteral("3,1 2,2 0,5"));
    QCOMPARE(filled({segmentOne}), QStringLiteral("1,1"));
    QCOMPARE(filled({underMask}), QStringLiteral("4,2"));
    QCOMPARE(filled({segmentOne, underMask}), QStringLiteral("1,1 4,2"));

    const SliceComposer composer = composerFor(testCase);
    QCOMPARE(composer.width(), 6);
    QCOMPARE(composer.height(), 6);
    const QList<QList<ComposerPart>> objects = {{segmentZero}, {segmentOne}, {underMask}, {segmentOne, underMask}};
    for (const QList<ComposerPart> &parts : objects)
    {
        const ComposedSlice expected = referenceCompose(testCase, parts, 9);
        const ComposedSlice actual = composer.compose(parts, 9);
        QVERIFY2(sameSlice(actual, expected), qPrintable(describe(testCase, parts) + QStringLiteral(": ") + difference(actual, expected, 6)));
        QCOMPARE(expected.grid, QByteArray(1, static_cast<char>(255)));
    }

    // Nothing in it: made, with no data and no grid
    ComposerPart nothing;
    nothing.masks = {7};
    nothing.segments = {0};
    const ComposedSlice empty = composer.compose({nothing}, 9);
    QVERIFY(empty.isMade);
    QVERIFY(empty.data.isEmpty());
    QVERIFY(empty.grid.isEmpty());
    const ComposedSlice noParts = composer.compose({}, 9);
    QVERIFY(noParts.isMade);
    QVERIFY(noParts.data.isEmpty());
    QVERIFY(noParts.grid.isEmpty());
}

void TestSliceComposer::randomCasesMatchReference()
{
    int filledSlices = 0;
    int emptySlices = 0;
    for (int seed = 1; seed <= RANDOM_CASES; seed++)
    {
        QRandomGenerator random(static_cast<quint32>(seed));
        const ReferenceCase testCase = randomCase(random);
        const SliceComposer composer = composerFor(testCase);
        QCOMPARE(composer.width(), testCase.geometry.fwidth / testCase.output.xyDownsample);
        QCOMPARE(composer.height(), testCase.geometry.fheight / testCase.output.xyDownsample);
        for (int object = 0; object < 3; object++)
        {
            const QList<ComposerPart> parts = randomParts(random, testCase.activated.count());
            static const int LEVELS[] = {9, 1, -1};
            const int level = LEVELS[random.bounded(3)];
            const ComposedSlice expected = referenceCompose(testCase, parts, level);
            const ComposedSlice actual = composer.compose(parts, level);
            if (!sameSlice(actual, expected))
            {
                QFAIL(qPrintable(QStringLiteral("seed %1 object %2: ").arg(seed).arg(object) + describe(testCase, parts) + QStringLiteral(": ")
                                 + difference(actual, expected, composer.width())));
            }
            if (expected.data.isEmpty())
            {
                emptySlices++;
            }
            else
            {
                filledSlices++;
            }
        }
    }
    // The cases must exercise both outcomes
    QVERIFY2(filledSlices > RANDOM_CASES, qPrintable(QString::number(filledSlices)));
    QVERIFY2(emptySlices > 20, qPrintable(QString::number(emptySlices)));
}

void TestSliceComposer::composeFromSeveralThreads()
{
    QRandomGenerator random(7001);
    ReferenceCase testCase = randomCase(random);
    while (testCase.geometry.fwidth < 60 || testCase.slices.at(0).curves.isEmpty())
    {
        testCase = randomCase(random);
    }
    const SliceComposer composer = composerFor(testCase);
    QList<QList<ComposerPart>> objects;
    QList<ComposedSlice> expected;
    for (int i = 0; i < 12; i++)
    {
        objects.append(randomParts(random, testCase.activated.count()));
        expected.append(referenceCompose(testCase, objects.last(), 9));
    }

    QAtomicInt wrong(0);
    QList<QThread *> threads;
    for (int t = 0; t < 8; t++)
    {
        threads.append(QThread::create([&composer, &objects, &expected, &wrong, t]()
        {
            for (int round = 0; round < 25; round++)
            {
                for (int i = 0; i < objects.count(); i++)
                {
                    const int object = (i + t) % objects.count();
                    if (!sameSlice(composer.compose(objects.at(object), 9), expected.at(object)))
                    {
                        wrong.fetchAndAddRelaxed(1);
                    }
                }
            }
        }));
    }
    for (QThread *thread : threads)
    {
        thread->start();
    }
    for (QThread *thread : threads)
    {
        QVERIFY(thread->wait(60000));
        delete thread;
    }
    QCOMPARE(wrong.loadRelaxed(), 0);

    // From the threads of the pool too, as an export of many objects does
    QList<int> places;
    for (int i = 0; i < 200; i++)
    {
        places.append(i % static_cast<int>(objects.count()));
    }
    QtConcurrent::blockingMap(places, [&composer, &objects, &expected, &wrong](int object)
    {
        if (!sameSlice(composer.compose(objects.at(object), 9), expected.at(object)))
        {
            wrong.fetchAndAddRelaxed(1);
        }
    });
    QCOMPARE(wrong.loadRelaxed(), 0);
}

void TestSliceComposer::composeOrderDoesNotMatter()
{
    for (int seed = 8001; seed < 8021; seed++)
    {
        QRandomGenerator random(static_cast<quint32>(seed));
        const ReferenceCase testCase = randomCase(random);
        const SliceComposer composer = composerFor(testCase);
        QList<QList<ComposerPart>> objects;
        QList<ComposedSlice> first;
        for (int i = 0; i < 5; i++)
        {
            objects.append(randomParts(random, testCase.activated.count()));
            first.append(composer.compose(objects.last(), 9));
        }
        // Backwards, then each twice running
        for (int i = 4; i >= 0; i--)
        {
            QVERIFY2(sameSlice(composer.compose(objects.at(i), 9), first.at(i)), qPrintable(QStringLiteral("seed %1").arg(seed)));
        }
        for (int i = 0; i < 5; i++)
        {
            QVERIFY(sameSlice(composer.compose(objects.at(i), 9), first.at(i)));
            QVERIFY(sameSlice(composer.compose(objects.at(i), 9), first.at(i)));
        }
        // A composer that has composed nothing before gives the same
        const SliceComposer fresh = composerFor(testCase);
        QVERIFY(sameSlice(fresh.compose(objects.at(3), 9), first.at(3)));
        // A copy too
        const SliceComposer copy = composer;
        QVERIFY(sameSlice(copy.compose(objects.at(2), 9), first.at(2)));
    }
}

void TestSliceComposer::setWorkingSliceReplacesTheOld()
{
    for (int seed = 9001; seed < 9041; seed++)
    {
        QRandomGenerator random(static_cast<quint32>(seed));
        ReferenceCase testCase = randomCase(random);
        SliceComposer composer = composerFor(testCase);
        const QList<ComposerPart> parts = randomParts(random, testCase.activated.count());
        composer.compose(parts, 9);

        // New data for one or all of the working slices; now and then with no curves and nothing in the images
        const bool blank = seed % 4 == 0;
        for (int place = 0; place < testCase.slices.count(); place++)
        {
            if (place > 0 && random.bounded(2) == 0)
            {
                continue;
            }
            ReferenceSlice slice = randomSlice(random, testCase);
            if (blank)
            {
                slice.curves.clear();
                for (QImage &image : slice.images)
                {
                    image.fill(0);
                }
            }
            testCase.slices[place] = slice;
            composer.setWorkingSlice(place, slice.images, slice.masks, slice.curves);
        }

        const ComposedSlice expected = referenceCompose(testCase, parts, 9);
        const ComposedSlice actual = composer.compose(parts, 9);
        QVERIFY2(sameSlice(actual, expected), qPrintable(QStringLiteral("seed %1: ").arg(seed) + describe(testCase, parts) + QStringLiteral(": ")
                                                         + difference(actual, expected, composer.width())));
        if (blank && testCase.slices.count() == 1)
        {
            QVERIFY(actual.data.isEmpty());
        }
    }
}

void TestSliceComposer::modelListsVisibleObjects()
{
    Project project;
    buildProject(project);
    const QList<OutputObject *> objects = project.outputObjects();
    const OutputModel model = OutputModel::fromProject(project);
    QVERIFY(!model.isEmpty());

    // G (group), H (group in G), C, B, M (merged: E and D), A
    const QList<int> expectedPlaces = {GROUP_G, GROUP_H, OBJECT_C, OBJECT_B, MERGED_M, OBJECT_A};
    const QList<int> expectedParents = {-1, 0, 1, 0, -1, -1};
    const QList<int> expectedObjects = {-1, -1, 0, 1, 2, 3};
    const QList<OutputModelEntry> entries = model.entries();
    QStringList names;
    for (const OutputModelEntry &entry : entries)
    {
        names.append(entry.name);
    }
    QCOMPARE(names.join(QLatin1Char(' ')), QStringLiteral("G H C B M A"));
    for (int i = 0; i < entries.count(); i++)
    {
        const OutputModelEntry &entry = entries.at(i);
        const OutputObject *object = objects.at(expectedPlaces.at(i));
        QCOMPARE(entry.id, object->id);
        QCOMPARE(entry.key, object->key);
        QCOMPARE(entry.colour[0], object->colour[0]);
        QCOMPARE(entry.colour[1], object->colour[1]);
        QCOMPARE(entry.colour[2], object->colour[2]);
        QCOMPARE(entry.isGroup, object->isGroup);
        QCOMPARE(entry.isMerged, object->isGroup && object->merge);
        QCOMPARE(entry.parent, expectedParents.at(i));
        QCOMPARE(entry.object, expectedObjects.at(i));
        if (entry.object >= 0)
        {
            QCOMPARE(entry.resample, object->resample);
        }
    }
    QCOMPARE(model.objectCount(), 4);
    for (int i = 0; i < model.objectCount(); i++)
    {
        QCOMPARE(model.object(i).object, i);
    }
    QCOMPARE(model.object(0).name, QStringLiteral("C"));
    QCOMPARE(model.object(2).name, QStringLiteral("M"));
    QCOMPARE(model.object(2).resample, 50);
    QCOMPARE(model.object(3).key, static_cast<uchar>('K'));

    QCOMPARE(partsText(model.object(0).parts), partsText({sortedPart({0}, {2})}));
    QCOMPARE(partsText(model.object(1).parts), partsText({sortedPart({1}, {1})}));
    QCOMPARE(partsText(model.object(2).parts), partsText({sortedPart({0}, {3}), sortedPart({2}, {0, 1})}));
    QCOMPARE(partsText(model.object(3).parts), partsText({sortedPart({0, 1}, {0})}));

    QCOMPARE(model.composer().width(), 40);
    QCOMPARE(model.composer().height(), 36);
}

void TestSliceComposer::modelIsEmptyWithNothingToExport()
{
    {
        Project project;
        buildProject(project);
        for (OutputObject *object : project.outputObjects())
        {
            if (object->parent == -1)
            {
                object->show = false;
            }
        }
        const OutputModel model = OutputModel::fromProject(project);
        QVERIFY(model.isEmpty());
        QCOMPARE(model.objectCount(), 0);
    }
    {
        // Only the empty groups shown
        Project project;
        buildProject(project);
        for (OutputObject *object : project.outputObjects())
        {
            if (!object->isGroup)
            {
                object->show = false;
            }
        }
        const OutputModel model = OutputModel::fromProject(project);
        QVERIFY(model.isEmpty());
        QCOMPARE(model.objectCount(), 0);
    }
    {
        // Two slices where an output slice needs three
        Project project;
        buildProject(project);
        ProjectOutputSettings output = project.outputSettings();
        output.firstOutputFile = 4;
        output.lastOutputFile = 5;
        output.zDownsample = 3;
        project.setOutputSettings(output);
        const OutputModel model = OutputModel::fromProject(project);
        QVERIFY(model.isEmpty());
    }
    {
        Project project;
        const OutputModel model = OutputModel::fromProject(project);
        QVERIFY(model.isEmpty());
        QCOMPARE(model.objectCount(), 0);
    }
}

void TestSliceComposer::modelSlicesMatchEachWay()
{
    for (int first = 0; first < 4; first++)
    {
        for (int last = first; last < FIXTURE_SLICES; last++)
        {
            for (int zDownsample = 1; zDownsample <= 4; zDownsample++)
            {
                for (int mirrored = 0; mirrored < 2; mirrored++)
                {
                    Project project;
                    buildProject(project);
                    ProjectOutputSettings output = project.outputSettings();
                    output.firstOutputFile = first;
                    output.lastOutputFile = last;
                    output.zDownsample = zDownsample;
                    output.mirroring = mirrored == 1;
                    project.setOutputSettings(output);
                    const OutputModel model = OutputModel::fromProject(project);
                    const QString what = QStringLiteral("first %1 last %2 z %3 mirrored %4").arg(first).arg(last).arg(zDownsample).arg(mirrored);

                    const int count = (last - first + 1) / zDownsample;
                    if (count == 0)
                    {
                        QVERIFY2(model.isEmpty(), qPrintable(what));
                        continue;
                    }
                    QVERIFY2(!model.isEmpty(), qPrintable(what));
                    QVERIFY2(model.sliceCount() == count, qPrintable(what + QStringLiteral(": sliceCount %1").arg(model.sliceCount())));

                    QList<QList<int>> usedBy;
                    for (int i = 0; i < FIXTURE_SLICES; i++)
                    {
                        usedBy.append(QList<int>());
                    }
                    for (int slice = 0; slice < count; slice++)
                    {
                        const int unmirrored = mirrored == 1 ? count - 1 - slice : slice;
                        QList<int> expected;
                        for (int i = 0; i < zDownsample; i++)
                        {
                            expected.append(first + unmirrored * zDownsample + i);
                            usedBy[expected.last()].append(slice);
                        }
                        QVERIFY2(model.workingSlicesOf(slice) == expected, qPrintable(what + QStringLiteral(": output slice %1").arg(slice)));
                    }
                    for (int workingSlice = 0; workingSlice < FIXTURE_SLICES; workingSlice++)
                    {
                        QList<int> actual = model.outputSlicesUsing(workingSlice);
                        std::sort(actual.begin(), actual.end());
                        QVERIFY2(actual == usedBy.at(workingSlice), qPrintable(what + QStringLiteral(": working slice %1").arg(workingSlice)));
                    }
                }
            }
        }
    }
}

void TestSliceComposer::sameBuildOnlyWhenNothingThatMattersChanged()
{
    struct Change
    {
        QString name;
        bool sameBuild;
        bool looksTheSame;
        std::function<void(Project &)> apply;
    };
    auto setOutput = [](Project &project, const std::function<void(ProjectOutputSettings &)> &change)
    {
        ProjectOutputSettings output = project.outputSettings();
        change(output);
        project.setOutputSettings(output);
    };

    QList<Change> changes;
    changes.append({QStringLiteral("nothing"), true, true, [](Project &) {}});
    changes.append({QStringLiteral("object's masks"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_A)->componentMasks = {0}; }});
    changes.append({QStringLiteral("object's segments"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_A)->componentSegments = {1}; }});
    changes.append({QStringLiteral("merged member's masks"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_D)->componentMasks = {1}; }});
    changes.append({QStringLiteral("merged member's segments"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_E)->componentSegments = {0}; }});
    changes.append({QStringLiteral("merged group no longer merged"), false, false, [](Project &project) { project.outputObjects().at(MERGED_M)->merge = false; }});
    changes.append({QStringLiteral("group merged"), false, false, [](Project &project) { project.outputObjects().at(GROUP_H)->merge = true; }});
    changes.append({QStringLiteral("object hidden"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_A)->show = false; }});
    changes.append({QStringLiteral("object shown"), false, false, [](Project &project) { project.outputObjects().at(HIDDEN_X)->show = true; }});
    changes.append({QStringLiteral("merged member shown"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_F)->show = true; }});
    changes.append({QStringLiteral("merged member hidden"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_D)->show = false; }});
    changes.append({QStringLiteral("order"), false, false, [](Project &project)
    {
        project.outputObjects().at(OBJECT_A)->listOrder = 1;
        project.outputObjects().at(MERGED_M)->listOrder = 2;
    }});
    changes.append({QStringLiteral("fidelity"), false, false, [](Project &project) { project.outputObjects().at(OBJECT_A)->resample = 30; }});
    changes.append({QStringLiteral("first slice"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.firstOutputFile = 3; }); }});
    changes.append({QStringLiteral("last slice"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.lastOutputFile = 7; }); }});
    changes.append({QStringLiteral("xy downsampling"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.xyDownsample = 2; }); }});
    changes.append({QStringLiteral("z downsampling"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.zDownsample = 1; }); }});
    changes.append({QStringLiteral("mirroring"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.mirroring = true; }); }});
    changes.append({QStringLiteral("pixel sensitivity"), false, false, [setOutput](Project &project) { setOutput(project, [](ProjectOutputSettings &output) { output.pixelSensitivity = 3; }); }});
    changes.append({QStringLiteral("segment removed"), false, false, [](Project &project)
    {
        Segment *segment = project.segments().last();
        project.removeSegment(segment);
        project.setSegmentCount(project.segments().count());
        delete segment;
    }});
    changes.append({QStringLiteral("mask removed"), false, false, [](Project &project)
    {
        Mask *mask = project.maskSettings().last();
        project.removeMaskSetting(mask);
        delete mask;
    }});
    changes.append({QStringLiteral("name"), true, false, [](Project &project) { project.outputObjects().at(OBJECT_A)->name = QStringLiteral("renamed"); }});
    changes.append({QStringLiteral("group name"), true, false, [](Project &project) { project.outputObjects().at(GROUP_G)->name = QStringLiteral("renamed"); }});
    changes.append({QStringLiteral("key"), true, false, [](Project &project) { project.outputObjects().at(OBJECT_B)->key = 'Q'; }});
    changes.append({QStringLiteral("colour"), true, false, [](Project &project) { project.outputObjects().at(OBJECT_C)->colour[2] = 7; }});
    changes.append({QStringLiteral("segment turned off"), true, true, [](Project &project) { project.segments().at(0)->activated = false; }});
    changes.append({QStringLiteral("segment turned on"), true, true, [](Project &project) { project.segments().at(2)->activated = true; }});
    changes.append({QStringLiteral("segment added"), true, true, [](Project &project)
    {
        project.addSegment(new Segment(project, QStringLiteral("new")));
        project.setSegmentCount(project.segments().count());
    }});

    for (const Change &change : changes)
    {
        Project project;
        buildProject(project);
        const OutputModel before = OutputModel::fromProject(project);
        QVERIFY(before.isSameBuildAs(before));
        QVERIFY(before.looksTheSame(before));
        change.apply(project);
        const OutputModel after = OutputModel::fromProject(project);
        QVERIFY2(after.isSameBuildAs(before) == change.sameBuild, qPrintable(change.name + QStringLiteral(": isSameBuildAs gave %1").arg(after.isSameBuildAs(before))));
        if (change.sameBuild)
        {
            QVERIFY2(after.looksTheSame(before) == change.looksTheSame, qPrintable(change.name + QStringLiteral(": looksTheSame gave %1").arg(after.looksTheSame(before))));
        }
    }
}

void TestSliceComposer::keepActivationUsesTheEarlierSegments()
{
    for (int newSegmentOn = 0; newSegmentOn < 2; newSegmentOn++)
    {
        Project project;
        buildProject(project, 37, 21);
        ProjectOutputSettings output = project.outputSettings();
        output.xyDownsample = 2;
        output.pixelSensitivity = 2;
        project.setOutputSettings(output);
        const OutputModel earlier = OutputModel::fromProject(project);

        // Segments 0 and 2 change; a sixth segment comes with its own state
        project.segments().at(0)->activated = false;
        project.segments().at(2)->activated = true;
        Segment *added = new Segment(project, QStringLiteral("new"));
        added->activated = newSegmentOn == 1;
        project.addSegment(added);
        project.setSegmentCount(project.segments().count());
        project.outputObjects().at(OBJECT_A)->name = QStringLiteral("renamed");

        ReferenceCase testCase;
        testCase.geometry = project.geometry();
        testCase.output = project.outputSettings();
        testCase.activated = {false, true, true, true, true, newSegmentOn == 1};
        QRandomGenerator random(static_cast<quint32>(4000 + newSegmentOn));
        for (int place = 0; place < output.zDownsample; place++)
        {
            testCase.slices.append(randomSlice(random, testCase));
        }
        const QList<QList<ComposerPart>> objects = {{sortedPart({0, 1, 2, 3}, {0})}, {sortedPart({0, 1, 2, 3}, {2})}, {sortedPart({0, 1, 2, 3}, {5, 1})},
                                                    {sortedPart({0, 1}, {0, 1, 2, 3, 4, 5})}};

        auto check = [&](const OutputModel &model, const QString &what)
        {
            SliceComposer composer = model.composer();
            for (int place = 0; place < testCase.slices.count(); place++)
            {
                composer.setWorkingSlice(place, testCase.slices.at(place).images, testCase.slices.at(place).masks, testCase.slices.at(place).curves);
            }
            for (const QList<ComposerPart> &parts : objects)
            {
                const ComposedSlice expected = referenceCompose(testCase, parts, 9);
                const ComposedSlice actual = composer.compose(parts, 9);
                QVERIFY2(sameSlice(actual, expected), qPrintable(what + QStringLiteral(": ") + describe(testCase, parts) + QStringLiteral(": ")
                                                                 + difference(actual, expected, composer.width())));
            }
        };

        // As the project is now
        OutputModel model = OutputModel::fromProject(project);
        check(model, QStringLiteral("own activation"));
        if (QTest::currentTestFailed())
        {
            return;
        }

        // With the earlier model's segments: 0 on and 2 off again, the new one as it is
        model.keepActivationOf(earlier);
        testCase.activated = {true, true, false, true, true, newSegmentOn == 1};
        check(model, QStringLiteral("kept activation"));
        if (QTest::currentTestFailed())
        {
            return;
        }
        QVERIFY(model.isSameBuildAs(earlier));
        QCOMPARE(model.object(3).name, QStringLiteral("renamed"));
    }
}

void TestSliceComposer::segmentCurvesAreCopied()
{
    Project project;
    buildProject(project);

    auto addCurve = [&project](int segment, int slice, int points, bool closed, bool filled)
    {
        Curve *curve = new Curve(project, QStringLiteral("curve"));
        curve->segment = segment;
        curve->closed = closed;
        curve->filled = filled;
        PointList *list = curve->splinePoints.at(slice);
        for (int i = 0; i < points; i++)
        {
            list->x.append(3.0 + i * 2.5);
            list->y.append(20.0 - i * 1.5 + segment);
            list->fixed.append('\0');
        }
        list->count = points;
        project.addCurve(curve);
        project.setCurveCount(project.curves().count());
        return curve;
    };
    addCurve(0, 3, 5, true, true);                         // No segment
    const Curve *second = addCurve(3, 3, 6, true, false);  // Segment 2, on the slice
    addCurve(2, 4, 5, false, false);                       // Segment 1, on another slice
    const Curve *fourth = addCurve(1, 3, 4, false, true);  // Segment 0, on the slice

    const QList<ComposerCurve> curves = segmentCurvesOnSlice(project, 3);
    QCOMPARE(curves.count(), 2);
    QCOMPARE(curves.at(0).segment, 2);
    QCOMPARE(curves.at(0).closed, true);
    QCOMPARE(curves.at(0).filled, false);
    QVERIFY(curves.at(0).points == *second->splinePoints.at(3));
    QCOMPARE(curves.at(1).segment, 0);
    QCOMPARE(curves.at(1).closed, false);
    QCOMPARE(curves.at(1).filled, true);
    QVERIFY(curves.at(1).points == *fourth->splinePoints.at(3));

    QCOMPARE(segmentCurvesOnSlice(project, 4).count(), 1);
    QCOMPARE(segmentCurvesOnSlice(project, 5).count(), 0);
}

/**
 *
 * write() read back by a parser of the SPV layout SPIERSedit has always written (version 6 on: header, key,
 * colour and fidelity tables, slice positions, each object's slices, then the list of entries).
 *
 **/
void TestSliceComposer::writtenFileReadsBack()
{
    for (int mirrored = 0; mirrored < 2; mirrored++)
    {
        Project project;
        buildProject(project, 70, 40);
        ProjectOutputSettings output = project.outputSettings();
        output.xyDownsample = 2;
        output.zDownsample = 1;
        output.firstOutputFile = 2;
        output.lastOutputFile = 8;
        output.mirroring = mirrored == 1;
        project.setOutputSettings(output);
        ProjectDisplaySettings display = project.displaySettings();
        display.skewDown = 0.25;
        display.skewLeft = -0.5;
        project.setDisplaySettings(display);
        const OutputModel model = OutputModel::fromProject(project);

        const int width = 35;
        const int height = 20;
        const int gridBytes = (width / REFERENCE_GRID_SCALE + 1) * (height / REFERENCE_GRID_SCALE + 1);
        QCOMPARE(model.sliceCount(), 7);
        QCOMPARE(model.objectCount(), 4);

        QRandomGenerator random(555);
        QList<QList<ComposedSlice>> slices;
        for (int object = 0; object < model.objectCount(); object++)
        {
            QList<ComposedSlice> objectSlices;
            for (int slice = 0; slice < model.sliceCount(); slice++)
            {
                ComposedSlice composed;
                composed.isMade = true;
                if (random.bounded(3) != 0)
                {
                    QByteArray voxels(width * height, '\0');
                    for (int i = 0; i < voxels.size(); i++)
                    {
                        voxels[i] = random.bounded(3) == 0 ? static_cast<char>(255) : '\0';
                    }
                    composed.data = qCompress(voxels, 9);
                    composed.grid = QByteArray(gridBytes, '\0');
                    for (int i = 0; i < gridBytes; i++)
                    {
                        composed.grid[i] = random.bounded(2) == 0 ? static_cast<char>(255) : '\0';
                    }
                }
                objectSlices.append(composed);
            }
            slices.append(objectSlices);
        }

        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        QVERIFY(model.write(buffer, slices));
        buffer.seek(0);

        QDataStream in(&buffer);
        in.setVersion(QDataStream::Qt_4_4);
        in.setByteOrder(QDataStream::LittleEndian);

        double marker = 0;
        int version = 0;
        double pixPerMM = 0;
        double slicePerMM = 0;
        double skewDown = 0;
        double skewLeft = 0;
        int fileWidth = 0;
        int fileHeight = 0;
        int fileSlices = 0;
        int fileObjects = 0;
        in >> marker >> version >> pixPerMM >> slicePerMM >> skewDown >> skewLeft >> fileWidth >> fileHeight >> fileSlices >> fileObjects;
        QCOMPARE(marker, -1.0);
        QVERIFY2(version >= 6, qPrintable(QString::number(version)));
        QCOMPARE(pixPerMM, 5.0);
        QCOMPARE(slicePerMM, 4.0);
        QCOMPARE(skewDown, 0.25);
        QCOMPARE(skewLeft, -0.5);
        QCOMPARE(fileWidth, width);
        QCOMPARE(fileHeight, height);
        QCOMPARE(fileSlices, model.sliceCount() + 2);
        QCOMPARE(fileObjects, model.objectCount());

        // Tables: 402 bytes each, the value of object n at byte 2n
        QByteArray keys(402, '\0');
        QByteArray colours(402 * 3, '\0');
        QByteArray resamples(402, '\0');
        QCOMPARE(in.readRawData(keys.data(), keys.size()), 402);
        QCOMPARE(in.readRawData(colours.data(), colours.size()), 402 * 3);
        QCOMPARE(in.readRawData(resamples.data(), resamples.size()), 402);
        QByteArray expectedKeys(402, '\0');
        QByteArray expectedColours(402 * 3, '\0');
        QByteArray expectedResamples(402, '\0');
        for (int object = 0; object < model.objectCount(); object++)
        {
            const OutputModelEntry &entry = model.object(object);
            expectedKeys[object * 2] = entry.key == OutputObject::NO_KEY ? 1 : static_cast<char>(entry.key);
            for (int i = 0; i < 3; i++)
            {
                expectedColours[object * 2 + 402 * i] = static_cast<char>(entry.colour[i]);
            }
            expectedResamples[object * 2] = static_cast<char>(entry.resample);
        }
        QCOMPARE(keys, expectedKeys);
        QCOMPARE(colours, expectedColours);
        QCOMPARE(resamples, expectedResamples);
        QCOMPARE(static_cast<quint8>(keys.at(6)), static_cast<quint8>('K'));
        QCOMPARE(static_cast<quint8>(resamples.at(4)), static_cast<quint8>(50));

        // Positions: 0, the slice before the first (0 if none), then each slice; mirrored: the same thicknesses backwards
        QList<double> positions;
        for (int i = 0; i < fileSlices; i++)
        {
            double position = -1;
            in >> position;
            positions.append(position);
        }
        QCOMPARE(in.status(), QDataStream::Ok);
        QCOMPARE(positions.at(0), 0.0);
        QCOMPARE(positions.at(1), 3.0);
        for (int i = 2; i < fileSlices; i++)
        {
            QCOMPARE(positions.at(i), 3.0 + 1.5 * (i - 1));
        }

        for (int object = 0; object < model.objectCount(); object++)
        {
            int count = -1;
            in >> count;
            QCOMPARE(count, model.sliceCount());
            for (int slice = 0; slice < count; slice++)
            {
                const ComposedSlice &composed = slices.at(object).at(slice);
                int size = 0;
                in >> size;
                if (composed.data.isEmpty())
                {
                    QCOMPARE(size, -1);
                    continue;
                }
                QCOMPARE(size, static_cast<int>(composed.data.size()) - 4);
                QByteArray data(size, '\0');
                QCOMPARE(in.readRawData(data.data(), size), size);
                QCOMPARE(data, composed.data.mid(4));
                QByteArray grid(gridBytes, '\0');
                QCOMPARE(in.readRawData(grid.data(), gridBytes), gridBytes);
                QCOMPARE(grid, composed.grid);
            }
            int triangles = -1;
            in >> triangles;
            QCOMPARE(triangles, 0);
        }

        // The entries
        const QList<OutputModelEntry> entries = model.entries();
        int listMarker = 0;
        int entryCount = 0;
        in >> listMarker >> entryCount;
        QCOMPARE(listMarker, 10000);
        QCOMPARE(entryCount, static_cast<int>(entries.count()));
        QCOMPARE(entryCount, 6);
        for (const OutputModelEntry &entry : entries)
        {
            int object = -2;
            in >> object;
            if (entry.object >= 0)
            {
                QCOMPARE(object, entry.object);
            }
        }
        for (const OutputModelEntry &entry : entries)
        {
            int parent = -2;
            in >> parent;
            QCOMPARE(parent, entry.parent);
        }
        for (const OutputModelEntry &entry : entries)
        {
            quint8 plainGroup = 9;
            in >> plainGroup;
            QCOMPARE(plainGroup, static_cast<quint8>(entry.isGroup && !entry.isMerged ? 1 : 0));
        }
        for (const OutputModelEntry &entry : entries)
        {
            quint8 group = 9;
            in >> group;
            QCOMPARE(group, static_cast<quint8>(entry.isGroup ? 1 : 0));
        }
        for (const OutputModelEntry &entry : entries)
        {
            quint8 key = 0;
            in >> key;
            QCOMPARE(key, static_cast<quint8>(entry.key == OutputObject::NO_KEY ? 1 : entry.key));
        }
        QStringList names;
        for (int i = 0; i < entryCount; i++)
        {
            int length = -1;
            in >> length;
            QVERIFY(length >= 0 && length < 100);
            QByteArray name(length, '\0');
            QCOMPARE(in.readRawData(name.data(), length), length);
            names.append(QString::fromLatin1(name));
        }
        QCOMPARE(names.join(QLatin1Char('|')), QStringLiteral("G|H|C|B|M|K - A"));
        QCOMPARE(in.status(), QDataStream::Ok);
        QVERIFY(in.atEnd());
    }
}

QTEST_GUILESS_MAIN(TestSliceComposer)

#include "tst_slicecomposer.moc"
