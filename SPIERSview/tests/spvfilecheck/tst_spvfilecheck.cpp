/**
 * @file
 * Header: Specification-based acceptance tests for SPV file structural checks.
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

#include "io/filenameinside.h"
#include "io/spvfilecheck.h"

#include <QBuffer>
#include <QByteArray>
#include <QDataStream>
#include <QFile>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <limits>

namespace {

/**
 *
 * Only specified invalid values are tested. In particular, totalObjects,
 * positions, indices and new-layout group links have no specified bounds.
 *
 **/
enum class FieldKind
{
    Version,
    Width,
    Height,
    Slices,
    Items,
    SpvCount,
    ObjectCount,
    ExtraGroups,
    Pieces,
    OldPieces,
    OldPieceSize,
    DataSize,
    MeshSize,
    Count,
    ListCount,
    ObjectNumber,
    InGroup,
    NameLength,
    StringBytes
};

struct Field
{
    FieldKind kind;
    qint64 offset;
    QString label;
    int limit;
};

struct Fixture
{
    QByteArray bytes;
    QList<Field> fields;
    qint64 requiredEnd = 0;
};

/**
 *
 * Independent fixture writer, with offsets captured before serialization.
 * Qt_4_4 writes floats as four bytes, including on Qt 6.
 * Payloads are opaque: structural validity does not require decompression.
 *
 **/
class FixtureWriter
{
public:
    FixtureWriter() : m_stream(&m_fixture.bytes, QIODevice::WriteOnly)
    {
        m_stream.setVersion(QDataStream::Qt_4_4);
        m_stream.setByteOrder(QDataStream::LittleEndian);
    }

    template<typename Value>
    void put(const Value &value)
    {
        m_stream << value;
    }

    void integer(FieldKind kind, qint32 value, const QString &label, int limit = 0)
    {
        m_fixture.fields.append({kind, m_stream.device()->pos(), label, limit});
        put(value);
    }

    void raw(int count)
    {
        const QByteArray bytes(count, char(0x5a));
        m_stream.writeRawData(bytes.constData(), count);
    }

    void string(const QString &value, const QString &label)
    {
        m_fixture.fields.append({FieldKind::StringBytes, m_stream.device()->pos(), label, 0});
        put(value);
    }

    void matrix()
    {
        for (int i = 0; i < 16; ++i)
        {
            put(float(i % 5 == 0 ? 1 : 0));
        }
    }

    void requiredEnd()
    {
        m_fixture.requiredEnd = m_stream.device()->pos();
    }

    Fixture finish() const
    {
        return m_fixture;
    }

private:
    Fixture m_fixture;
    QDataStream m_stream;
};

/**
 *
 * Old files exercise the implicit v1 header, explicit versions, piece grids,
 * empty pieces, merged objects, records, and optional names and group arrays.
 * The rich tail has one group whose object number is deliberately irrelevant.
 *
 **/
