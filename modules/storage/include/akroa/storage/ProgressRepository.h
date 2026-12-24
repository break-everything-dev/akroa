// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Ids.h>
#include <akroa/core/Progress.h>
#include <akroa/core/ports/ProgressStore.h>
#include <akroa/storage/Listener.h>

#include <QDateTime>
#include <QList>

namespace akroa::storage {

class Database;

/// What a status operation did to one book. `before == after` means the
/// operation had nothing to do. Hand `before` to save() to undo a restart.
struct ProgressChange {
    Progress before;
    Progress after;

    friend bool operator==(const ProgressChange &, const ProgressChange &) = default;
};

/// Where the listener is in every book (OB-5). Implements the ProgressStore
/// port that `playback` saves through.
///
/// **Thread-safe**: holds no state besides the database reference and the
/// listener id; every call uses the calling thread's connection.
///
/// Rules this class guarantees:
///  - save() is one statement in one transaction and is durable when it
///    returns (see Database for what "durable" covers).
///  - `furthestPositionMs` never decreases, whatever is passed to save().
///  - Everything else in save() is last-writer-wins: after a status operation
///    below, give the returned Progress to whoever holds an older copy.
///  - A rejected or failed call leaves the stored progress exactly as it was.
class ProgressRepository final : public ProgressStore
{
public:
    explicit ProgressRepository(Database &database, ListenerId listenerId = DefaultListener);

    [[nodiscard]] Result<std::optional<Progress>> load(BookId bookId) const override;

    /// `InvalidArgument` for negative positions or counts or a non-finite
    /// speed; `NotFound` when the book does not exist.
    [[nodiscard]] Result<void> save(const Progress &progress) override;

    /// `InvalidArgument` without a book id or start time; `NotFound` when the
    /// book does not exist.
    [[nodiscard]] Result<void> appendEvent(const ListeningEvent &event) override;

    /// Sets the books Finished at @p at, counts the completion once and
    /// appends a MarkedFinished event, all in one transaction. The position
    /// is kept so that markUnfinished() can return to it. Books that are
    /// already finished are left alone. `NotFound` (and nothing changed) when
    /// any book does not exist.
    [[nodiscard]] Result<QList<ProgressChange>> markFinished(const QList<BookId> &bookIds,
                                                             const QDateTime &at);

    /// Undoes the most recent completion: the status from before it comes
    /// back, the finish count drops by one, the finish date returns to the
    /// previous completion (or none), and a MarkedUnfinished event is
    /// appended. Works the same whether the book was marked by hand or
    /// finished by playing. Books that are not finished are left alone.
    [[nodiscard]] Result<QList<ProgressChange>> markUnfinished(const QList<BookId> &bookIds,
                                                               const QDateTime &at);

    /// Back to 0:00 in the first track, status InProgress, with a Restarted
    /// event that records where the listener was. Finish count, finish date,
    /// furthest position, bookmarks and history are kept. A book that was
    /// never started is left alone.
    [[nodiscard]] Result<ProgressChange> restart(BookId bookId, const QDateTime &at);

    /// Completion times that still count (not undone by markUnfinished()),
    /// oldest first, taken from the listening history.
    [[nodiscard]] Result<QList<QDateTime>> finishDates(BookId bookId) const;

    /// Hides started books from the Continue listening list (or brings them
    /// back) without touching position or history. Books without progress
    /// are ignored.
    [[nodiscard]] Result<void> setAside(const QList<BookId> &bookIds, bool aside);
    [[nodiscard]] Result<bool> isSetAside(BookId bookId) const;

    /// "Clear listening history": deletes this listener's progress, bookmarks
    /// and events of every book, in one transaction. The books stay. Close the
    /// book that is playing first, or its next save brings a position back.
    [[nodiscard]] Result<void> clearAll();

private:
    Database &m_database;
    ListenerId m_listenerId;
};

} // namespace akroa::storage
