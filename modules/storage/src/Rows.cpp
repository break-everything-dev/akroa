// SPDX-License-Identifier: GPL-3.0-or-later
#include "Rows.h"

#include "Codes.h"
#include "Convert.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

namespace {

QString prefixed(const QStringList &columns, QLatin1StringView alias)
{
    if (alias.isEmpty())
        return columns.join(", "_L1);
    QStringList qualified;
    for (const QString &column : columns)
        qualified.append(alias + u'.' + column);
    return qualified.join(", "_L1);
}

} // namespace

QString progressColumns(QLatin1StringView alias)
{
    static const QStringList columns = {
        u"book_id"_s,
        u"position_ms"_s,
        u"track_index"_s,
        u"track_position_ms"_s,
        u"track_fingerprint"_s,
        u"furthest_position_ms"_s,
        u"speed"_s,
        u"status"_s,
        u"times_finished"_s,
        u"started_at"_s,
        u"last_played_at"_s,
        u"finished_at"_s,
    };
    Q_ASSERT(columns.size() == ProgressColumnCount);
    return prefixed(columns, alias);
}

Progress readProgress(const Row &row, int first)
{
    Progress progress;
    progress.bookId = BookId(row.int64(first));
    progress.positionMs = row.int64(first + 1);
    progress.trackIndex = row.integer(first + 2);
    progress.trackPositionMs = row.int64(first + 3);
    progress.trackFingerprint = row.text(first + 4);
    progress.furthestPositionMs = row.int64(first + 5);
    progress.speed = row.real(first + 6);
    progress.status = readingStatusFromCode(row.integer(first + 7));
    progress.timesFinished = row.integer(first + 8);
    progress.startedAt = timeFromDb(row.value(first + 9));
    progress.lastPlayedAt = timeFromDb(row.value(first + 10));
    progress.finishedAt = timeFromDb(row.value(first + 11));
    return progress;
}

QString eventColumns()
{
    return u"id, book_id, kind, from_ms, to_ms, speed, started_at, ended_at"_s;
}

ListeningEvent readEvent(const Row &row)
{
    ListeningEvent event;
    event.id = ListeningEventId(row.int64(0));
    event.bookId = BookId(row.int64(1));
    event.kind = listeningEventKindFromCode(row.integer(2));
    event.fromMs = row.int64(3);
    event.toMs = row.int64(4);
    event.speed = row.real(5);
    event.startedAt = timeFromDb(row.value(6));
    event.endedAt = timeFromDb(row.value(7));
    return event;
}

Result<void> insertEvent(Session &session, ListenerId listener, const ListeningEvent &event)
{
    constexpr auto Operation = "append listening event"_L1;
    const auto inserted = session.execute(
        u"INSERT INTO listening_events "
        u"(listener_id, book_id, kind, from_ms, to_ms, speed, started_at, ended_at) "
        u"VALUES (?, ?, ?, ?, ?, ?, ?, ?)"_s,
        {listener, event.bookId.value(), toCode(event.kind), event.fromMs, event.toMs, event.speed,
         dbTime(event.startedAt), dbTime(event.endedAt)},
        Operation);
    if (!inserted)
        return orNoSuchBook(inserted.error(), Operation);
    return ok();
}

Result<void> requireBook(Session &session, BookId bookId, QLatin1StringView operation)
{
    const Result<QVariant> found =
        session.scalar(u"SELECT 1 FROM books WHERE id = ?"_s, {bookId.value()}, operation);
    if (!found)
        return found.error();
    if (found.value().isNull())
        return makeError(ErrorCode::NotFound, u"%1 failed: there is no such book"_s.arg(operation));
    return ok();
}

Error orNoSuchBook(const Error &error, QLatin1StringView operation)
{
    if (error.code != ErrorCode::NotFound)
        return error;
    return makeError(ErrorCode::NotFound, u"%1 failed: there is no such book"_s.arg(operation));
}

} // namespace dogear::storage::detail
