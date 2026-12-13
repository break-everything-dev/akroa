// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>
#include <dogear/core/Progress.h>
#include <dogear/core/Result.h>
#include <dogear/storage/Listener.h>

#include <QDateTime>
#include <QList>

namespace dogear::storage {

class Database;

/// Read side of the listening history that ProgressRepository appends to.
/// All lists are newest first. A @p limit of -1 means "no limit".
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class HistoryRepository
{
public:
    explicit HistoryRepository(Database &database, ListenerId listenerId = DefaultListener);

    [[nodiscard]] Result<QList<ListeningEvent>> listForBook(BookId bookId, int limit = -1,
                                                            int offset = 0) const;

    /// Across all books.
    [[nodiscard]] Result<QList<ListeningEvent>> listRecent(int limit, int offset = 0) const;

    /// Events that started in [@p from, @p to).
    [[nodiscard]] Result<QList<ListeningEvent>> listBetween(const QDateTime &from,
                                                            const QDateTime &to) const;

private:
    Database &m_database;
    ListenerId m_listenerId;
};

} // namespace dogear::storage
