// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/BookRepository.h>

#include "BookStore.h"
#include "Codes.h"
#include "Convert.h"
#include "Keys.h"
#include "Try.h"

#include <QHash>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;

namespace {

constexpr qsizetype FingerprintsPerStatement = 400;

Result<std::optional<Book>> firstBook(Session &session, const QString &sql,
                                      const QVariantList &bindings)
{
    const Result<QList<qint64>> ids = detail::selectIds(session, sql, bindings);
    if (!ids)
        return ids.error();
    if (ids.value().isEmpty())
        return std::optional<Book>();
    Result<Book> book = detail::loadBook(session, BookId(ids.value().constFirst()));
    if (!book)
        return book.error();
    return std::optional<Book>(std::move(book).value());
}

Result<QList<Book>> booksWhere(Session &session, const QString &sql, const QVariantList &bindings)
{
    const Result<QList<qint64>> ids = detail::selectIds(session, sql, bindings);
    if (!ids)
        return ids.error();
    return detail::loadBooksInOrder(session, ids.value());
}

} // namespace

BookRepository::BookRepository(Database &database, ListenerId listenerId)
    : m_database(database)
    , m_listenerId(listenerId)
{
}

Result<BookRecord> BookRepository::save(const BookRecord &record)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<BookRecord> {
        const Result<BookId> id = detail::writeRecord(session, record);
        if (!id)
            return id.error();
        return detail::loadRecord(session, id.value());
    });
}

Result<BookRecord> BookRepository::load(BookId id) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) { return detail::loadRecord(session, id); });
}

Result<Book> BookRepository::find(BookId id) const
{
    return detail::withSession(m_database,
                               [&](Session &session) { return detail::loadBook(session, id); });
}

Result<QList<Track>> BookRepository::tracks(BookId id) const
{
    return detail::withSession(m_database,
                               [&](Session &session) { return detail::loadTracks(session, id); });
}

Result<QList<Chapter>> BookRepository::chapters(BookId id) const
{
    return detail::withSession(m_database,
                               [&](Session &session) { return detail::loadChapters(session, id); });
}

Result<std::optional<Book>> BookRepository::findByFingerprint(const QString &fingerprint) const
{
    if (fingerprint.isEmpty())
        return std::optional<Book>();
    return detail::inReadTransaction(m_database, [&](Session &session) {
        // availability code 0 (Present) sorts first.
        return firstBook(session,
                         u"SELECT id FROM books WHERE fingerprint = ? AND fingerprint <> '' "
                         u"ORDER BY binned_at IS NOT NULL, availability, id LIMIT 1"_s,
                         {fingerprint});
    });
}

Result<std::optional<Book>> BookRepository::findByRootUrl(const QUrl &rootUrl) const
{
    return detail::inReadTransaction(m_database, [&](Session &session) {
        return firstBook(session, u"SELECT id FROM books WHERE root_url = ? ORDER BY id LIMIT 1"_s,
                         {detail::dbUrl(rootUrl)});
    });
}

Result<QList<Book>> BookRepository::listByLibraryRoot(LibraryRootId root) const
{
    return detail::inReadTransaction(m_database, [&](Session &session) {
        return booksWhere(session,
                          u"SELECT id FROM books WHERE library_root_id = ? ORDER BY sort_key, id"_s,
                          {root.value()});
    });
}

Result<QList<TrackOverlap>>
BookRepository::candidatesByTrackFingerprints(const QStringList &trackFingerprints, int limit) const
{
    QStringList unique =
        QSet<QString>(trackFingerprints.cbegin(), trackFingerprints.cend()).values();
    unique.removeAll(QString());
    if (unique.isEmpty() || limit == 0)
        return QList<TrackOverlap>();

    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<QList<TrackOverlap>> {
            constexpr auto Operation = "match track fingerprints"_L1;
            QHash<qint64, int> matching;
            for (qsizetype start = 0; start < unique.size(); start += FingerprintsPerStatement) {
                const QStringList chunk = unique.mid(start, FingerprintsPerStatement);
                QVariantList bindings(chunk.cbegin(), chunk.cend());
                DOGEAR_TRY(session.query(
                    u"SELECT book_id, COUNT(DISTINCT fingerprint) FROM tracks "
                    u"WHERE fingerprint IN (%1) GROUP BY book_id"_s.arg(
                        detail::placeholders(chunk.size())),
                    bindings, Operation,
                    [&](const Row &row) { matching[row.int64(0)] += row.integer(1); },
                    detail::StatementCache::Transient));
            }

            QList<TrackOverlap> overlaps;
            for (auto it = matching.cbegin(); it != matching.cend(); ++it) {
                const Result<QVariant> total = session.scalar(
                    u"SELECT COUNT(*) FROM tracks WHERE book_id = ?"_s, {it.key()}, Operation);
                if (!total)
                    return total.error();
                overlaps.append({BookId(it.key()), it.value(), total.value().toInt()});
            }
            std::sort(overlaps.begin(), overlaps.end(),
                      [](const TrackOverlap &left, const TrackOverlap &right) {
                          if (left.matchingTracks != right.matchingTracks)
                              return left.matchingTracks > right.matchingTracks;
                          if (left.bookTracks != right.bookTracks)
                              return left.bookTracks < right.bookTracks;
                          return left.bookId < right.bookId;
                      });
            if (limit > 0 && overlaps.size() > limit)
                overlaps.resize(limit);
            return overlaps;
        });
}

