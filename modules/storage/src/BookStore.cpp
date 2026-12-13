// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookStore.h"

#include "Codes.h"
#include "Convert.h"
#include "Keys.h"
#include "Try.h"

#include <dogear/core/Text.h>

#include <QSet>

#include <cmath>

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

namespace {

constexpr auto LoadOperation = "load book"_L1;
constexpr auto SaveOperation = "save book"_L1;
// Well below every SQLite build's limit on bound variables (999 before 3.32).
constexpr qsizetype IdsPerStatement = 400;

QVariant optionalId(qint64 id)
{
    return id > 0 ? QVariant(id) : QVariant();
}

QVariantList asBindings(const QList<qint64> &ids)
{
    QVariantList bindings;
    bindings.reserve(ids.size());
    for (const qint64 id : ids)
        bindings.append(id);
    return bindings;
}

/// Runs @p sql (with one "%1" for the IN list) for @p ids.
template <typename RowFn>
Result<void> queryForIds(Session &session, const QString &sql, const QList<qint64> &ids,
                         RowFn &&onRow)
{
    const StatementCache cache =
        ids.size() == 1 ? StatementCache::Reuse : StatementCache::Transient;
    return session.query(sql.arg(placeholders(ids.size())), asBindings(ids), LoadOperation,
                         std::forward<RowFn>(onRow), cache);
}

Result<void> loadChunk(Session &session, const QList<qint64> &ids, QHash<qint64, Book> &books)
{
    DOGEAR_TRY(queryForIds(
        session, u"SELECT %1 FROM books b WHERE b.id IN (%2)"_s.arg(bookColumns(), u"%1"_s), ids,
        [&](const Row &row) {
            Book book = readBook(row);
            books.insert(book.id.value(), std::move(book));
        }));
    const auto bookFor = [&](const Row &row) -> Book * {
        const auto found = books.find(row.int64(0));
        return found == books.end() ? nullptr : &found.value();
    };
    DOGEAR_TRY(
        queryForIds(session,
                    u"SELECT bc.book_id, bc.person_id, p.name, bc.role FROM book_contributors bc "
                    u"JOIN people p ON p.id = bc.person_id WHERE bc.book_id IN (%1) "
                    u"ORDER BY bc.book_id, bc.position"_s,
                    ids, [&](const Row &row) {
                        if (Book *book = bookFor(row)) {
                            book->contributors.append({PersonId(row.int64(1)), row.text(2),
                                                       contributorRoleFromCode(row.integer(3))});
                        }
                    }));
    DOGEAR_TRY(
        queryForIds(session,
                    u"SELECT bs.book_id, bs.series_id, s.name, bs.sequence FROM book_series bs "
                    u"JOIN series s ON s.id = bs.series_id WHERE bs.book_id IN (%1) "
                    u"ORDER BY bs.book_id, bs.position"_s,
                    ids, [&](const Row &row) {
                        if (Book *book = bookFor(row))
                            book->series.append({SeriesId(row.int64(1)), row.text(2), row.text(3)});
                    }));
    DOGEAR_TRY(queryForIds(session,
                           u"SELECT bt.book_id, t.id, t.kind, t.name FROM book_tags bt "
                           u"JOIN tags t ON t.id = bt.tag_id WHERE bt.book_id IN (%1) "
                           u"ORDER BY bt.book_id, bt.position"_s,
                           ids, [&](const Row &row) {
                               if (Book *book = bookFor(row))
                                   book->tags.append({TagId(row.int64(1)),
                                                      tagKindFromCode(row.integer(2)),
                                                      row.text(3)});
                           }));
    DOGEAR_TRY(queryForIds(
        session, u"SELECT book_id, scheme, value FROM book_external_ids WHERE book_id IN (%1)"_s,
        ids, [&](const Row &row) {
            if (Book *book = bookFor(row))
                book->externalIds.insert(row.text(1), row.text(2));
        }));
    return queryForIds(session,
                       u"SELECT book_id, kind, url, label FROM book_links WHERE book_id IN (%1) "
                       u"ORDER BY book_id, position"_s,
                       ids, [&](const Row &row) {
                           if (Book *book = bookFor(row))
                               book->links.append({linkKindFromCode(row.integer(1)),
                                                   urlFromDb(row.text(2)), row.text(3)});
                       });
}

Error noSuch(QLatin1StringView what)
{
    return makeError(ErrorCode::NotFound, u"save book failed: there is no such %1"_s.arg(what));
}

struct Resolved {
    QList<Contributor> contributors;
    QList<SeriesMembership> series;
    QList<Tag> tags;
    QString authorSortKey;
};

Result<Resolved> resolveShared(Session &session, const Book &book)
{
    Resolved resolved;
    for (Contributor contributor : book.contributors) {
        if (!contributor.personId.isValid()) {
            const Result<PersonId> person = upsertPerson(session, contributor.name);
            if (!person)
                return person.error();
            contributor.personId = person.value();
        }
        bool found = false;
        QString sortKey;
        DOGEAR_TRY(session.query(u"SELECT name, sort_key FROM people WHERE id = ?"_s,
                                 {contributor.personId.value()}, SaveOperation,
                                 [&](const Row &row) {
                                     found = true;
                                     contributor.name = row.text(0);
                                     sortKey = row.text(1);
                                 }));
        if (!found)
            return noSuch("person"_L1);
        if (resolved.authorSortKey.isEmpty() && contributor.role == ContributorRole::Author)
            resolved.authorSortKey = sortKey;
        resolved.contributors.append(contributor);
    }

    QSet<qint64> seenSeries;
    for (SeriesMembership membership : book.series) {
        if (!membership.seriesId.isValid()) {
            const Result<SeriesId> series = upsertSeries(session, membership.name);
            if (!series)
                return series.error();
            membership.seriesId = series.value();
        }
        const Result<QVariant> name = session.scalar(u"SELECT name FROM series WHERE id = ?"_s,
                                                     {membership.seriesId.value()}, SaveOperation);
        if (!name)
            return name.error();
        if (name.value().isNull())
            return noSuch("series"_L1);
        membership.name = name.value().toString();
        if (!seenSeries.contains(membership.seriesId.value())) {
            seenSeries.insert(membership.seriesId.value());
            resolved.series.append(membership);
        }
    }

    QSet<qint64> seenTags;
    for (Tag tag : book.tags) {
        if (!tag.id.isValid()) {
            const Result<TagId> id = upsertTag(session, tag.kind, tag.name);
            if (!id)
                return id.error();
            tag.id = id.value();
        }
        bool found = false;
        DOGEAR_TRY(session.query(u"SELECT kind, name FROM tags WHERE id = ?"_s, {tag.id.value()},
                                 SaveOperation, [&](const Row &row) {
                                     found = true;
                                     tag.kind = tagKindFromCode(row.integer(0));
                                     tag.name = row.text(1);
                                 }));
        if (!found)
            return noSuch("tag"_L1);
        if (!seenTags.contains(tag.id.value())) {
            seenTags.insert(tag.id.value());
            resolved.tags.append(tag);
        }
    }
    return resolved;
}

QString searchText(const Book &book, const Resolved &resolved)
{
    QStringList parts = {nameKey(book.title), nameKey(book.subtitle)};
    for (const Contributor &contributor : resolved.contributors)
        parts.append(nameKey(contributor.name));
    for (const SeriesMembership &membership : resolved.series)
        parts.append(nameKey(membership.name));
    parts.removeAll(QString());
    return parts.join(u'\n');
}

QVariantList bookBindings(const Book &book, const Resolved &resolved)
{
    const QString sortSource = book.sortTitle.isEmpty() ? book.title : book.sortTitle;
    return {dbText(book.title),
            dbText(book.subtitle),
            dbText(book.sortTitle),
            dbText(book.description),
            dbText(book.language),
            dbText(book.publisher),
            book.year,
            book.durationMs,
            toCode(book.cover.source),
            dbText(book.cover.storeKey),
            toCode(book.sourceKind),
            dbUrl(book.rootUrl),
            optionalId(book.libraryRootId.value()),
            toCode(book.availability),
            dbText(book.fingerprint),
            dbTime(book.addedAt),
            dbText(text::sortKey(sortSource)),
            dbText(resolved.authorSortKey),
            dbText(searchText(book, resolved))};
}

Result<BookId> writeBookRow(Session &session, const Book &book, const Resolved &resolved)
{
    QVariantList bindings = bookBindings(book, resolved);
    if (!book.id.isValid()) {
        const auto inserted = session.execute(
            u"INSERT INTO books (title, subtitle, sort_title, description, language, publisher, "
            u"year, duration_ms, cover_source, cover_key, source_kind, root_url, "
            u"library_root_id, availability, fingerprint, added_at, sort_key, author_sort_key, "
            u"search_text) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
            bindings, SaveOperation);
        if (!inserted)
            return inserted.error();
        return BookId(inserted.value().lastInsertId);
    }

    bindings.append(book.id.value());
    const auto updated = session.execute(
        u"UPDATE books SET title = ?, subtitle = ?, sort_title = ?, description = ?, "
        u"language = ?, publisher = ?, year = ?, duration_ms = ?, cover_source = ?, "
        u"cover_key = ?, source_kind = ?, root_url = ?, library_root_id = ?, availability = ?, "
        u"fingerprint = ?, added_at = ?, sort_key = ?, author_sort_key = ?, search_text = ? "
        u"WHERE id = ?"_s,
        bindings, SaveOperation);
    if (!updated)
        return updated.error();
    if (updated.value().rowsAffected == 0)
        return noSuch("book"_L1);

    static const QStringList children = {
        u"chapters"_s,  u"book_contributors"_s, u"book_series"_s,
        u"book_tags"_s, u"book_external_ids"_s, u"book_links"_s,
    };
    for (const QString &table : children) {
        DOGEAR_TRY(session.execute(u"DELETE FROM %1 WHERE book_id = ?"_s.arg(table),
                                   {book.id.value()}, SaveOperation));
    }
    return book.id;
}

Result<void> writeLists(Session &session, BookId id, const BookRecord &record,
                        const Resolved &resolved)
{
    const qint64 bookId = id.value();
    for (qsizetype i = 0; i < record.chapters.size(); ++i) {
        const Chapter &chapter = record.chapters.at(i);
        DOGEAR_TRY(session.execute(
            u"INSERT INTO chapters (book_id, position, title, start_ms, end_ms, source) "
            u"VALUES (?, ?, ?, ?, ?, ?)"_s,
            {bookId, i, dbText(chapter.title), chapter.startMs, chapter.endMs,
             toCode(chapter.source)},
            SaveOperation));
    }
    for (qsizetype i = 0; i < resolved.contributors.size(); ++i) {
        const Contributor &contributor = resolved.contributors.at(i);
        DOGEAR_TRY(session.execute(
            u"INSERT INTO book_contributors (book_id, position, person_id, "
            u"role) VALUES (?, ?, ?, ?)"_s,
            {bookId, i, contributor.personId.value(), toCode(contributor.role)}, SaveOperation));
    }
    for (qsizetype i = 0; i < resolved.series.size(); ++i) {
        const SeriesMembership &membership = resolved.series.at(i);
        const double sortKey = membership.sequenceSortKey();
        DOGEAR_TRY(session.execute(
            u"INSERT INTO book_series (book_id, position, series_id, sequence, sequence_sort) "
            u"VALUES (?, ?, ?, ?, ?)"_s,
            {bookId, i, membership.seriesId.value(), dbText(membership.sequence),
             std::isnan(sortKey) ? QVariant() : QVariant(sortKey)},
            SaveOperation));
    }
    for (qsizetype i = 0; i < resolved.tags.size(); ++i) {
        DOGEAR_TRY(
            session.execute(u"INSERT INTO book_tags (book_id, position, tag_id) VALUES (?, ?, ?)"_s,
                            {bookId, i, resolved.tags.at(i).id.value()}, SaveOperation));
    }
    for (auto it = record.book.externalIds.cbegin(); it != record.book.externalIds.cend(); ++it) {
        DOGEAR_TRY(session.execute(
            u"INSERT INTO book_external_ids (book_id, scheme, value) VALUES (?, ?, ?)"_s,
            {bookId, dbText(it.key()), dbText(it.value())}, SaveOperation));
    }
    for (qsizetype i = 0; i < record.book.links.size(); ++i) {
        const Link &link = record.book.links.at(i);
        DOGEAR_TRY(session.execute(
            u"INSERT INTO book_links (book_id, position, kind, url, label) VALUES (?, ?, ?, ?, ?)"_s,
            {bookId, i, toCode(link.kind), dbUrl(link.url), dbText(link.label)}, SaveOperation));
    }
    return ok();
}

int strength(MetadataSource source)
{
    // Higher is stronger; mirrors the order documented in core/Metadata.h.
    switch (source) {
    case MetadataSource::User:
        return 7;
    case MetadataSource::Sidecar:
        return 6;
    case MetadataSource::Catalog:
        return 5;
    case MetadataSource::EmbeddedTags:
        return 4;
    case MetadataSource::OnlineLookup:
        return 3;
    case MetadataSource::Path:
        return 2;
    case MetadataSource::Inferred:
        return 1;
    }
    return 0;
}

/// Shared by people and series: find by alias or natural key, else create.
Result<qint64> upsertNamed(Session &session, const QString &table, const QString &aliasTable,
                           const QString &name, QLatin1StringView what)
{
    const QString key = nameKey(name);
    if (key.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"a %1 needs a name"_s.arg(what));
    if (!aliasTable.isEmpty()) {
        const Result<QVariant> alias = session.scalar(
            u"SELECT person_id FROM %1 WHERE name_key = ?"_s.arg(aliasTable), {key}, SaveOperation);
        if (!alias)
            return alias.error();
        if (!alias.value().isNull())
            return alias.value().toLongLong();
    }
    DOGEAR_TRY(session.execute(u"INSERT INTO %1 (name, name_key) VALUES (?, ?) "
                               u"ON CONFLICT (name_key) DO NOTHING"_s.arg(table),
                               {name.simplified(), key}, SaveOperation));
    const Result<QVariant> id =
        session.scalar(u"SELECT id FROM %1 WHERE name_key = ?"_s.arg(table), {key}, SaveOperation);
    if (!id)
        return id.error();
    return id.value().toLongLong();
}

} // namespace

