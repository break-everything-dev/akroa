// SPDX-License-Identifier: MIT
#include <akroa/storage/ProgressRepository.h>

#include "Codes.h"
#include "Convert.h"
#include "Rows.h"
#include "Session.h"
#include "Try.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace akroa::storage {

using detail::Row;
using detail::Session;

namespace {

constexpr auto SaveOperation = "save progress"_L1;
constexpr auto LoadOperation = "load progress"_L1;
constexpr double NormalSpeed = 1.0;

struct StoredProgress {
    Progress progress;
    /// Status and finish date from before the book became Finished; null
    /// when the book is not finished or had no progress row before.
    QVariant statusBeforeFinish;
    QVariant finishedAtBeforeFinish;
};

Result<void> validate(const Progress &progress)
{
    if (!progress.bookId.isValid())
        return makeError(ErrorCode::InvalidArgument, u"progress has no book id"_s);
    if (progress.positionMs < 0 || progress.trackIndex < 0 || progress.trackPositionMs < 0
        || progress.furthestPositionMs < 0 || progress.timesFinished < 0) {
        return makeError(ErrorCode::InvalidArgument,
                         u"progress has a negative position or count"_s);
    }
    if (!std::isfinite(progress.speed) || progress.speed < 0.0)
        return makeError(ErrorCode::InvalidArgument, u"progress has an invalid speed"_s);
    return ok();
}

// The status is stored as given. A book only becomes "in progress" after
// 10 s of listening (LR-RES-8, decided by playback's ProgressTracker); a
// sampled or seeked book keeps its position but stays "not started".
Result<void> writeProgress(Session &session, ListenerId listener, const Progress &progress)
{
    static_assert(detail::toCode(ReadingStatus::Finished) == 2,
                  "the statement below spells out the code of ReadingStatus::Finished");
    // One statement, so the hot path (a save every few seconds) is a single
    // small transaction. furthest_position_ms only ever grows.
    // status_before_finish remembers what a completion replaced.
    const auto written = session.execute(
        uR"(INSERT INTO progress (listener_id, book_id, position_ms, track_index,
                track_position_ms, track_fingerprint, furthest_position_ms, speed, status,
                times_finished, started_at, last_played_at, finished_at)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT (listener_id, book_id) DO UPDATE SET
                position_ms = excluded.position_ms,
                track_index = excluded.track_index,
                track_position_ms = excluded.track_position_ms,
                track_fingerprint = excluded.track_fingerprint,
                furthest_position_ms =
                    MAX(progress.furthest_position_ms, excluded.furthest_position_ms),
                speed = excluded.speed,
                status_before_finish = CASE
                    WHEN excluded.status = 2 AND progress.status <> 2 THEN progress.status
                    WHEN excluded.status = 2 THEN progress.status_before_finish
                    ELSE NULL END,
                finished_at_before_finish = CASE
                    WHEN excluded.status = 2 AND progress.status <> 2 THEN progress.finished_at
                    WHEN excluded.status = 2 THEN progress.finished_at_before_finish
                    ELSE NULL END,
                status = excluded.status,
                times_finished = excluded.times_finished,
                started_at = excluded.started_at,
                last_played_at = excluded.last_played_at,
                finished_at = excluded.finished_at)"_s,
        {listener, progress.bookId.value(), progress.positionMs, progress.trackIndex,
         progress.trackPositionMs, detail::dbText(progress.trackFingerprint),
         progress.furthestPositionMs, progress.speed, detail::toCode(progress.status),
         progress.timesFinished, detail::dbTime(progress.startedAt),
         detail::dbTime(progress.lastPlayedAt), detail::dbTime(progress.finishedAt)},
        SaveOperation);
    if (!written)
        return detail::orNoSuchBook(written.error(), SaveOperation);
    return ok();
}

Result<std::optional<StoredProgress>> readStored(Session &session, ListenerId listener,
                                                 BookId bookId)
{
    std::optional<StoredProgress> stored;
    AKROA_TRY(
        session.query(u"SELECT %1, status_before_finish, finished_at_before_finish FROM progress "
                      u"WHERE listener_id = ? AND book_id = ?"_s.arg(detail::progressColumns()),
                      {listener, bookId.value()}, LoadOperation, [&](const Row &row) {
                          stored = StoredProgress{detail::readProgress(row),
                                                  row.value(detail::ProgressColumnCount),
                                                  row.value(detail::ProgressColumnCount + 1)};
                      }));
    return stored;
}

/// Stored progress, or a blank one when the book was never opened.
Result<StoredProgress> readStoredOrBlank(Session &session, ListenerId listener, BookId bookId)
{
    Result<std::optional<StoredProgress>> stored = readStored(session, listener, bookId);
    if (!stored)
        return stored.error();
    if (stored.value())
        return *stored.value();
    StoredProgress blank;
    blank.progress.bookId = bookId;
    return blank;
}

