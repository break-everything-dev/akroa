// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>
#include <dogear/storage/BookQuery.h>
#include <dogear/storage/BookRecord.h>
#include <dogear/storage/Listener.h>

#include <QList>
#include <QStringList>

#include <optional>

namespace dogear::storage {

class Database;

/// Books and everything that belongs to them, and the queries behind the
/// library screens.
///
/// **Thread-safe** (stateless; uses the calling thread's connection). Every
/// write is one transaction: it happens completely or not at all. Lists of
/// LibraryEntry carry the progress of the listener given at construction.
class BookRepository
{
public:
    explicit BookRepository(Database &database, ListenerId listenerId = DefaultListener);

    // -- the aggregate -------------------------------------------------------

    /// Inserts (invalid `book.id`) or replaces (valid id) the whole record and
    /// returns it as load() will return it, with every id filled in.
    /// `InvalidArgument` without a root URL; `NotFound` for an unknown book,
    /// person, series or tag id; `Conflict` for a track id owned by another book.
    [[nodiscard]] Result<BookRecord> save(const BookRecord &record);

    [[nodiscard]] Result<BookRecord> load(BookId id) const;
    [[nodiscard]] Result<Book> find(BookId id) const;
    [[nodiscard]] Result<QList<Track>> tracks(BookId id) const;
    [[nodiscard]] Result<QList<Chapter>> chapters(BookId id) const;

    /// A retained record (present or missing) with this content identity;
    /// prefers a present book, then the oldest. Used to revive a book whose
    /// identical files reappear (OB-10, LR-MIS-4).
    [[nodiscard]] Result<std::optional<Book>> findByFingerprint(const QString &fingerprint) const;
    [[nodiscard]] Result<std::optional<Book>> findByRootUrl(const QUrl &rootUrl) const;
    [[nodiscard]] Result<QList<Book>> listByLibraryRoot(LibraryRootId root) const;

    /// Books containing any of @p trackFingerprints, most shared tracks
    /// first, then the smallest book. At most @p limit results.
    [[nodiscard]] Result<QList<TrackOverlap>>
    candidatesByTrackFingerprints(const QStringList &trackFingerprints, int limit = 10) const;

    // -- relocation and availability (OB-10, OB-11, ADR-019) -------------------

    /// Points the book at its new location and replaces its tracks; marks it
    /// Present. Id, progress, bookmarks, history and metadata are kept.
    [[nodiscard]] Result<void> relocate(BookId id, const BookLocation &location);

    /// Sets the availability of all @p ids at once. Unknown ids are ignored.
    [[nodiscard]] Result<void> setAvailability(const QList<BookId> &ids, Availability availability);

    /// Missing books whose library root is reachable (books under an offline
    /// root are not missing, ADR-019), in title order.
    [[nodiscard]] Result<QList<Book>> listMissing() const;

    /// Deletes the book together with its tracks, progress, bookmarks and
    /// listening history: only on the user's explicit request (OB-10).
    /// Keeping the record needs no call. `NotFound` for an unknown id.
    [[nodiscard]] Result<void> removeWithHistory(BookId id);
    /// "Remove from library, keep history" (LR-MIS-5): binned books are left
    /// out of list(), count(), the shelves and listMissing(), but keep their
    /// progress, bookmarks and history. A null @p at takes them back out of
    /// the bin. relocate() and setAvailability(Present) also unbin, so a
    /// removed book whose files are found again comes back like a missing one;
    /// findByFingerprint() finds binned records last.
    [[nodiscard]] Result<void> setBinned(const QList<BookId> &ids, const QDateTime &at);
    /// Binned books, oldest removal first.
    [[nodiscard]] Result<QList<Book>> listBinned() const;
    /// Deletes binned books (with their history) removed before @p before.
    /// Returns how many went.
    [[nodiscard]] Result<int> purgeBinned(const QDateTime &before);

    // -- library screens --------------------------------------------------------

    [[nodiscard]] Result<QList<LibraryEntry>> list(const LibraryQuery &query) const;
    /// Number of books list() would return without limit and offset.
    [[nodiscard]] Result<int> count(const LibraryQuery &query) const;

    /// In-progress books not set aside, most recently played first (LR-RES-15).
    [[nodiscard]] Result<QList<LibraryEntry>> continueListening(int limit = -1) const;
    [[nodiscard]] Result<QList<LibraryEntry>> recentlyAdded(int limit) const;
    [[nodiscard]] Result<QList<LibraryEntry>> recentlyFinished(int limit) const;
    /// Books of a series in reading order (OB-17).
    [[nodiscard]] Result<QList<LibraryEntry>> booksInSeries(SeriesId series) const;
    [[nodiscard]] Result<QList<LibraryEntry>>
    booksByPerson(PersonId person, std::optional<ContributorRole> role = std::nullopt) const;

private:
    Database &m_database;
    ListenerId m_listenerId;
};

} // namespace dogear::storage
