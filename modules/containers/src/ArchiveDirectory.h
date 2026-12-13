// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveEntry.h>
#include <dogear/containers/ArchiveFormat.h>

#include <QHash>
#include <QList>

#include <vector>

namespace dogear::containers {

/// Where an entry's data is and how to get at it. Which fields mean
/// something depends on the archive's format.
struct EntryRecord {
    // ZIP: the entry's central directory record.
    quint16 zipMethod = 0;
    quint16 zipFlags = 0;
    qint64 localHeaderOffset = -1; ///< Absolute offset of the local file header.

    // Formats decoded sequentially by libarchive.
    int ordinal = -1;          ///< Position among all headers of the archive, from 0.
    qint64 precedingBytes = 0; ///< Declared size of everything stored before this entry.

    // Entries readable by direct offset (plain tar).
    qint64 dataOffset = -1; ///< Absolute offset of the entry's bytes; -1 when not direct.
};

/// The parsed directory of one archive: immutable once built, so it can be
/// shared between threads and cached without the archive being open.
struct ArchiveDirectory {
    ArchiveFormat format = ArchiveFormat::None;
    qint64 sourceSizeBytes = 0; ///< Size of the archive when it was parsed.
    QList<ArchiveEntry> entries;
    std::vector<EntryRecord> records; ///< Parallel to entries.
    QHash<QString, int>
        indexByPath;        ///< For duplicate paths the last entry wins, as when extracting.
    int skippedEntries = 0; ///< Entries left out: unusable path or unsupported kind.

    void add(ArchiveEntry entry, const EntryRecord &record)
    {
        indexByPath.insert(entry.path, int(entries.size()));
        entries.append(std::move(entry));
        records.push_back(record);
    }
};

} // namespace dogear::containers
