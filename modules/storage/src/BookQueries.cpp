// SPDX-License-Identifier: MIT
// The library screen's query: BookRepository::list() and count().
#include <akroa/storage/BookRepository.h>

#include "BookStore.h"
#include "Codes.h"
#include "Keys.h"
#include "Rows.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace akroa::storage {

using detail::Row;
using detail::Session;

namespace {

constexpr auto ListOperation = "list books"_L1;

struct SqlParts {
    QString from;
    QString where;
    QVariantList bindings;
};

Result<SqlParts> buildParts(const LibraryQuery &query, ListenerId listener)
{
    SqlParts parts;
    parts.from = u"books b "
                 u"LEFT JOIN progress p ON p.book_id = b.id AND p.listener_id = ? "
                 u"LEFT JOIN library_roots r ON r.id = b.library_root_id"_s;
    parts.bindings.append(listener);
    if (query.series.isValid()) {
        parts.from += u" JOIN book_series bs ON bs.book_id = b.id AND bs.series_id = ?"_s;
        parts.bindings.append(query.series.value());
    } else if (query.sort == LibrarySort::SeriesSequence) {
        return makeError(ErrorCode::InvalidArgument, u"sorting by sequence needs a series"_s);
    }

    QStringList conditions = {u"b.binned_at IS NULL"_s};
    const QStringList words = detail::nameKey(query.text).split(u' ', Qt::SkipEmptyParts);
    for (const QString &word : words) {
        conditions.append(u"b.search_text LIKE ? ESCAPE '\\'"_s);
        parts.bindings.append(QString(u'%' + detail::likeEscaped(word) + u'%'));
    }
    if (query.status) {
        conditions.append(u"COALESCE(p.status, 0) = ?"_s);
        parts.bindings.append(detail::toCode(*query.status));
    }
    if (query.availability) {
        conditions.append(u"b.availability = ?"_s);
        parts.bindings.append(detail::toCode(*query.availability));
    }
    if (query.sourceKind) {
        conditions.append(u"b.source_kind = ?"_s);
        parts.bindings.append(detail::toCode(*query.sourceKind));
    }
    if (query.tag.isValid()) {
        conditions.append(u"EXISTS (SELECT 1 FROM book_tags bt "
                          u"WHERE bt.book_id = b.id AND bt.tag_id = ?)"_s);
        parts.bindings.append(query.tag.value());
    }
    if (query.person.isValid()) {
        QString condition = u"EXISTS (SELECT 1 FROM book_contributors bc "
                            u"WHERE bc.book_id = b.id AND bc.person_id = ?"_s;
        parts.bindings.append(query.person.value());
        if (query.personRole) {
            condition += u" AND bc.role = ?"_s;
            parts.bindings.append(detail::toCode(*query.personRole));
        }
        conditions.append(condition + u')');
    }
    if (query.libraryRoot.isValid()) {
        conditions.append(u"b.library_root_id = ?"_s);
        parts.bindings.append(query.libraryRoot.value());
    }
    if (!query.includeSetAside)
        conditions.append(u"COALESCE(p.set_aside, 0) = 0"_s);
    parts.where = conditions.join(" AND "_L1);
    return parts;
}

QString orderBy(LibrarySort sort, bool descending, bool titleAsWritten)
{
    static_assert(detail::toCode(ReadingStatus::Finished) == 2,
                  "the Progress ordering spells out the code of ReadingStatus::Finished");
    const QString direction = descending ? u" DESC"_s : QString();
    switch (sort) {
    case LibrarySort::Title:
        // search_text begins with the folded title, articles included.
        if (titleAsWritten)
            return u"b.search_text%1, b.id%1"_s.arg(direction);
        return u"b.sort_key%1, b.id%1"_s.arg(direction);
    case LibrarySort::Author:
        return u"b.author_sort_key = '', b.author_sort_key%1, b.sort_key, b.id"_s.arg(direction);
    case LibrarySort::AddedAt:
        return u"b.added_at IS NULL, b.added_at%1, b.id%1"_s.arg(direction);
    case LibrarySort::LastPlayed:
        return u"p.last_played_at IS NULL, p.last_played_at%1, b.sort_key, b.id"_s.arg(direction);
    case LibrarySort::LastFinished:
        return u"p.finished_at IS NULL, p.finished_at%1, b.sort_key, b.id"_s.arg(direction);
    case LibrarySort::Duration:
        return u"b.duration_ms%1, b.sort_key, b.id"_s.arg(direction);
    case LibrarySort::Progress:
        return u"CASE WHEN p.status = 2 THEN 1.0 ELSE COALESCE(CAST(p.position_ms AS REAL) "
               u"/ NULLIF(b.duration_ms, 0), 0.0) END%1, b.sort_key, b.id"_s.arg(direction);
    case LibrarySort::SeriesSequence:
        return u"bs.sequence_sort IS NULL, bs.sequence_sort%1, bs.sequence%1, b.sort_key, b.id"_s
            .arg(direction);
    }
    return u"b.sort_key, b.id"_s;
}

struct EntryRow {
    qint64 bookId = 0;
    std::optional<Progress> progress;
    bool setAside = false;
    bool offline = false;
};

} // namespace

Result<QList<LibraryEntry>> BookRepository::list(const LibraryQuery &query) const
{
    const Result<SqlParts> parts = buildParts(query, m_listenerId);
    if (!parts)
        return parts.error();
    const QString sql =
        u"SELECT b.id, %1, COALESCE(p.set_aside, 0), COALESCE(r.reachable, 1) FROM %2 WHERE %3 "
        u"ORDER BY %4 LIMIT ? OFFSET ?"_s.arg(
            detail::progressColumns("p"_L1), parts.value().from, parts.value().where,
            orderBy(query.sort, query.descending, query.titleAsWritten));
    QVariantList bindings = parts.value().bindings;
    bindings << query.limit << std::max(0, query.offset);

    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<QList<LibraryEntry>> {
            QList<EntryRow> rows;
            AKROA_TRY(session.query(
                sql, bindings, ListOperation,
                [&](const Row &row) {
                    EntryRow entry;
                    entry.bookId = row.int64(0);
                    if (!row.isNull(1))
                        entry.progress = detail::readProgress(row, 1);
                    entry.setAside = row.boolean(1 + detail::ProgressColumnCount);
                    entry.offline = !row.boolean(2 + detail::ProgressColumnCount);
                    rows.append(std::move(entry));
                },
                detail::StatementCache::Transient));

            QList<qint64> ids;
            ids.reserve(rows.size());
            for (const EntryRow &row : rows)
                ids.append(row.bookId);
            const Result<QHash<qint64, Book>> books = detail::loadBooks(session, ids);
            if (!books)
                return books.error();

            QList<LibraryEntry> entries;
            entries.reserve(rows.size());
            for (EntryRow &row : rows) {
                entries.append({books.value().value(row.bookId), std::move(row.progress),
                                row.setAside, row.offline});
            }
            return entries;
        });
}

Result<int> BookRepository::count(const LibraryQuery &query) const
{
    const Result<SqlParts> parts = buildParts(query, m_listenerId);
    if (!parts)
        return parts.error();
    return detail::withSession(m_database, [&](Session &session) -> Result<int> {
        const Result<QVariant> counted = session.scalar(
            u"SELECT COUNT(*) FROM %1 WHERE %2"_s.arg(parts.value().from, parts.value().where),
            parts.value().bindings, "count books"_L1, detail::StatementCache::Transient);
        if (!counted)
            return counted.error();
        return counted.value().toInt();
    });
}

} // namespace akroa::storage
