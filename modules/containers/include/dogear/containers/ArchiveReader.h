// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveEntry.h>
#include <dogear/containers/ArchiveFormat.h>
#include <dogear/containers/Config.h>
#include <dogear/core/Result.h>

#include <QIODevice>
#include <QList>
#include <QString>

#include <memory>
#include <optional>

namespace dogear::containers {

class ByteSource;
struct ArchiveDirectory;

/// Lists an archive and opens its entries as seekable devices, without
/// unpacking anything and without ever writing to the archive (OB-13, OB-14).
///
///     auto reader = ArchiveReader::open(std::move(file), config, "book.zip");
///     if (!reader)
///         return reader.error();
///     for (const ArchiveEntry &entry : reader->entries()) …
///     auto device = reader->openEntry("Book/01.mp3");   // ArchiveEntryDevice
///
/// The archive is any seekable, read-only QIODevice: a local file, an
/// Android content:// document, or an entry device of another archive
/// (nested archives).
///
/// How an entry is read, and what a seek costs:
///  - ZIP, stored: read in place. Opening and seeking are O(1), nothing is
///    buffered (ArchiveEntry::hasCheapRandomAccess).
///  - ZIP, deflated: inflated on the fly with a seek index built while
///    decoding. The first visit to a position decodes up to there; after
///    that a seek decodes at most about Config::deflateIndexSpanBytes.
///    Memory: at most Config::memoryBudgetBytes plus about 200 KiB.
///  - 7z, RAR, tar and compressed tar: decoded front to back by libarchive
///    (optional at build time; see supportedFormats()). The latest decoded
///    Config::memoryBudgetBytes (at least 64 KiB) are kept in memory;
///    forward seeks decode and discard. A seek further back than what is
///    kept decodes again from the start if that costs at most
///    Config::maxRedecodeBytes, and otherwise fails: seek() returns false
///    and ArchiveEntryDevice::lastError() is ErrorCode::Unsupported.
///    Nothing is written to disk (Config::scratchDirectory is reserved).
///
/// Errors: ErrorCode::Corrupt (truncated or damaged), Unsupported (format
/// or method not readable by this build, split archive, safety limit
/// exceeded), PermissionDenied (encrypted), NotFound, Io.
///
/// A reader is a cheap, copyable handle. It is immutable after open(), so
/// it is thread-safe: any thread may list and open entries. The devices it
/// returns keep the archive open themselves and outlive the reader.
class ArchiveReader
{
public:
    /// Detects the format from the content and reads the archive's
    /// directory. Takes ownership of @p device, which must be seekable and
    /// not open for writing; a closed device is opened read-only.
    /// @p fileNameHint (the archive's file name) settles the rare cases
    /// content cannot, and improves error messages; it may be empty.
    ///
    /// ZIP, 7z and RAR directories are read without touching entry data.
    /// A compressed tar has no directory and is decoded once to be listed.
    [[nodiscard]] static Result<ArchiveReader> open(std::unique_ptr<QIODevice> device,
                                                    const Config &config = {},
                                                    const QString &fileNameHint = {});

    /// Combines a freshly opened @p device with a directory parsed earlier
    /// from the same archive, skipping the parse. Fails with
    /// ErrorCode::Conflict when the device's size shows it is not the
    /// archive the directory was read from.
    [[nodiscard]] static Result<ArchiveReader>
    attach(std::unique_ptr<QIODevice> device, std::shared_ptr<const ArchiveDirectory> directory,
           const Config &config = {});

    [[nodiscard]] ArchiveFormat format() const;

    /// Files and directories in archive order. Directories appear only if
    /// the archive has entries for them. Entries whose paths cannot be used
    /// safely ("..", embedded NUL, absurd length) are left out.
    [[nodiscard]] const QList<ArchiveEntry> &entries() const;

    /// Number of entries left out of entries().
    [[nodiscard]] int skippedEntryCount() const;

    /// The entry with exactly this path. If the archive holds several, the
    /// last one, which is what extracting the archive would leave behind.
    [[nodiscard]] std::optional<ArchiveEntry> entry(const QString &path) const;

    /// Opens a file entry. The device is an ArchiveEntryDevice: open,
    /// read-only, seekable, at position 0. See the class comment for costs.
    [[nodiscard]] Result<std::unique_ptr<QIODevice>> openEntry(const QString &path) const;

    /// The parsed directory, for attach(). Opaque, immutable, holds no file
    /// handle: safe to cache and to share between threads.
    [[nodiscard]] std::shared_ptr<const ArchiveDirectory> directory() const;

private:
    ArchiveReader(std::shared_ptr<ByteSource> source,
                  std::shared_ptr<const ArchiveDirectory> directory, Config config);

    std::shared_ptr<ByteSource> m_source;
    std::shared_ptr<const ArchiveDirectory> m_directory;
    Config m_config;
};

} // namespace dogear::containers