Fixture oldFixture(int version, bool rich, bool tail, int itemCount = 0)
{
    FixtureWriter writer;
    const int width = rich ? 33 : 1;
    const int height = rich ? 65 : 1;
    const int slices = rich ? 4 : 3;
    const int items = itemCount > 0 ? itemCount : (rich ? 3 : 1);
    const int grid = (width / 32 + 1) * (height / 32 + 1);
    writer.put(double(version == 1 ? 2 : -1));
    if (version != 1)
    {
        writer.integer(FieldKind::Version, version, QStringLiteral("version"));
        writer.put(double(2));
    }
    for (int i = 0; i < 3; ++i)
    {
        writer.put(double(1));
    }
    writer.integer(FieldKind::Width, width, QStringLiteral("width"));
    writer.integer(FieldKind::Height, height, QStringLiteral("height"));
    writer.integer(FieldKind::Slices, slices, QStringLiteral("slices"));
    writer.integer(FieldKind::Items, items, QStringLiteral("items"));
    writer.raw(402);
    writer.raw(1206);
    writer.raw(402);
    if (version > 1)
    {
        for (int i = 0; i < slices; ++i)
        {
            writer.put(double(i));
        }
    }
    for (int i = 0; i < items; ++i)
    {
        const QString label = QStringLiteral("item %1 ").arg(i);
        if (version > 4)
        {
            const int pieces = (rich ? 2 : 1) * (slices - 2);
            writer.integer(FieldKind::OldPieces, pieces, label + QStringLiteral("pieces"), slices - 2);
            for (int j = 0; j < pieces; ++j)
            {
                if (rich && j % 2 == 0)
                {
                    writer.put(qint32(-1));
                }
                else
                {
                    writer.integer(FieldKind::OldPieceSize, 1, label + QStringLiteral("piece %1 size").arg(j));
                    writer.raw(1);
                    if (version >= 1000)
                    {
                        writer.raw(grid);
                    }
                }
            }
        }
        else
        {
            writer.integer(FieldKind::DataSize, 1, label + QStringLiteral("size"));
            writer.raw(1);
        }
        if (version > 3)
        {
            const int count = rich ? 1 : 0;
            writer.integer(FieldKind::Count, count, label + QStringLiteral("count"));
            writer.raw(count * 48);
        }
    }
    writer.requiredEnd();
    if (tail)
    {
        const int listCount = items + 1;
        writer.put(qint32(10000));
        writer.integer(FieldKind::ListCount, listCount, QStringLiteral("listCount"), items);
        for (int i = 0; i < listCount; ++i)
        {
            if (i == items)
            {
                writer.put(std::numeric_limits<qint32>::min());
            }
            else
            {
                writer.integer(FieldKind::ObjectNumber, i, QStringLiteral("objectNumbers[%1]").arg(i), items);
            }
        }
        for (int i = 0; i < listCount; ++i)
        {
            writer.integer(FieldKind::InGroup, i == items ? -1 : items, QStringLiteral("inGroup[%1]").arg(i), listCount);
        }
        for (int i = 0; i < listCount; ++i)
        {
            writer.put(quint8(i == items));
        }
        for (int i = 0; i < listCount * 2; ++i)
        {
            writer.put(quint8(1));
        }
        for (int i = 0; i < listCount; ++i)
        {
            writer.integer(FieldKind::NameLength, 3, QStringLiteral("name[%1] length").arg(i));
            writer.raw(3);
        }
    }
    return writer.finish();
}

/**
 *
 * New files use the exact QDataStream encoding in the contract. Rich files
 * include Unicode strings, two SPVs where supported, groups, stored meshes,
 * ordinary merged pieces and a -3 object. No settings are required.
 *
 **/