ListeningEvent statusEvent(const Progress &before, ListeningEventKind kind, qint64 toMs,
                           const QDateTime &at)
{
    ListeningEvent event;
    event.bookId = before.bookId;
    event.kind = kind;
    event.fromMs = before.positionMs;
    event.toMs = toMs;
    event.speed = before.speed > 0.0 ? before.speed : NormalSpeed;
    event.startedAt = at;
    event.endedAt = at;
    return event;
}

/// Completions that still stand, oldest first: every MarkedUnfinished event
/// cancels the completion before it.
Result<QList<QDateTime>> standingFinishDates(Session &session, ListenerId listener, BookId bookId)
{
    QList<QDateTime> dates;
    AKROA_TRY(session.query(u"SELECT kind, started_at FROM listening_events "
                            u"WHERE book_id = ? AND listener_id = ? AND kind IN (?, ?, ?) "
                            u"ORDER BY started_at, id"_s,
                            {bookId.value(), listener, detail::toCode(ListeningEventKind::Finished),
                             detail::toCode(ListeningEventKind::MarkedFinished),
                             detail::toCode(ListeningEventKind::MarkedUnfinished)},
                            "read finish dates"_L1, [&](const Row &row) {
                                const ListeningEventKind kind =
                                    detail::listeningEventKindFromCode(row.integer(0));
                                if (kind != ListeningEventKind::MarkedUnfinished)
                                    dates.append(detail::timeFromDb(row.value(1)));
                                else if (!dates.isEmpty())
                                    dates.removeLast();
                            }));
    return dates;
}

Result<ProgressChange> markOneFinished(Session &session, ListenerId listener, BookId bookId,
                                       const QDateTime &at)
{
    const Result<StoredProgress> stored = readStoredOrBlank(session, listener, bookId);
    if (!stored)
        return stored.error();
    ProgressChange change{stored.value().progress, stored.value().progress};
    if (change.before.status == ReadingStatus::Finished)
        return change;

    change.after.status = ReadingStatus::Finished;
    change.after.timesFinished += 1;
    change.after.finishedAt = at;
    AKROA_TRY(writeProgress(session, listener, change.after));
    AKROA_TRY(detail::insertEvent(session, listener,
                                  statusEvent(change.before, ListeningEventKind::MarkedFinished,
                                              change.before.positionMs, at)));
    return change;
}

Result<ProgressChange> markOneUnfinished(Session &session, ListenerId listener, BookId bookId,
                                         const QDateTime &at)
{
    const Result<StoredProgress> stored = readStoredOrBlank(session, listener, bookId);
    if (!stored)
        return stored.error();
    ProgressChange change{stored.value().progress, stored.value().progress};
    const Progress &before = change.before;
    if (before.status != ReadingStatus::Finished)
        return change;

    const bool everPlayed = before.positionMs > 0 || before.furthestPositionMs > 0;
    const ReadingStatus fallback =
        everPlayed ? ReadingStatus::InProgress : ReadingStatus::NotStarted;
    const QVariant &remembered = stored.value().statusBeforeFinish;
    change.after.status =
        remembered.isNull() ? fallback : detail::readingStatusFromCode(remembered.toInt());
    change.after.timesFinished = std::max(0, before.timesFinished - 1);

    AKROA_TRY(detail::insertEvent(
        session, listener,
        statusEvent(before, ListeningEventKind::MarkedUnfinished, before.positionMs, at)));
    if (!remembered.isNull()) {
        // The progress row saw the completion happen: restore exactly.
        change.after.finishedAt = detail::timeFromDb(stored.value().finishedAtBeforeFinish);
    } else {
        const Result<QList<QDateTime>> standing = standingFinishDates(session, listener, bookId);
        if (!standing)
            return standing.error();
        if (!standing.value().isEmpty())
            change.after.finishedAt = standing.value().constLast();
        else if (change.after.timesFinished == 0)
            change.after.finishedAt = QDateTime();
        // else: completions older than the history; keep the date we have.
    }

    AKROA_TRY(writeProgress(session, listener, change.after));
    return change;
}

Result<ProgressChange> restartOne(Session &session, ListenerId listener, BookId bookId,
                                  const QDateTime &at)
{
    const Result<StoredProgress> stored = readStoredOrBlank(session, listener, bookId);
    if (!stored)
        return stored.error();
    ProgressChange change{stored.value().progress, stored.value().progress};
    const Progress &before = change.before;
    const bool untouched = before.status == ReadingStatus::NotStarted && before.positionMs == 0
        && before.furthestPositionMs == 0 && before.trackIndex == 0 && before.trackPositionMs == 0;
    if (untouched)
        return change;

    const Result<QVariant> firstTrack =
        session.scalar(u"SELECT fingerprint FROM tracks WHERE book_id = ? AND position = 0"_s,
                       {bookId.value()}, "restart book"_L1);
    if (!firstTrack)
        return firstTrack.error();

    change.after.positionMs = 0;
    change.after.trackIndex = 0;
    change.after.trackPositionMs = 0;
    change.after.trackFingerprint = firstTrack.value().toString();
    change.after.status = ReadingStatus::InProgress;
    AKROA_TRY(writeProgress(session, listener, change.after));
    AKROA_TRY(detail::insertEvent(session, listener,
                                  statusEvent(before, ListeningEventKind::Restarted, 0, at)));
    return change;
}

