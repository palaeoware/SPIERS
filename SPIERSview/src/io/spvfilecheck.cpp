/**
 * @file
 * Header: SPV File Check
 *
 * All SPIERSview code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERSview code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "io/spvfilecheck.h"

#include <QDataStream>
#include <QFile>
#include <QList>

#include <limits>

namespace {

const int FIRST_NEW_LAYOUT_VERSION = 6;     /// Versions 6 to 999 are written by SPIERSview, the others by SPIERSedit or older programs
const int FIRST_EDIT_VERSION = 1000;        /// Versions 1000 and above: the old layout, with a grid for each slice
const int GRID_SQUARE = 32;                 /// GRID_SQUARE in globals.h, which this file leaves out as it needs Qt GUI
const int KEY_AND_COLOUR_BYTES = 2010;      /// Old layout: keys, colours and fidelities of 201 objects
const int MAX_OLD_LAYOUT_OBJECTS = 201;     /// Old layout: what those arrays, and SPVReader's, hold
const int MAX_OLD_LAYOUT_NAME = 4095;       /// Old layout: SPVReader's name buffer, less the end marker
const int OLD_LAYOUT_LIST_MARKER = 10000;   /// Old layout: comes before the object list
const int SPLINE_TRIANGLE_BYTES = 48;       /// Old layout: six doubles
const int WHOLE_VOLUME_MARKER = -3;         /// New layout: all slices compressed as one piece

/**
 *
 * Walks through one SPV file. Each function returns false, with m_problem set,
 * as soon as something is wrong.
 *
 **/
class SpvWalker
{
public:
    explicit SpvWalker(QIODevice &device);

    QString check();
    bool canOpenPart() const;

private:
    bool checkOldLayout(int version);
    bool checkOldLayoutPieces(int version);
    bool checkOldLayoutList(int items);
    bool checkNewLayout(int version);
    bool checkNewLayoutPiece(int version, bool isLast);
    bool checkNewLayoutData(int version);
    bool checkDimensions();
    bool checkPieceCount(int pieces);
    bool checkWholeVolume();
    bool endsTooEarly();
    bool impossible(const QString &what);
    bool isWholeSoFar();
    bool skip(qint64 bytes);
    bool skipSized(const QString &what);
    template <typename T> bool read(T &value);

    QIODevice &m_device;
    QDataStream m_in;
    QString m_problem;
    bool m_isInLastData = false; /// Everything SPVReader needs before the slices has been read
    bool m_isTooShort = false;
    bool m_storedMeshInOldestVersion = false;
    int m_gridSize = 0;
    int m_height = 0;
    int m_slices = 0;
    int m_width = 0;
};

SpvWalker::SpvWalker(QIODevice &device)
    : m_device(device)
{
}

QString SpvWalker::check()
{
    m_in.setDevice(&m_device);
    m_in.setByteOrder(QDataStream::LittleEndian);
    m_in.setVersion(QDataStream::Qt_4_4);

    // The first version had no version number: a negative first value says that one follows
    double first = 0;
    int version = 1;
    if (!read(first)) return m_problem;
    if (first < 0)
    {
        if (!read(version)) return m_problem;
        if (version < 1)
        {
            impossible(QStringLiteral("its version"));
            return m_problem;
        }
    }

    if (version >= FIRST_NEW_LAYOUT_VERSION && version < FIRST_EDIT_VERSION)
        checkNewLayout(version);
    else if (first >= 0 || skip(sizeof(double))) // pixels per mm, already read in a file with no version
        checkOldLayout(version);

    return m_problem;
}

bool SpvWalker::canOpenPart() const
{
    return m_isTooShort && m_isInLastData;
}

/**
 *
 * Versions 1 to 5, and 1000 and above (SPVReader::version5Below())
 *
 **/
bool SpvWalker::checkOldLayout(int version)
{
    int items = 0;
    if (!skip(3 * sizeof(double))) return false;
    if (!read(m_width) || !read(m_height) || !read(m_slices) || !read(items)) return false;
    if (!checkDimensions()) return false;
    if (items < 1 || items > MAX_OLD_LAYOUT_OBJECTS) return impossible(QStringLiteral("the number of objects"));
    if (!skip(KEY_AND_COLOUR_BYTES)) return false;
    if (version > 1 && !skip(static_cast<qint64>(m_slices) * static_cast<qint64>(sizeof(double)))) return false;

    if (version <= 4 && !checkWholeVolume()) return false;
    m_isInLastData = true;
    for (int i = 0; i < items; i++)
    {
        if (version > 4)
        {
            if (!checkOldLayoutPieces(version)) return false;
        }
        else if (!skipSized(QStringLiteral("the size of an object")))
            return false;

        if (version > 3)
        {
            int triangles = 0;
            if (!read(triangles)) return false;
            if (triangles < 0) return impossible(QStringLiteral("the number of spline triangles"));
            if (!skip(static_cast<qint64>(triangles) * SPLINE_TRIANGLE_BYTES)) return false;
        }
    }

    return checkOldLayoutList(items);
}