Result<QList<qint64>> selectIds(Session &session, const QString &sql, const QVariantList &bindings,
                                StatementCache cache)
{
    QList<qint64> ids;
    DOGEAR_TRY(session.query(
        sql, bindings, LoadOperation, [&](const Row &row) { ids.append(row.int64(0)); }, cache));
    return ids;
}

QString bookColumns()
{
    return u"b.id, b.title, b.subtitle, b.sort_title, b.description, b.language, b.publisher, "
           u"b.year, b.duration_ms, b.cover_source, b.cover_key, b.source_kind, b.root_url, "
           u"b.library_root_id, b.availability, b.fingerprint, b.added_at"_s;
}

Book readBook(const Row &row, int first)
{
    Book book;
    book.id = BookId(row.int64(first));
    book.title = row.text(first + 1);
    book.subtitle = row.text(first + 2);
    book.sortTitle = row.text(first + 3);
    book.description = row.text(first + 4);
    book.language = row.text(first + 5);
    book.publisher = row.text(first + 6);
    book.year = row.integer(first + 7);
    book.durationMs = row.int64(first + 8);
    book.cover.source = coverSourceFromCode(row.integer(first + 9));
    book.cover.storeKey = row.text(first + 10);
    book.sourceKind = bookSourceKindFromCode(row.integer(first + 11));
    book.rootUrl = urlFromDb(row.text(first + 12));
    book.libraryRootId = LibraryRootId(row.int64(first + 13));
    book.availability = availabilityFromCode(row.integer(first + 14));
    book.fingerprint = row.text(first + 15);
    book.addedAt = timeFromDb(row.value(first + 16));
    return book;
}