Fixture newFixture(int version, bool rich, bool legacyMesh = false, bool noObjects = false)
{
    FixtureWriter writer;
    const int spvCount = rich && version > 6 ? 2 : 1;
    const int objectCount = noObjects ? 0 : (rich ? 3 : 1);
    const int width = rich ? 33 : 1;
    const int height = rich ? 65 : 1;
    const int slices = rich ? 4 : 3;
    const int grid = (width / 32 + 1) * (height / 32 + 1);
    writer.put(double(-1));
    writer.integer(FieldKind::Version, version, QStringLiteral("version"));
    if (version > 6)
    {
        writer.integer(FieldKind::SpvCount, spvCount, QStringLiteral("spvCount"));
        writer.put(qint32(spvCount * objectCount));
        writer.put(bool(true));
    }
    for (int i = 0; i < spvCount; ++i)
    {
        const QString prefix = QStringLiteral("spv %1 ").arg(i);
        if (version > 6)
        {
            writer.string(QStringLiteral("SPV \u03a9"), prefix + QStringLiteral("name"));
        }
        writer.integer(FieldKind::ObjectCount, objectCount, prefix + QStringLiteral("objectCount"));
        for (int j = 0; j < 4; ++j)
        {
            writer.put(double(1));
        }
        writer.integer(FieldKind::Width, width, prefix + QStringLiteral("width"));
        writer.integer(FieldKind::Height, height, prefix + QStringLiteral("height"));
        writer.integer(FieldKind::Slices, slices, prefix + QStringLiteral("slices"));
        writer.put(bool(true));
        if (version == 6)
        {
            writer.matrix();
        }
        for (int j = 0; j <= slices; ++j)
        {
            writer.put(double(j));
        }
        for (int j = 0; j < objectCount; ++j)
        {
            writer.string(QStringLiteral("Object \u03bb"), prefix + QStringLiteral("object %1 name").arg(j));
            writer.put(QChar(ushort('A' + j)));
            writer.put(quint8(10));
            writer.put(quint8(20));
            writer.put(quint8(30));
            writer.put(qint32(0));
            writer.put(bool(rich && j == 2));
            writer.put(qint32(rich && j < 2 ? 2 : -1));
            writer.put(qint32(j));
            writer.put(bool(true));
            for (int k = 0; k < 4; ++k)
            {
                writer.put(qint32(0));
            }
            if (version >= 7)
            {
                writer.matrix();
                writer.put(qint32(i * objectCount + j));
                writer.put(double(1));
            }
        }
        for (int j = 0; j < objectCount; ++j)
        {
            if (rich && j == 2)
            {
                continue;
            }
            const QString label = prefix + QStringLiteral("object %1 ").arg(j);
            if (rich && j == 1)
            {
                writer.put(qint32(-3));
                writer.integer(FieldKind::DataSize, 1, label + QStringLiteral("-3 size"));
                writer.raw(1);
            }
            else
            {
                const int pieces = (rich ? 2 : 1) * (slices - 2);
                writer.integer(FieldKind::Pieces, pieces, label + QStringLiteral("pieces"), slices - 2);
                for (int k = 0; k < pieces; ++k)
                {
                    writer.put(qint32(rich && k % 2 == 0 ? -1 : 0));
                    if (!rich || k % 2 != 0)
                    {
                        writer.raw(grid);
                        writer.integer(FieldKind::DataSize, 1, label + QStringLiteral("piece %1 size").arg(k));
                        writer.raw(1);
                    }
                }
            }
            writer.put(bool(legacyMesh || (rich && version >= 7)));
            if (version == 6 && legacyMesh)
            {
                writer.requiredEnd();
                return writer.finish();
            }
            if (rich && version >= 7)
            {
                writer.integer(FieldKind::MeshSize, 1, label + QStringLiteral("mesh size"));
                writer.raw(1);
            }
        }
    }
    if (version >= 8)
    {
        const int extraGroups = rich ? 2 : 0;
        writer.integer(FieldKind::ExtraGroups, extraGroups, QStringLiteral("extraGroups"));
        for (int i = 0; i < extraGroups; ++i)
        {
            writer.string(QStringLiteral("Group \u03b3"), QStringLiteral("extra group %1 name").arg(i));
            writer.put(QChar(ushort('G')));
            writer.put(bool(true));
            writer.put(qint32(-1));
            writer.put(qint32(i));
            writer.put(bool(true));
            writer.put(qint32(i));
        }
    }
    writer.requiredEnd();
    return writer.finish();
}

QList<int> versions()
{
    return {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 1000, 1010};
}

Fixture fixtureFor(int version, bool rich, bool tail = false)
{
    return version >= 6 && version < 1000 ? newFixture(version, rich) : oldFixture(version, rich, tail);
}

/**
 *
 * Mutation storage stays tiny even for INT_MAX advertised lengths/counts.
 * Every mutation changes exactly one recorded four-byte field.
 *
 **/
QByteArray changedInteger(const Fixture &fixture, const Field &field, qint32 value)
{
    QByteArray bytes = fixture.bytes;
    QDataStream stream(&bytes, QIODevice::ReadWrite);
    stream.setVersion(QDataStream::Qt_4_4);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.device()->seek(field.offset);
    stream << value;
    return bytes;
}

QList<qint32> badValues(const Field &field)
{
    const qint32 minimum = std::numeric_limits<qint32>::min();
    const qint32 maximum = std::numeric_limits<qint32>::max();
    switch (field.kind)
    {
    case FieldKind::Version:
        return {minimum, -1, 0};
    case FieldKind::Width:
    case FieldKind::Height:
        return {minimum, -1, 0, maximum};
    case FieldKind::Slices:
        return {minimum, -1, 0, 1, 2, maximum};
    case FieldKind::Items:
        return {minimum, -1, 0, 202, maximum};
    case FieldKind::SpvCount:
        return {minimum, -1, 0, maximum};
    case FieldKind::ObjectCount:
    case FieldKind::ExtraGroups:
    case FieldKind::Count:
        return {minimum, -1, maximum};
    case FieldKind::Pieces:
        return {minimum, -4, -2, -1, 0, field.limit - 1, field.limit + 1, maximum - 1, maximum};
    case FieldKind::OldPieces:
        return {minimum, -4, -3, -2, -1, 0, field.limit - 1, field.limit + 1, maximum - 1, maximum};
    case FieldKind::OldPieceSize:
        return {minimum, -3, -2, 0, maximum};
    case FieldKind::DataSize:
    case FieldKind::MeshSize:
        return {minimum, -3, -2, -1, 0, maximum};
    case FieldKind::ListCount:
        return {minimum, -1, 0, field.limit - 1, 202, maximum};
    case FieldKind::ObjectNumber:
        return {minimum, -1, field.limit, maximum};
    case FieldKind::InGroup:
        return {minimum, -2, field.limit, maximum};
    case FieldKind::NameLength:
        return {minimum, -1, 4096, maximum};
    case FieldKind::StringBytes:
        return {minimum, -2, maximum};
    }
    return {};
}

}