using StatusOperation = Result<ProgressChange> (*)(Session &, ListenerId, BookId,
                                                   const QDateTime &);

/// Applies @p operation to every book in one transaction: all or nothing.
Result<QList<ProgressChange>> applyToAll(const Database &database, ListenerId listener,
                                         const QList<BookId> &bookIds, const QDateTime &at,
                                         QLatin1StringView name, StatusOperation operation)
{
    if (!at.isValid())
        return makeError(ErrorCode::InvalidArgument, u"%1 needs a valid time"_s.arg(name));
    const QDateTime when = detail::canonicalTime(at);
    return detail::inWriteTransaction(
        database, [&](Session &session) -> Result<QList<ProgressChange>> {
            QList<ProgressChange> changes;
            changes.reserve(bookIds.size());
            for (const BookId bookId : bookIds) {
                AKROA_TRY(detail::requireBook(session, bookId, name));
                Result<ProgressChange> change = operation(session, listener, bookId, when);
                if (!change)
                    return change.error();
                changes.append(std::move(change).value());
            }
            return changes;
        });
}

} // namespace

ProgressRepository::ProgressRepository(Database &database, ListenerId listenerId)
    : m_database(database)
    , m_listenerId(listenerId)
{
}

Result<std::optional<Progress>> ProgressRepository::load(BookId bookId) const
{
    return detail::withSession(m_database,
                               [&](Session &session) -> Result<std::optional<Progress>> {
                                   const Result<std::optional<StoredProgress>> stored =
                                       readStored(session, m_listenerId, bookId);
                                   if (!stored)
                                       return stored.error();
                                   if (!stored.value())
                                       return std::optional<Progress>();
                                   return std::optional<Progress>(stored.value()->progress);
                               });
}

Result<void> ProgressRepository::save(const Progress &progress)
{
    AKROA_TRY(validate(progress));
    return detail::withSession(m_database, [&](Session &session) {
        return writeProgress(session, m_listenerId, progress);
    });
}

Result<void> ProgressRepository::appendEvent(const ListeningEvent &event)
{
    if (!event.bookId.isValid() || !event.startedAt.isValid() || !std::isfinite(event.speed)) {
        return makeError(ErrorCode::InvalidArgument,
                         u"a listening event needs a book, a start time and a finite speed"_s);
    }
    return detail::withSession(m_database, [&](Session &session) {
        return detail::insertEvent(session, m_listenerId, event);
    });
}

Result<QList<ProgressChange>> ProgressRepository::markFinished(const QList<BookId> &bookIds,
                                                               const QDateTime &at)
{
    return applyToAll(m_database, m_listenerId, bookIds, at, "mark finished"_L1, &markOneFinished);
}

Result<QList<ProgressChange>> ProgressRepository::markUnfinished(const QList<BookId> &bookIds,
                                                                 const QDateTime &at)
{
    return applyToAll(m_database, m_listenerId, bookIds, at, "mark unfinished"_L1,
                      &markOneUnfinished);
}

Result<ProgressChange> ProgressRepository::restart(BookId bookId, const QDateTime &at)
{
    Result<QList<ProgressChange>> changes =
        applyToAll(m_database, m_listenerId, {bookId}, at, "restart book"_L1, &restartOne);
    if (!changes)
        return changes.error();
    return changes.value().constFirst();
}

Result<QList<QDateTime>> ProgressRepository::finishDates(BookId bookId) const
{
    return detail::withSession(m_database, [&](Session &session) {
        return standingFinishDates(session, m_listenerId, bookId);
    });
}

Result<void> ProgressRepository::clearAll()
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        for (const QLatin1StringView table :
             {"progress"_L1, "bookmarks"_L1, "listening_events"_L1}) {
            AKROA_TRY(session.execute(u"DELETE FROM %1 WHERE listener_id = ?"_s.arg(table),
                                      {m_listenerId}, "clear history"_L1));
        }
        return ok();
    });
}

Result<void> ProgressRepository::setAside(const QList<BookId> &bookIds, bool aside)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        for (const BookId bookId : bookIds) {
            AKROA_TRY(session.execute(
                u"UPDATE progress SET set_aside = ? WHERE listener_id = ? AND book_id = ?"_s,
                {aside ? 1 : 0, m_listenerId, bookId.value()}, "set book aside"_L1));
        }
        return ok();
    });
}

Result<bool> ProgressRepository::isSetAside(BookId bookId) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<bool> {
        const Result<QVariant> aside = session.scalar(
            u"SELECT set_aside FROM progress WHERE listener_id = ? AND book_id = ?"_s,
            {m_listenerId, bookId.value()}, "read set-aside flag"_L1);
        if (!aside)
            return aside.error();
        return aside.value().toInt() != 0;
    });
}

} // namespace akroa::storage
