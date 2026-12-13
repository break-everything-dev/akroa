// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace dogear::containers {

inline constexpr qint64 KibiByte = 1024;
inline constexpr qint64 MebiByte = 1024 * KibiByte;
inline constexpr qint64 GibiByte = 1024 * MebiByte;

/// Everything the containers module can be told. The module reads no
/// settings itself: `app` fills this in and passes it to ArchiveReader and
/// ContainerMediaOpener. All sizes are bytes.
struct Config {
    // --- Memory and scratch -------------------------------------------------

    /// Upper bound, **per open entry device**, for data kept in memory so the
    /// entry can seek: the decoded bytes a 7z/RAR/compressed-tar entry
    /// retains for backward seeks, or the seek index of a deflated ZIP entry.
    /// Stored ZIP entries and plain tar entries need none of it.
    qint64 memoryBudgetBytes = 32 * MebiByte;

    /// RESERVED, not used yet. App-private directory (e.g. below
    /// QStandardPaths::CacheLocation) for scratch files that are to take over
    /// once memoryBudgetBytes is used up. Empty: never write to disk. The
    /// module writes nowhere today.
    QString scratchDirectory;

    /// RESERVED, not used yet. Upper bound for all scratch files together.
    qint64 scratchCapBytes = 2 * GibiByte;

    /// 7z, RAR, tar: a backward seek to data no longer kept in memory
    /// decodes the entry again from the start when that costs at most this
    /// many decoded bytes (the target position plus, except in a plain tar,
    /// the declared size of everything stored before the entry). 0: such a
    /// seek fails with ErrorCode::Unsupported.
    qint64 maxRedecodeBytes = 256 * MebiByte;

    /// Wanted distance, in uncompressed bytes, between two access points of
    /// a deflated ZIP entry's seek index. A seek decodes at most about this
    /// much. Grows automatically for entries so large that the index would
    /// not fit memoryBudgetBytes.
    qint64 deflateIndexSpanBytes = 1 * MebiByte;

    // --- Limits for hostile input -------------------------------------------

    /// Archives claiming more entries than this are refused.
    qint64 maxEntryCount = 200'000;

    /// Largest directory structure (ZIP central directory) read into memory.
    qint64 maxDirectoryBytes = 64 * MebiByte;

    /// Largest uncompressed size accepted for an entry that has to be
    /// decoded. Entries that are read by direct offset are not limited.
    qint64 maxDecodedEntryBytes = 16 * GibiByte;

    /// Decompression-bomb guard: data larger than compressionRatioFloorBytes
    /// that claims to expand by more than this factor is refused.
    qint64 maxCompressionRatio = 200;

    /// Below this uncompressed size the ratio is not checked, so small,
    /// very compressible files (text, silence) still open.
    qint64 compressionRatioFloorBytes = 64 * MebiByte;

    // --- ContainerMediaOpener -----------------------------------------------

    /// How many parsed archive directories ContainerMediaOpener remembers.
    int directoryCacheCapacity = 8;

    /// URL schemes the audio engine can open by itself; for these
    /// ContainerMediaOpener::directUrl() returns the URL.
    QStringList directUrlSchemes = {QStringLiteral("file"), QStringLiteral("http"),
                                    QStringLiteral("https")};

    friend bool operator==(const Config &, const Config &) = default;
};

} // namespace dogear::containers