Result<QHash<qint64, Book>> loadBooks(Session &session, const QList<qint64> &ids)
{
    QHash<qint64, Book> books;
    books.reserve(ids.size());
    for (qsizetype start = 0; start < ids.size(); start += IdsPerStatement)
        DOGEAR_TRY(loadChunk(session, ids.mid(start, IdsPerStatement), books));
    return books;
}

Result<QList<Book>> loadBooksInOrder(Session &session, const QList<qint64> &ids)
{
    const Result<QHash<qint64, Book>> books = loadBooks(session, ids);
    if (!books)
        return books.error();
    QList<Book> ordered;
    ordered.reserve(ids.size());
    for (const qint64 id : ids) {
        if (const auto found = books.value().constFind(id); found != books.value().cend())
            ordered.append(found.value());
    }
    return ordered;
}

Result<Book> loadBook(Session &session, BookId id)
{
    const Result<QHash<qint64, Book>> books = loadBooks(session, {id.value()});
    if (!books)
        return books.error();
    if (!books.value().contains(id.value()))
        return makeError(ErrorCode::NotFound, u"load book failed: there is no such book"_s);
    return books.value().value(id.value());
}

Result<QList<Track>> loadTracks(Session &session, BookId id)
{
    QList<Track> tracks;
    DOGEAR_TRY(session.query(
        u"SELECT id, book_id, position, relative_path, url, title, duration_ms, size_bytes, "
        u"fingerprint FROM tracks WHERE book_id = ? ORDER BY position"_s,
        {id.value()}, "load tracks"_L1, [&](const Row &row) {
            Track track;
            track.id = TrackId(row.int64(0));
            track.bookId = BookId(row.int64(1));
            track.index = row.integer(2);
            track.relativePath = row.text(3);
            track.url = urlFromDb(row.text(4));
            track.title = row.text(5);
            track.durationMs = row.int64(6);
            track.sizeBytes = row.int64(7);
            track.fingerprint = row.text(8);
            tracks.append(track);
        }));
    return tracks;
}