/**
 *
 * Black-box acceptance suite: no implementation details or diagnostic wording
 * are assumed. Generated files and truncated real-file copies are temporary.
 *
 **/
class SpvFileCheckTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void soundVariants();
    void requiredTruncations();
    void optionalSuffixes();
    void invalidFields();
    void missingFile();
    void realFiles();
    void vaxmlFileNamesStayInside_data();
    void vaxmlFileNamesStayInside();

private:
    void checkBytes(const QByteArray &bytes, bool sound, const QString &context);
    QTemporaryDir m_directory;
};

/**
 *
 * A single directory and reused pathname keep exhaustive truncation cheap.
 *
 **/
void SpvFileCheckTest::initTestCase()
{
    QVERIFY(m_directory.isValid());
}

void SpvFileCheckTest::checkBytes(const QByteArray &bytes, bool sound, const QString &context)
{
    QByteArray copy = bytes;
    QBuffer buffer(&copy);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    bool canOpenPart = true;
    const QString problem = spvFileProblem(buffer, &canOpenPart);
    if (sound) QVERIFY2(!canOpenPart, qPrintable(context)); // only for files that are cut short
    const QString message = context + QStringLiteral(": ") + (problem.isEmpty() ? QStringLiteral("unexpectedly accepted") : problem);
    QVERIFY2(problem.isEmpty() == sound, qPrintable(message));
}

/**
 *
 * Every requested version accepts minimal and rich files. Boundary item
 * counts, no objects, absent tails/settings, and the v6 mesh escape are sound.
 *
 **/
void SpvFileCheckTest::soundVariants()
{
    for (int version : versions())
    {
        for (bool rich : {false, true})
        {
            const Fixture fixture = fixtureFor(version, rich);
            checkBytes(fixture.bytes, true, QStringLiteral("sound v%1 rich=%2").arg(version).arg(rich));
            if (QTest::currentTestFailed())
            {
                return;
            }
        }
        if (version < 6 || version >= 1000)
        {
            checkBytes(oldFixture(version, true, true).bytes, true, QStringLiteral("tail v%1").arg(version));
            checkBytes(oldFixture(version, false, false, 201).bytes, true, QStringLiteral("201 items v%1").arg(version));
        }
        else
        {
            checkBytes(newFixture(version, false, false, true).bytes, true, QStringLiteral("zero objects v%1").arg(version));
        }
        if (QTest::currentTestFailed())
        {
            return;
        }
    }
    checkBytes(newFixture(6, true, true).bytes, true, QStringLiteral("v6 stops immediately at hasMesh"));
    checkBytes(oldFixture(std::numeric_limits<qint32>::max(), true, false).bytes, true, QStringLiteral("largest old version"));
    checkBytes(newFixture(999, true).bytes, true, QStringLiteral("last new-layout version"));
    checkBytes(oldFixture(1010, false, true, 200).bytes, true, QStringLiteral("201 tail entries"));

    // Zero and 4095-byte old names are valid boundary lengths, not errors.
    for (int version : {1, 5, 1000})
    {
        const Fixture fixture = oldFixture(version, true, true);
        for (const Field &field : fixture.fields)
        {
            if (field.kind != FieldKind::NameLength)
            {
                continue;
            }
            for (int length : {0, 4095})
            {
                QByteArray bytes = changedInteger(fixture, field, length);
                bytes.replace(field.offset + 4, 3, QByteArray(length, 'N'));
                checkBytes(bytes, true, QStringLiteral("v%1 valid name length %2").arg(version).arg(length));
            }
            break;
        }
    }
}