Result<void> BookRepository::relocate(BookId id, const BookLocation &location)
{
    if (location.rootUrl.isEmpty() || !location.rootUrl.isValid())
        return makeError(ErrorCode::InvalidArgument, u"a book needs a valid root URL"_s);
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        const auto moved = session.execute(
            u"UPDATE books SET source_kind = ?, root_url = ?, library_root_id = ?, "
            u"availability = ?, binned_at = NULL WHERE id = ?"_s,
            {detail::toCode(location.sourceKind), detail::dbUrl(location.rootUrl),
             location.libraryRootId.isValid() ? QVariant(location.libraryRootId.value())
                                              : QVariant(),
             detail::toCode(Availability::Present), id.value()},
            "relocate book"_L1);
        if (!moved)
            return moved.error();
        if (moved.value().rowsAffected == 0)
            return makeError(ErrorCode::NotFound, u"relocate book failed: there is no such book"_s);
        return detail::writeTracks(session, id, location.tracks);
    });
}

Result<void> BookRepository::setAvailability(const QList<BookId> &ids, Availability availability)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        for (const BookId id : ids) {
            // Files found again revive a removed ("binned") record too.
            DOGEAR_TRY(session.execute(
                availability == Availability::Present
                    ? u"UPDATE books SET availability = ?, binned_at = NULL WHERE id = ?"_s
                    : u"UPDATE books SET availability = ? WHERE id = ?"_s,
                {detail::toCode(availability), id.value()}, "set book availability"_L1));
        }
        return ok();
    });
}

Result<QList<Book>> BookRepository::listMissing() const
{
    return detail::inReadTransaction(m_database, [&](Session &session) {
        return booksWhere(session,
                          u"SELECT b.id FROM books b "
                          u"LEFT JOIN library_roots r ON r.id = b.library_root_id "
                          u"WHERE b.availability <> 0 AND COALESCE(r.reachable, 1) = 1 "
                          u"AND b.binned_at IS NULL ORDER BY b.sort_key, b.id"_s,
                          {});
    });
}

Result<void> BookRepository::setBinned(const QList<BookId> &ids, const QDateTime &at)
{
    const QVariant stamp = at.isValid() ? QVariant(at.toMSecsSinceEpoch()) : QVariant();
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        for (const BookId id : ids) {
            DOGEAR_TRY(session.execute(u"UPDATE books SET binned_at = ? WHERE id = ?"_s,
                                       {stamp, id.value()}, "bin book"_L1));
        }
        return ok();
    });
}

Result<QList<Book>> BookRepository::listBinned() const
{
    return detail::inReadTransaction(m_database, [&](Session &session) {
        return booksWhere(session,
                          u"SELECT id FROM books WHERE binned_at IS NOT NULL "
                          u"ORDER BY binned_at, id"_s,
                          {});
    });
}

Result<int> BookRepository::purgeBinned(const QDateTime &before)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<int> {
        const auto purged =
            session.execute(u"DELETE FROM books WHERE binned_at IS NOT NULL AND binned_at < ?"_s,
                            {before.toMSecsSinceEpoch()}, "purge binned books"_L1);
        if (!purged)
            return purged.error();
        return static_cast<int>(purged.value().rowsAffected);
    });
}

Result<void> BookRepository::removeWithHistory(BookId id)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        // Tracks, progress, bookmarks and history go with it (ON DELETE CASCADE).
        const auto removed =
            session.execute(u"DELETE FROM books WHERE id = ?"_s, {id.value()}, "delete book"_L1);
        if (!removed)
            return removed.error();
        if (removed.value().rowsAffected == 0)
            return makeError(ErrorCode::NotFound, u"delete book failed: there is no such book"_s);
        return ok();
    });
}

Result<QList<LibraryEntry>> BookRepository::continueListening(int limit) const
{
    LibraryQuery query;
    query.status = ReadingStatus::InProgress;
    query.includeSetAside = false;
    query.sort = LibrarySort::LastPlayed;
    query.descending = true;
    query.limit = limit;
    return list(query);
}

Result<QList<LibraryEntry>> BookRepository::recentlyAdded(int limit) const
{
    LibraryQuery query;
    query.sort = LibrarySort::AddedAt;
    query.descending = true;
    query.limit = limit;
    return list(query);
}

Result<QList<LibraryEntry>> BookRepository::recentlyFinished(int limit) const
{
    LibraryQuery query;
    query.status = ReadingStatus::Finished;
    query.sort = LibrarySort::LastFinished;
    query.descending = true;
    query.limit = limit;
    return list(query);
}

Result<QList<LibraryEntry>> BookRepository::booksInSeries(SeriesId series) const
{
    LibraryQuery query;
    query.series = series;
    query.sort = LibrarySort::SeriesSequence;
    return list(query);
}

Result<QList<LibraryEntry>> BookRepository::booksByPerson(PersonId person,
                                                          std::optional<ContributorRole> role) const
{
    LibraryQuery query;
    query.person = person;
    query.personRole = role;
    return list(query);
}

} // namespace dogear::storage
