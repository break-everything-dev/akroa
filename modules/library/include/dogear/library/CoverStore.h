// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>
#include <dogear/library/LibraryConfig.h>

#include <QByteArray>
#include <QDateTime>
#include <QMutex>
#include <QString>
#include <QUrl>

namespace dogear {
class FileAccess;
namespace storage {
class Database;
}
} // namespace dogear

namespace dogear::library {

/// The app-owned store of cover images (OB-12, OB-14).
///
/// Images are copied byte for byte into LibraryConfig::coverDirectory under a
/// content-addressed name (`<32 hex digits of SHA-256>.<jpg|png|webp|gif|bmp>`,
/// the CoverRef::storeKey), with a JPEG thumbnail beside it
/// (`<hash>.thumb.jpg`). Equal images are stored once. Nothing is ever
/// written next to the media.
///
/// A user-chosen cover (setUserCover) is never replaced by automation: the
/// scanner keeps any cover whose source is CoverSource::User. The automatic
/// picks (embedded picture, sidecar image) are made by the scanner with
/// metadata::CoverSelector and stored through store().
///
/// **Thread-safe.** Writes and garbage collection are serialised.
class CoverStore
{
public:
    CoverStore(const FileAccess &files, storage::Database &database, LibraryConfig config);
    Q_DISABLE_COPY_MOVE(CoverStore)

    /// Validates @p imageBytes (must decode, ≤ maxCoverBytes), stores them
    /// and their thumbnail, and returns the reference. Storing an image that
    /// is already there only returns its reference.
    /// Errors: Corrupt (not a decodable image), InvalidArgument (too large or
    /// empty), Io (cover directory not writable).
    [[nodiscard]] Result<CoverRef> store(const QByteArray &imageBytes, CoverSource source) const;

    /// Absolute path of the stored image / its thumbnail; empty for a null ref.
    [[nodiscard]] QString imagePath(const CoverRef &cover) const;
    [[nodiscard]] QString thumbnailPath(const CoverRef &cover) const;
    [[nodiscard]] static QString thumbnailKey(const QString &storeKey);

    /// Reads the image at @p imageUrl (through FileAccess, read-only), stores
    /// it and makes it the book's cover with a locked User provenance.
    /// Errors: as store(), NotFound for an unknown book or image.
    [[nodiscard]] Result<CoverRef> setUserCover(BookId book, const QUrl &imageUrl);

    /// Drops a user-chosen cover and its lock. The book is marked stale so
    /// that the next scan of its root picks the automatic cover again (start
    /// one with ScanRequest{.roots = {book.libraryRootId}}).
    [[nodiscard]] Result<void> resetToAutomatic(BookId book);

    /// Deletes stored files that no book references and that are older than
    /// coverGarbageGraceMs at @p now. Returns how many files were deleted.
    [[nodiscard]] Result<int> collectGarbage(const QDateTime &now);

private:
    const FileAccess &m_files;
    storage::Database &m_database;
    LibraryConfig m_config;
    mutable QMutex m_mutex;
};

} // namespace dogear::library