Result<QList<Chapter>> loadChapters(Session &session, BookId id)
{
    QList<Chapter> chapters;
    DOGEAR_TRY(session.query(
        u"SELECT position, title, start_ms, end_ms, source FROM chapters WHERE book_id = ? "
        u"ORDER BY position"_s,
        {id.value()}, "load chapters"_L1, [&](const Row &row) {
            chapters.append({row.integer(0), row.text(1), row.int64(2), row.int64(3),
                             chapterSourceFromCode(row.integer(4))});
        }));
    return chapters;
}

Result<QList<FieldProvenance>> loadProvenance(Session &session, BookId id)
{
    QList<FieldProvenance> provenance;
    DOGEAR_TRY(session.query(u"SELECT field, source, confidence, locked FROM "
                             u"book_field_provenance WHERE book_id = ? ORDER BY field"_s,
                             {id.value()}, "load provenance"_L1, [&](const Row &row) {
                                 provenance.append({row.text(0),
                                                    metadataSourceFromCode(row.integer(1)),
                                                    row.real(2), row.boolean(3)});
                             }));
    return provenance;
}

Result<BookRecord> loadRecord(Session &session, BookId id)
{
    BookRecord record;
    Result<Book> book = loadBook(session, id);
    if (!book)
        return book.error();
    record.book = std::move(book).value();
    Result<QList<Track>> tracks = loadTracks(session, id);
    if (!tracks)
        return tracks.error();
    record.tracks = std::move(tracks).value();
    Result<QList<Chapter>> chapters = loadChapters(session, id);
    if (!chapters)
        return chapters.error();
    record.chapters = std::move(chapters).value();
    Result<QList<FieldProvenance>> provenance = loadProvenance(session, id);
    if (!provenance)
        return provenance.error();
    record.provenance = std::move(provenance).value();
    return record;
}