bool SpvWalker::checkOldLayoutPieces(int version)
{
    int pieces = 0;
    if (!read(pieces) || !checkPieceCount(pieces)) return false;

    for (int i = 0; i < pieces; i++)
    {
        int size = 0;
        if (!read(size)) return false;
        if (size == -1) continue; // an empty slice
        if (size < 1) return impossible(QStringLiteral("the size of a slice"));
        if (!skip(size)) return false;
        if (version >= FIRST_EDIT_VERSION && !skip(m_gridSize)) return false;
    }
    return true;
}

/**
 *
 * The names and groups after the model. SPVReader copes with a list that is
 * missing or cut short, so only values that would send it outside its arrays
 * are a problem.
 *
 **/
bool SpvWalker::checkOldLayoutList(int items)
{
    int marker = 0;
    int listCount = 0;
    m_in >> marker;
    if (!isWholeSoFar() || marker != OLD_LAYOUT_LIST_MARKER) return true;
    m_in >> listCount;
    if (!isWholeSoFar()) return true;
    if (listCount < items || listCount > MAX_OLD_LAYOUT_OBJECTS) return impossible(QStringLiteral("the length of its object list"));

    QList<int> objectNumbers(listCount);
    QList<int> inGroup(listCount);
    QList<quint8> isGroup(listCount);
    for (int &number : objectNumbers) m_in >> number;
    for (int &group : inGroup) m_in >> group;
    for (quint8 &flag : isGroup) m_in >> flag;
    if (!isWholeSoFar()) return true;
    if (m_device.size() - m_device.pos() < 2 * listCount) return true; // whether each group is shown, and the keys
    m_device.seek(m_device.pos() + 2 * listCount);

    int groups = 0;
    for (int i = 0; i < listCount; i++)
    {
        if (isGroup[i]) groups++;
        else if (objectNumbers[i] < 0 || objectNumbers[i] >= items) return impossible(QStringLiteral("an object's number"));
        if (inGroup[i] < -1 || inGroup[i] >= listCount) return impossible(QStringLiteral("an object's group"));
    }
    if (items + groups > listCount) return impossible(QStringLiteral("the number of groups"));

    for (int i = 0; i < listCount; i++)
    {
        int length = 0;
        m_in >> length;
        if (!isWholeSoFar()) return true;
        if (length < 0 || length > MAX_OLD_LAYOUT_NAME) return impossible(QStringLiteral("the length of a name"));
        if (length == 0) return true; // SPVReader stops reading here
        if (m_device.size() - m_device.pos() < length) return true;
        m_device.seek(m_device.pos() + length);
    }
    return true;
}

/**
 *
 * Versions 6 to 999 (SPVReader::version6Plus())
 *
 **/
bool SpvWalker::checkNewLayout(int version)
{
    int pieceCount = 1;
    if (version > FIRST_NEW_LAYOUT_VERSION)
    {
        int totalObjects = 0;
        bool saveMemory = false;
        if (!read(pieceCount) || !read(totalObjects) || !read(saveMemory)) return false;
        if (pieceCount < 1) return impossible(QStringLiteral("the number of pieces"));
    }

    for (int i = 0; i < pieceCount; i++)
    {
        if (!checkNewLayoutPiece(version, i == pieceCount - 1)) return false;
        if (version == FIRST_NEW_LAYOUT_VERSION) return true; // no groups of their own to follow
    }

    if (version < 8) return true;

    int extraGroups = 0;
    if (!read(extraGroups)) return false;
    if (extraGroups < 0) return impossible(QStringLiteral("the number of groups"));
    for (int i = 0; i < extraGroups; i++)
    {
        QString name;
        QChar key;
        bool flag = false;
        int number = 0;
        m_in >> name >> key >> flag >> number >> number >> flag >> number;
        if (!isWholeSoFar()) return endsTooEarly();
    }
    return true;
}

bool SpvWalker::checkNewLayoutPiece(int version, bool isLast)
{
    QString name;
    int objectCount = 0;
    if (version > FIRST_NEW_LAYOUT_VERSION && !read(name)) return false;
    if (!read(objectCount)) return false;
    if (objectCount < 0) return impossible(QStringLiteral("the number of objects"));
    if (!skip(4 * sizeof(double))) return false;
    if (!read(m_width) || !read(m_height) || !read(m_slices)) return false;
    if (!checkDimensions()) return false;
    if (!skip(1)) return false; // whether it is mirrored
    if (version == FIRST_NEW_LAYOUT_VERSION && !skip(16 * sizeof(float))) return false;
    if (!skip((static_cast<qint64>(m_slices) + 1) * static_cast<qint64>(sizeof(double)))) return false;

    // Read each object's settings before keeping anything for it, so a wrong count costs no memory
    QList<bool> isGroup;
    for (int i = 0; i < objectCount; i++)
    {
        bool group = false;
        if (!read(name)) return false;
        if (!skip(sizeof(quint16) + 3 + sizeof(int))) return false; // key, colour, transparency
        if (!read(group)) return false;
        if (!skip(2 * sizeof(int) + 1 + 4 * sizeof(int))) return false; // group, position, visible, the filters
        if (version > FIRST_NEW_LAYOUT_VERSION && !skip(16 * sizeof(float) + sizeof(int) + sizeof(double))) return false; // matrix, index, scale
        isGroup.append(group);
    }

    m_isInLastData = isLast;
    for (const bool group : std::as_const(isGroup))
    {
        if (!group && !checkNewLayoutData(version)) return false;
        if (!group && version == FIRST_NEW_LAYOUT_VERSION && m_storedMeshInOldestVersion) return true;
    }
    return true;
}

