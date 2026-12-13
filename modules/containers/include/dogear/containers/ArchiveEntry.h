// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QString>

#include <optional>

namespace dogear::containers {

/// One file or directory inside an archive, as its directory describes it.
/// Sizes come from the archive's headers and are claims, not facts: a
/// hostile archive can lie, which the entry devices are built to survive.
struct ArchiveEntry {
    /// Location inside the archive: '/' separated, no leading or trailing
    /// '/', no empty, "." or ".." segments. Use it as
    /// MediaLocator::entryPath and with ArchiveReader::openEntry().
    QString path;

    bool isDirectory = false;

    qint64 sizeBytes = -1;           ///< Uncompressed; -1 when unknown.
    qint64 compressedSizeBytes = -1; ///< -1 when unknown (solid 7z/RAR, compressed tar).

    /// CRC-32 of the uncompressed content, when the format records one in
    /// its directory (ZIP does).
    std::optional<quint32> crc32;

    QDateTime modified; ///< UTC; null when unknown. ZIP's zone-less DOS time is taken as UTC.

    /// Lower-case token: "stored", "deflate", "bzip2", "lzma", "zstd", … for
    /// ZIP entries; for other formats the archive-level codec ("7z", "rar",
    /// "gzip", …) because the per-entry method is not exposed.
    QString compressionMethod;

    /// Needs a password. Such entries are listed but cannot be opened.
    bool isEncrypted = false;

    /// True when any position can be read without decoding what precedes it
    /// (stored ZIP entries). False means a seek costs decoding time and
    /// memory; see ArchiveReader.
    bool hasCheapRandomAccess = false;

    /// Last path segment ("01.mp3").
    [[nodiscard]] QString name() const { return path.section(QLatin1Char('/'), -1); }

    friend bool operator==(const ArchiveEntry &, const ArchiveEntry &) = default;
};

} // namespace dogear::containers
