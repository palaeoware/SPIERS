/**
 * @file
 * Header: What an SPV export of a project holds, as values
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
#include "app/globals.h"
#include "project/curve.h"
#include "project/mask.h"
#include "project/outputobject.h"
#include "project/segment.h"

#include <QDataStream>
#include <QIODevice>

#include <algorithm>

namespace {

/// The visible members of group @p parent (-1: the top level) in list order
QList<int> visibleMembers(const QList<OutputObject *> &objects, int parent)
{
    QList<int> members;
    for (int i = 0; i < objects.count(); i++) if (objects.at(i)->parent == parent && objects.at(i)->show) members.append(i);
    std::stable_sort(members.begin(), members.end(), [&objects](int first, int second)
    {
        return objects.at(first)->listOrder < objects.at(second)->listOrder;
    });
    return members;
}

/// What the visible objects inside group @p group are made of, groups within it included
QList<ComposerPart> partsOfGroup(const QList<OutputObject *> &objects, int group)
{
    QList<ComposerPart> parts;
    for (int member : visibleMembers(objects, group))
    {
        if (objects.at(member)->isGroup) parts += partsOfGroup(objects, member);
        else parts.append(ComposerPart{objects.at(member)->componentMasks, objects.at(member)->componentSegments});
    }
    return parts;
}

/// Adds the visible members of group @p group, whose own entry is @p parentEntry, to @p entries
void addEntries(const QList<OutputObject *> &objects, int group, int parentEntry, QList<OutputModelEntry> *entries, QList<int> *objectEntries)
{
    for (int member : visibleMembers(objects, group))
    {
        const OutputObject *object = objects.at(member);
        OutputModelEntry entry;
        entry.id = object->id;
        entry.name = object->name;
        entry.key = object->key;
        std::copy(object->colour, object->colour + 3, entry.colour);
        entry.resample = object->resample;
        entry.isGroup = object->isGroup;
        entry.isMerged = object->isGroup && object->merge;
        entry.parent = parentEntry;
        if (object->isGroup)
        {
            const QList<ComposerPart> parts = partsOfGroup(objects, member);
            if (parts.isEmpty()) continue; // nothing in it to show
            if (entry.isMerged) entry.parts = parts;
        }
        else
        {
            entry.parts.append(ComposerPart{object->componentMasks, object->componentSegments});
        }

        const int place = static_cast<int>(entries->count());
        if (!entry.parts.isEmpty())
        {
            entry.object = static_cast<int>(objectEntries->count());
            objectEntries->append(place);
        }
        entries->append(entry);
        if (object->isGroup && !object->merge) addEntries(objects, member, place, entries, objectEntries);
    }
}

/// Turns the slice positions round for a mirrored stack, keeping each gap with its slices
void reversePositions(QList<double> *positions)
{
    const int last = static_cast<int>(positions->count()) - 1;
    QList<double> gaps(positions->count());
    for (int i = 2; i <= last; i++) gaps[i] = positions->at(i) - positions->at(i - 1);
    for (int i = 2; i <= last; i++) (*positions)[i] = positions->at(i - 1) + gaps.at(last - (i - 2));
}

}

OutputModel OutputModel::fromProject(Project &project)
{
    OutputModel model;
    model.m_geometry = project.geometry();
    model.m_output = project.outputSettings();
    model.m_slices = project.slices();
    model.m_pixPerMM = project.pixPerMM();
    model.m_slicePerMM = project.slicePerMM();
    model.m_skewDown = project.displaySettings().skewDown;
    model.m_skewLeft = project.displaySettings().skewLeft;
    const QList<Mask *> masks = project.maskSettings();
    for (const Mask *mask : masks) model.m_maskIds.append(mask->id);
    const QList<Segment *> segments = project.segments();
    for (int i = 0; i < project.segmentCount(); i++)
    {
        model.m_segmentIds.append(segments.at(i)->id);
        model.m_activated.append(segments.at(i)->activated);
    }

    const ProjectOutputSettings &output = model.m_output;
    const int count = output.zDownsample > 0 ? (output.lastOutputFile - output.firstOutputFile + 1) / output.zDownsample : 0;
    for (int i = 0; i < count; i++) model.m_sliceStarts.append(output.firstOutputFile + (output.mirroring ? count - 1 - i : i) * output.zDownsample);

    addEntries(project.outputObjects(), -1, -1, &model.m_entries, &model.m_objectEntries);
    return model;
}

bool OutputModel::isEmpty() const
{
    return m_objectEntries.isEmpty() || m_sliceStarts.isEmpty();
}

int OutputModel::objectCount() const
{
    return static_cast<int>(m_objectEntries.count());
}

const OutputModelEntry &OutputModel::object(int object) const
{
    return m_entries.at(m_objectEntries.at(object));
}

const QList<OutputModelEntry> &OutputModel::entries() const
{
    return m_entries;
}

int OutputModel::sliceCount() const
{
    return static_cast<int>(m_sliceStarts.count());
}

QList<int> OutputModel::workingSlicesOf(int slice) const
{
    QList<int> workingSlices;
    for (int i = 0; i < m_output.zDownsample; i++) workingSlices.append(qMin(m_sliceStarts.at(slice) + i, m_slices.fileCount - 1));
    return workingSlices;
}

QList<int> OutputModel::outputSlicesUsing(int workingSlice) const
{
    QList<int> outputSlices;
    for (int i = 0; i < m_sliceStarts.count(); i++)
    {
        // As workingSlicesOf(): from the first to the last, none past the end of the stack
        const int last = m_slices.fileCount - 1;
        if (workingSlice >= qMin(m_sliceStarts.at(i), last) && workingSlice <= qMin(m_sliceStarts.at(i) + m_output.zDownsample - 1, last)) outputSlices.append(i);
    }
    return outputSlices;
}

SliceComposer OutputModel::composer() const
{
    return SliceComposer(m_geometry, m_output, m_activated);
}

void OutputModel::keepActivationOf(const OutputModel &earlier)
{
    for (int i = 0; i < m_segmentIds.count(); i++)
    {
        const qsizetype place = earlier.m_segmentIds.indexOf(m_segmentIds.at(i));
        if (place >= 0) m_activated[i] = earlier.m_activated.at(place);
    }
}

/**
 *
 * A mask or segment added since changes nothing until it is painted with. One
 * taken away can change any slice (a segment may have hidden others) and moves
 * the numbers of those after it, so the lists may only have grown.
 *
 **/