/**
 *
 * One object's slices and, in a presurfaced file, its mesh
 *
 **/
bool SpvWalker::checkNewLayoutData(int version)
{
    int pieces = 0;
    if (!read(pieces)) return false;
    if (pieces == WHOLE_VOLUME_MARKER)
    {
        if (!checkWholeVolume() || !skipSized(QStringLiteral("the size of an object"))) return false;
    }
    else
    {
        if (!checkPieceCount(pieces)) return false;
        for (int i = 0; i < pieces; i++)
        {
            int emptyFlag = 0;
            if (!read(emptyFlag)) return false;
            if (emptyFlag == -1) continue;
            if (!skip(m_gridSize) || !skipSized(QStringLiteral("the size of a slice"))) return false;
        }
    }

    bool hasMesh = false;
    if (!read(hasMesh)) return false;
    if (!hasMesh) return true;
    if (version == FIRST_NEW_LAYOUT_VERSION)
    {
        m_storedMeshInOldestVersion = true; // SPVReader cannot read these and says so
        return true;
    }
    return skipSized(QStringLiteral("the size of a stored surface"));
}

bool SpvWalker::checkDimensions()
{
    if (m_width < 1 || m_height < 1 || static_cast<qint64>(m_width) * m_height > std::numeric_limits<int>::max())
        return impossible(QStringLiteral("the size of its slices"));
    if (m_slices < 3) return impossible(QStringLiteral("the number of slices")); // two are blank ends
    m_gridSize = (m_width / GRID_SQUARE + 1) * (m_height / GRID_SQUARE + 1);
    return true;
}

/**
 *
 * An object has a piece for each slice but the blank ends, or several rounds
 * of them when it was merged from several objects.
 *
 **/
bool SpvWalker::checkPieceCount(int pieces)
{
    if (pieces < m_slices - 2 || pieces % (m_slices - 2) != 0) return impossible(QStringLiteral("an object's number of slices"));
    return true;
}

/**
 *
 * Objects not stored slice by slice are unpacked into one array, whose size
 * SPVReader holds as an int
 *
 **/
bool SpvWalker::checkWholeVolume()
{
    if (static_cast<qint64>(m_width) * m_height > std::numeric_limits<int>::max() / m_slices) return impossible(QStringLiteral("the size of its volume"));
    return true;
}

bool SpvWalker::endsTooEarly()
{
    m_isTooShort = true;
    m_problem = QStringLiteral("The file ends too early, so part of the model is missing. It may be an incomplete copy or download.");
    return false;
}

bool SpvWalker::impossible(const QString &what)
{
    m_problem = QStringLiteral("The file is damaged, or is not an SPV file: it gives an impossible value for %1.").arg(what);
    return false;
}

bool SpvWalker::isWholeSoFar()
{
    return m_in.status() == QDataStream::Ok;
}

/**
 *
 * Moves over data that need not be read, checking that it is there
 *
 **/
bool SpvWalker::skip(qint64 bytes)
{
    if (bytes > m_device.size() - m_device.pos()) return endsTooEarly();
    return m_device.seek(m_device.pos() + bytes);
}

/**
 *
 * Moves over data that comes after its size
 *
 **/
bool SpvWalker::skipSized(const QString &what)
{
    int size = 0;
    if (!read(size)) return false;
    if (size < 1) return impossible(what);
    return skip(size);
}

template <typename T> bool SpvWalker::read(T &value)
{
    m_in >> value;
    if (isWholeSoFar()) return true;
    return endsTooEarly();
}

}

QString spvFileProblem(const QString &filename, bool *canOpenPart)
{
    if (canOpenPart) *canOpenPart = false;
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) return QStringLiteral("The file could not be opened: %1.").arg(file.errorString());
    return spvFileProblem(file, canOpenPart);
}

QString spvFileProblem(QIODevice &device, bool *canOpenPart)
{
    SpvWalker walker(device);
    const QString problem = walker.check();
    if (canOpenPart) *canOpenPart = walker.canOpenPart();
    return problem;
}