Result<BookId> writeRecord(Session &session, const BookRecord &record)
{
    if (record.book.rootUrl.isEmpty() || !record.book.rootUrl.isValid())
        return makeError(ErrorCode::InvalidArgument, u"a book needs a valid root URL"_s);

    const Result<Resolved> resolved = resolveShared(session, record.book);
    if (!resolved)
        return resolved.error();
    const Result<BookId> id = writeBookRow(session, record.book, resolved.value());
    if (!id)
        return id.error();
    DOGEAR_TRY(writeLists(session, id.value(), record, resolved.value()));
    DOGEAR_TRY(writeTracks(session, id.value(), record.tracks));
    for (const FieldProvenance &provenance : record.provenance)
        DOGEAR_TRY(applyProvenance(session, id.value(), provenance, false));
    return id;
}

Result<void> writeTracks(Session &session, BookId id, const QList<Track> &tracks)
{
    constexpr auto Operation = "save tracks"_L1;
    DOGEAR_TRY(session.execute(u"DELETE FROM tracks WHERE book_id = ?"_s, {id.value()}, Operation));
    for (qsizetype i = 0; i < tracks.size(); ++i) {
        const Track &track = tracks.at(i);
        DOGEAR_TRY(session.execute(
            u"INSERT INTO tracks (id, book_id, position, relative_path, url, title, duration_ms, "
            u"size_bytes, fingerprint) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
            {optionalId(track.id.value()), id.value(), i, dbText(track.relativePath),
             dbUrl(track.url), dbText(track.title), track.durationMs, track.sizeBytes,
             dbText(track.fingerprint)},
            Operation));
    }
    return ok();
}