bool OutputModel::isSameBuildAs(const OutputModel &other) const
{
    if (m_maskIds.mid(0, other.m_maskIds.count()) != other.m_maskIds) return false;
    if (m_segmentIds.mid(0, other.m_segmentIds.count()) != other.m_segmentIds) return false;
    if (m_geometry.fwidth != other.m_geometry.fwidth || m_geometry.fheight != other.m_geometry.fheight || m_geometry.colMonoScale != other.m_geometry.colMonoScale) return false;
    if (m_output.xyDownsample != other.m_output.xyDownsample || m_output.zDownsample != other.m_output.zDownsample
            || m_output.pixelSensitivity != other.m_output.pixelSensitivity || m_sliceStarts != other.m_sliceStarts) return false;
    if (m_slices.files != other.m_slices.files || m_slices.fileCount != other.m_slices.fileCount || m_slices.stretches != other.m_slices.stretches) return false;
    if (m_pixPerMM != other.m_pixPerMM || m_slicePerMM != other.m_slicePerMM || m_skewDown != other.m_skewDown || m_skewLeft != other.m_skewLeft) return false;
    return std::equal(m_entries.begin(), m_entries.end(), other.m_entries.begin(), other.m_entries.end(), [](const OutputModelEntry &first, const OutputModelEntry &second)
    {
        return first.id == second.id && first.isGroup == second.isGroup && first.isMerged == second.isMerged && first.parent == second.parent
               && first.resample == second.resample && first.parts == second.parts;
    });
}

bool OutputModel::looksTheSame(const OutputModel &other) const
{
    return std::equal(m_entries.begin(), m_entries.end(), other.m_entries.begin(), other.m_entries.end(), [](const OutputModelEntry &first, const OutputModelEntry &second)
    {
        return first.name == second.name && first.key == second.key && std::equal(first.colour, first.colour + 3, second.colour);
    });
}

/**
 *
 * The position of each slice of the file, in slice units: the blank slice
 * before the first, the output slices, and the blank slice after the last.
 *
 **/
QList<double> OutputModel::slicePositions() const
{
    const int first = m_output.firstOutputFile;
    QList<double> positions;
    positions.append(0);
    positions.append(first == 0 ? 0 : m_slices.stretches.at(first - 1));
    for (int i = first; i <= m_output.lastOutputFile; i++) positions.append(m_slices.stretches.at(i));
    if (m_output.mirroring) reversePositions(&positions);
    if (m_output.zDownsample == 1) return positions;

    // Every zDownsample-th position, carried on at the same spacing to the last slice
    QList<double> downsampled;
    downsampled.append(0);
    for (int i = m_output.zDownsample - 1; i < positions.count(); i += m_output.zDownsample) downsampled.append(positions.at(i));
    while (downsampled.count() < sliceCount() + 2) downsampled.append(downsampled.last() + (downsampled.last() - downsampled.at(downsampled.count() - 2)));
    return downsampled;
}