/**
 *
 * Every byte boundary before the required end fails, including empty files.
 * Both minimal and rich fixtures pin all branches, meshes and extra groups.
 * In memory: an antivirus program scans a file again after each cut.
 *
 **/
void SpvFileCheckTest::requiredTruncations()
{
    for (int version : versions())
    {
        for (bool rich : {false, true})
        {
            const Fixture fixture = fixtureFor(version, rich);
            QCOMPARE(fixture.requiredEnd, qint64(fixture.bytes.size()));
            bool isPartBefore = true;
            for (qint64 length = fixture.requiredEnd - 1; length >= 0; --length)
            {
                QByteArray bytes = fixture.bytes.left(length);
                QBuffer buffer(&bytes);
                QVERIFY(buffer.open(QIODevice::ReadOnly));
                bool canOpenPart = !isPartBefore;
                const QString problem = spvFileProblem(buffer, &canOpenPart);
                // Part of a file can be opened from some length on, and at every longer one, but never without the header
                QVERIFY(isPartBefore || !canOpenPart);
                if (length == fixture.requiredEnd - 1) QVERIFY(canOpenPart);
                if (length < 60) QVERIFY(!canOpenPart);
                isPartBefore = canOpenPart;
                QVERIFY2(!problem.isEmpty(), qPrintable(QStringLiteral("accepted v%1 rich=%2 prefix %3/%4")
                                                       .arg(version).arg(rich).arg(length).arg(fixture.requiredEnd)));
            }
        }
    }
}

/**
 *
 * Every prefix of a valid old tail is optional, even a partial marker/count,
 * array or name. Arbitrary new settings prefixes and unknown old suffixes
 * must also be ignored. Complete invalid tail fields are tested separately.
 *
 **/
void SpvFileCheckTest::optionalSuffixes()
{
    for (int version : versions())
    {
        const bool old = version < 6 || version >= 1000;
        const Fixture fixture = fixtureFor(version, true, old);
        if (old)
        {
            for (qint64 length = fixture.requiredEnd; length <= fixture.bytes.size(); ++length)
            {
                checkBytes(fixture.bytes.left(length), true, QStringLiteral("optional tail v%1 prefix %2").arg(version).arg(length));
                if (QTest::currentTestFailed())
                {
                    return;
                }
            }
        }
        const Fixture bare = fixtureFor(version, false);
        const QByteArray suffix = QByteArray::fromHex("efbeadde00ff0123456789abcdef");
        for (int length = 0; length <= suffix.size(); ++length)
        {
            checkBytes(bare.bytes + suffix.left(length), true, QStringLiteral("ignored suffix v%1 length %2").arg(version).arg(length));
            if (QTest::currentTestFailed())
            {
                return;
            }
        }
    }
}

/**
 *
 * Change each constrained field independently in an otherwise accepted rich
 * file. Extreme advertised sizes/counts must be rejected without allocating
 * the advertised storage. A size one byte past EOF tests the exact bound.
 *
 **/
void SpvFileCheckTest::invalidFields()
{
    for (int version : versions())
    {
        const Fixture fixture = fixtureFor(version, true, version < 6 || version >= 1000);
        checkBytes(fixture.bytes, true, QStringLiteral("mutation control v%1").arg(version));
        if (QTest::currentTestFailed())
        {
            return;
        }
        for (const Field &field : fixture.fields)
        {
            QList<qint32> values = badValues(field);
            if (field.kind == FieldKind::DataSize || field.kind == FieldKind::OldPieceSize || field.kind == FieldKind::MeshSize)
            {
                values.append(qint32(fixture.bytes.size() - field.offset - 4 + 1));
            }
            for (qint32 value : values)
            {
                checkBytes(changedInteger(fixture, field, value), false,
                           QStringLiteral("v%1 %2 at %3 = %4").arg(version).arg(field.label).arg(field.offset).arg(value));
                if (QTest::currentTestFailed())
                {
                    return;
                }
            }
        }
    }
}

/**
 *
 * Missing input is a reported problem, not a dialog or a crash.
 *
 **/