Result<PersonId> upsertPerson(Session &session, const QString &name)
{
    const Result<qint64> id =
        upsertNamed(session, u"people"_s, u"person_aliases"_s, name, "person"_L1);
    if (!id)
        return id.error();
    // A new person sorts by name until someone sets a sort name.
    DOGEAR_TRY(session.execute(u"UPDATE people SET sort_key = name_key WHERE id = ? AND "
                               u"sort_key = ''"_s,
                               {id.value()}, SaveOperation));
    return PersonId(id.value());
}

Result<SeriesId> upsertSeries(Session &session, const QString &name)
{
    const Result<qint64> id = upsertNamed(session, u"series"_s, QString(), name, "series"_L1);
    if (!id)
        return id.error();
    return SeriesId(id.value());
}

Result<TagId> upsertTag(Session &session, TagKind kind, const QString &name)
{
    const QString key = nameKey(name);
    if (key.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"a tag needs a name"_s);
    DOGEAR_TRY(session.execute(u"INSERT INTO tags (kind, name, name_key) VALUES (?, ?, ?) "
                               u"ON CONFLICT (kind, name_key) DO NOTHING"_s,
                               {toCode(kind), name.simplified(), key}, SaveOperation));
    const Result<QVariant> id =
        session.scalar(u"SELECT id FROM tags WHERE kind = ? AND name_key = ?"_s,
                       {toCode(kind), key}, SaveOperation);
    if (!id)
        return id.error();
    return TagId(id.value().toLongLong());
}

Result<std::optional<FieldProvenance>> storedProvenance(Session &session, BookId id,
                                                        const QString &field)
{
    std::optional<FieldProvenance> stored;
    DOGEAR_TRY(session.query(u"SELECT field, source, confidence, locked FROM "
                             u"book_field_provenance WHERE book_id = ? AND field = ?"_s,
                             {id.value(), field}, "load provenance"_L1, [&](const Row &row) {
                                 stored = FieldProvenance{row.text(0),
                                                          metadataSourceFromCode(row.integer(1)),
                                                          row.real(2), row.boolean(3)};
                             }));
    return stored;
}

bool mayReplace(const std::optional<FieldProvenance> &stored, const FieldProvenance &incoming)
{
    if (!stored)
        return true;
    if (incoming.source == MetadataSource::User)
        return true; // the user's own edits always win (OB-16)
    if (stored->locked)
        return false;
    return strength(incoming.source) >= strength(stored->source);
}

Result<bool> applyProvenance(Session &session, BookId id, const FieldProvenance &incoming,
                             bool force)
{
    if (incoming.field.isEmpty() || !(incoming.confidence >= 0.0 && incoming.confidence <= 1.0)) {
        return makeError(ErrorCode::InvalidArgument,
                         u"provenance needs a field name and a confidence between 0 and 1"_s);
    }
    if (!force) {
        const Result<std::optional<FieldProvenance>> stored =
            storedProvenance(session, id, incoming.field);
        if (!stored)
            return stored.error();
        if (!mayReplace(stored.value(), incoming))
            return false;
    }
    constexpr auto Operation = "save provenance"_L1;
    const auto written = session.execute(
        u"INSERT INTO book_field_provenance (book_id, field, source, confidence, locked) "
        u"VALUES (?, ?, ?, ?, ?) ON CONFLICT (book_id, field) DO UPDATE SET "
        u"source = excluded.source, confidence = excluded.confidence, locked = excluded.locked"_s,
        {id.value(), incoming.field, toCode(incoming.source), incoming.confidence,
         incoming.locked ? 1 : 0},
        Operation);
    if (!written) {
        if (written.error().code == ErrorCode::NotFound)
            return makeError(ErrorCode::NotFound,
                             u"save provenance failed: there is no such book"_s);
        return written.error();
    }
    return true;
}

} // namespace dogear::storage::detail