QByteArray OutputModel::madeFrom(int object) const
{
    QByteArray key;
    QDataStream out(&key, QIODevice::WriteOnly);
    out << m_geometry.fwidth << m_geometry.fheight << m_geometry.colMonoScale << m_output.xyDownsample << m_output.zDownsample << m_output.pixelSensitivity;
    for (const ComposerPart &part : this->object(object).parts)
    {
        out << -1; // by id: the places change when a mask or segment before them is deleted
        for (int mask : part.masks) out << m_maskIds.value(mask, -2);
        out << -1;
        for (int segment : part.segments) out << m_segmentIds.value(segment, -2);
    }
    return key;
}

bool OutputModel::write(QIODevice &device, const QList<QList<ComposedSlice>> &slices) const
{
    const SliceComposer sizes = composer();
    QDataStream out(&device);
    out.setVersion(QDataStream::Qt_4_4);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<double>(-1);
    out << static_cast<int>(SPVFILEVERSION);
    out << m_pixPerMM / static_cast<double>(m_output.xyDownsample * m_geometry.colMonoScale);
    out << m_slicePerMM;
    out << m_skewDown << m_skewLeft;
    out << sizes.width() << sizes.height();
    out << sliceCount() + 2;
    out << objectCount();

    // Tables from the first versions: two bytes an object, 201 objects at most (the list at the end holds them all)
    const int tableSize = 402;
    QByteArray keys(tableSize, '\0');
    QByteArray colours(tableSize * 3, '\0');
    QByteArray resamples(tableSize, '\0');
    for (int i = 0; i < objectCount() && i * 2 < tableSize; i++)
    {
        const OutputModelEntry &entry = object(i);
        keys[i * 2] = static_cast<char>(entry.key != OutputObject::NO_KEY ? entry.key : 1);
        for (int channel = 0; channel < 3; channel++) colours[i * 2 + tableSize * channel] = static_cast<char>(entry.colour[channel]);
        resamples[i * 2] = static_cast<char>(entry.resample);
    }
    out.writeRawData(keys.constData(), static_cast<int>(keys.size()));
    out.writeRawData(colours.constData(), static_cast<int>(colours.size()));
    out.writeRawData(resamples.constData(), static_cast<int>(resamples.size()));

    const QList<double> positions = slicePositions();
    for (int i = 0; i < sliceCount() + 2; i++) out << positions.at(i);

    for (const QList<ComposedSlice> &objectSlices : slices)
    {
        out << static_cast<int>(objectSlices.count());
        for (const ComposedSlice &slice : objectSlices)
        {
            if (slice.data.isEmpty())
            {
                out << static_cast<int>(-1);
                continue;
            }
            const int size = static_cast<int>(slice.data.size()) - 4; // without qCompress()'s length
            out << size;
            out.writeRawData(slice.data.constData() + 4, size);
            out.writeRawData(slice.grid.constData(), static_cast<int>(slice.grid.size()));
        }
        out << static_cast<int>(0); // no surface: SPIERSview makes it
    }

    // The objects and groups
    out << static_cast<int>(10000);
    out << static_cast<int>(m_entries.count());
    for (const OutputModelEntry &entry : m_entries) out << qMax(0, entry.object);
    for (const OutputModelEntry &entry : m_entries) out << entry.parent;
    for (const OutputModelEntry &entry : m_entries) out << static_cast<uchar>(entry.isGroup && !entry.isMerged ? 1 : 0);
    for (const OutputModelEntry &entry : m_entries) out << static_cast<uchar>(entry.isGroup ? 1 : 0);
    for (const OutputModelEntry &entry : m_entries) out << static_cast<uchar>(entry.key == OutputObject::NO_KEY ? 1 : entry.key);
    for (const OutputModelEntry &entry : m_entries)
    {
        QString name;
        if (entry.key != OutputObject::NO_KEY)
        {
            name.append(QChar(entry.key));
            name += QStringLiteral(" - ");
        }
        name += entry.name;
        out << static_cast<int>(name.size());
        out.writeRawData(name.toLatin1().constData(), static_cast<int>(name.size()));
    }
    return out.status() == QDataStream::Ok;
}

QList<ComposerCurve> segmentCurvesOnSlice(Project &project, int workingSlice)
{
    const int stored = workingSlice * project.slices().zsparsity; // a curve keeps its points at working slice x z sampling
    QList<ComposerCurve> curves;
    const QList<Curve *> all = project.curves();
    for (const Curve *curve : all)
    {
        if (curve->segment == 0 || stored >= curve->splinePoints.count() || curve->splinePoints.at(stored)->count == 0) continue;
        curves.append(ComposerCurve{*curve->splinePoints.at(stored), curve->closed, curve->filled, curve->segment - 1});
    }
    return curves;
}