void SpvFileCheckTest::missingFile()
{
    const QString filename = m_directory.filePath(QStringLiteral("does-not-exist.spv"));
    QVERIFY(!QFile::exists(filename));
    QVERIFY(!spvFileProblem(filename).isEmpty());
}

/**
 *
 * Repository fixtures remain read-only. Their temporary half-length copies
 * must fail; QFINDTESTDATA supports source-tree and shadow-build execution.
 *
 **/
void SpvFileCheckTest::realFiles()
{
    const QStringList filenames = {
        QFINDTESTDATA("../data/old/Cube_100x100x100px_1pxTo1mm.spv"),
        QFINDTESTDATA("../data/old/Sphere_100x100x100px_1pxTo1mm.spv"),
        QFINDTESTDATA("../data/spv/shapes.spv"),
        QFINDTESTDATA("../data/spv/groups.spv"),
        QFINDTESTDATA("../data/spv/scaled.spv"),
        QFINDTESTDATA("../data/spv/segments.spv"),
        QFINDTESTDATA("../data/viewer/shapes_v11.spv"),
        QFINDTESTDATA("../data/viewer/groups_v11.spv"),
        QFINDTESTDATA("../data/viewer/groups_presurfaced.spv")
    };
    for (const QString &filename : filenames)
    {
        QVERIFY2(!filename.isEmpty(), "Required repository SPV fixture not found");
        QFile file(filename);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        const QByteArray bytes = file.readAll();
        QVERIFY(!bytes.isEmpty());
        checkBytes(bytes, true, filename);
        checkBytes(bytes.left(bytes.size() / 2), false, filename + QStringLiteral(" cut in half"));
        if (QTest::currentTestFailed())
        {
            return;
        }
    }
}

void SpvFileCheckTest::vaxmlFileNamesStayInside_data()
{
    QTest::addColumn<QString>("folder");
    QTest::addColumn<QString>("fileName");
    QTest::addColumn<bool>("inside");

    const QString folder = QStringLiteral("C:/models/fossil");
    QTest::newRow("plain") << folder << QStringLiteral("mesh.stl") << true;
    QTest::newRow("below") << folder << QStringLiteral("model_stl/1-Blobs.stl") << true;
    QTest::newRow("backslashes") << folder << QStringLiteral("model_stl\\1-Blobs.stl") << true;
    QTest::newRow("down and back") << folder << QStringLiteral("model_stl/../mesh.stl") << true;
    QTest::newRow("dot") << folder << QStringLiteral("./mesh.stl") << true;
    QTest::newRow("folder ends in slash") << QStringLiteral("C:/models/fossil/") << QStringLiteral("mesh.stl") << true;
    QTest::newRow("native folder") << QStringLiteral("C:\\models\\fossil") << QStringLiteral("mesh.stl") << true;
    QTest::newRow("up") << folder << QStringLiteral("../outside.stl") << false;
    QTest::newRow("up with backslash") << folder << QStringLiteral("..\\outside.stl") << false;
    QTest::newRow("down then up twice") << folder << QStringLiteral("model_stl/../../outside.stl") << false;
    QTest::newRow("up into a look-alike") << folder << QStringLiteral("../fossil2/mesh.stl") << false;
    QTest::newRow("the folder itself") << folder << QStringLiteral(".") << false;
    QTest::newRow("empty") << folder << QString() << false;
    QTest::newRow("root") << folder << QStringLiteral("/etc/passwd") << false;
    QTest::newRow("root backslash") << folder << QStringLiteral("\\Windows\\win.ini") << false;
    QTest::newRow("drive") << folder << QStringLiteral("C:/Windows/win.ini") << false;
    QTest::newRow("drive relative") << folder << QStringLiteral("D:mesh.stl") << false;
    QTest::newRow("network share") << folder << QStringLiteral("\\\\server\\share\\mesh.stl") << false;
    QTest::newRow("stream") << folder << QStringLiteral("mesh.stl:hidden") << false;
}

void SpvFileCheckTest::vaxmlFileNamesStayInside()
{
    QFETCH(QString, folder);
    QFETCH(QString, fileName);
    QFETCH(bool, inside);
    QCOMPARE(isFileNameInsideFolder(folder, fileName), inside);
}

QTEST_GUILESS_MAIN(SpvFileCheckTest)

#include "tst_spvfilecheck.moc"
