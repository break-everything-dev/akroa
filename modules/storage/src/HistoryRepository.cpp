// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/HistoryRepository.h>

#include "Convert.h"
#include "Rows.h"
#include "Session.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;

namespace {

Result<QList<ListeningEvent>> listEvents(const Database &database, const QString &where,
                                         const QVariantList &bindings)
{
    return detail::withSession(database, [&](Session &session) -> Result<QList<ListeningEvent>> {
        QList<ListeningEvent> events;
        DOGEAR_TRY(session.query(
            u"SELECT %1 FROM listening_events WHERE %2 ORDER BY started_at DESC, id DESC "
            u"LIMIT ? OFFSET ?"_s.arg(detail::eventColumns(), where),
            bindings, "list listening events"_L1,
            [&](const Row &row) { events.append(detail::readEvent(row)); }));
        return events;
    });
}

} // namespace

HistoryRepository::HistoryRepository(Database &database, ListenerId listenerId)
    : m_database(database)
    , m_listenerId(listenerId)
{
}

Result<QList<ListeningEvent>> HistoryRepository::listForBook(BookId bookId, int limit,
                                                             int offset) const
{
    return listEvents(m_database, u"book_id = ? AND listener_id = ?"_s,
                      {bookId.value(), m_listenerId, limit, offset});
}

Result<QList<ListeningEvent>> HistoryRepository::listRecent(int limit, int offset) const
{
    return listEvents(m_database, u"listener_id = ?"_s, {m_listenerId, limit, offset});
}

Result<QList<ListeningEvent>> HistoryRepository::listBetween(const QDateTime &from,
                                                             const QDateTime &to) const
{
    if (!from.isValid() || !to.isValid())
        return makeError(ErrorCode::InvalidArgument, u"a date range needs two valid times"_s);
    constexpr int NoLimit = -1;
    return listEvents(m_database, u"listener_id = ? AND started_at >= ? AND started_at < ?"_s,
                      {m_listenerId, detail::dbTime(from), detail::dbTime(to), NoLimit, 0});
}

} // namespace dogear::storage
