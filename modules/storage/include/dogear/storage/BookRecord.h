// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Metadata.h>
#include <dogear/core/Progress.h>

#include <QList>
#include <QUrl>

#include <optional>

namespace dogear::storage {

/// A book with everything that is saved and loaded together with it.
///
/// On save, list order is kept and `Track::index` / `Chapter::index` are
/// renumbered to the list position. Contributors, series and tags may come
/// with or without ids: without one they are matched by name (case- and
/// accent-insensitive) or created; with one they must exist. Their display
/// names are always read back from the person/series/tag row.
struct BookRecord {
    Book book;
    QList<Track> tracks;
    QList<Chapter> chapters;
    /// Per-field provenance. On save an entry is written only where it may
    /// replace the stored one (see ProvenanceRepository): locked fields stay
    /// locked and weaker sources do not replace stronger ones.
    QList<FieldProvenance> provenance;

    friend bool operator==(const BookRecord &, const BookRecord &) = default;
};

/// Where a book's files are now. Used to relocate a known book (OB-11).
struct BookLocation {
    BookSourceKind sourceKind = BookSourceKind::Folder;
    QUrl rootUrl;
    LibraryRootId libraryRootId;
    /// The complete new track list, in listening order.
    QList<Track> tracks;
};

/// A book that shares tracks with a set of fingerprints (partial matching
/// for the library scanner, ADR-007).
struct TrackOverlap {
    BookId bookId;
    int matchingTracks = 0; ///< Distinct given fingerprints found in the book.
    int bookTracks = 0;     ///< Tracks the book has in total.

    friend bool operator==(const TrackOverlap &, const TrackOverlap &) = default;
};

/// One row of the library screen.
struct LibraryEntry {
    Book book;
    std::optional<Progress> progress; ///< nullopt when the book was never opened.
    bool setAside = false;            ///< Hidden from Continue listening (LR-RES-11).
    /// The book's library root is unreachable right now (ADR-019): show
    /// "Storage offline", not "Missing".
    bool offline = false;

    friend bool operator==(const LibraryEntry &, const LibraryEntry &) = default;
};

} // namespace dogear::storage
