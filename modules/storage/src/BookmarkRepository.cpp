// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/BookmarkRepository.h>

#include "Codes.h"
#include "Convert.h"
#include "Rows.h"
#include "Session.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;

namespace {

Bookmark readBookmark(const Row &row)
{
    Bookmark bookmark;
    bookmark.id = BookmarkId(row.int64(0));
    bookmark.bookId = BookId(row.int64(1));
    bookmark.positionMs = row.int64(2);
    bookmark.note = row.text(3);
    bookmark.kind = detail::bookmarkKindFromCode(row.integer(4));
    bookmark.createdAt = detail::timeFromDb(row.value(5));
    return bookmark;
}

Error noSuchBookmark(QLatin1StringView operation)
{
    return makeError(ErrorCode::NotFound, u"%1 failed: there is no such bookmark"_s.arg(operation));
}

} // namespace

BookmarkRepository::BookmarkRepository(Database &database, ListenerId listenerId)
    : m_database(database)
    , m_listenerId(listenerId)
{
}

Result<Bookmark> BookmarkRepository::add(const Bookmark &bookmark)
{
    constexpr auto Operation = "add bookmark"_L1;
    if (!bookmark.bookId.isValid() || bookmark.positionMs < 0) {
        return makeError(ErrorCode::InvalidArgument,
                         u"a bookmark needs a book and a position that is not negative"_s);
    }
    return detail::withSession(m_database, [&](Session &session) -> Result<Bookmark> {
        const auto inserted = session.execute(
            u"INSERT INTO bookmarks (listener_id, book_id, position_ms, note, kind, created_at) "
            u"VALUES (?, ?, ?, ?, ?, ?)"_s,
            {m_listenerId, bookmark.bookId.value(), bookmark.positionMs,
             detail::dbText(bookmark.note), detail::toCode(bookmark.kind),
             detail::dbTime(bookmark.createdAt)},
            Operation);
        if (!inserted)
            return detail::orNoSuchBook(inserted.error(), Operation);
        Bookmark stored = bookmark;
        stored.id = BookmarkId(inserted.value().lastInsertId);
        stored.createdAt = detail::canonicalTime(bookmark.createdAt);
        return stored;
    });
}

Result<void> BookmarkRepository::update(const Bookmark &bookmark)
{
    constexpr auto Operation = "update bookmark"_L1;
    if (bookmark.positionMs < 0) {
        return makeError(ErrorCode::InvalidArgument, u"a bookmark position cannot be negative"_s);
    }
    return detail::withSession(m_database, [&](Session &session) -> Result<void> {
        const auto updated =
            session.execute(u"UPDATE bookmarks SET position_ms = ?, note = ?, kind = ? "
                            u"WHERE id = ? AND listener_id = ?"_s,
                            {bookmark.positionMs, detail::dbText(bookmark.note),
                             detail::toCode(bookmark.kind), bookmark.id.value(), m_listenerId},
                            Operation);
        if (!updated)
            return updated.error();
        if (updated.value().rowsAffected == 0)
            return noSuchBookmark(Operation);
        return ok();
    });
}

Result<void> BookmarkRepository::remove(BookmarkId id)
{
    constexpr auto Operation = "remove bookmark"_L1;
    return detail::withSession(m_database, [&](Session &session) -> Result<void> {
        const auto removed =
            session.execute(u"DELETE FROM bookmarks WHERE id = ? AND listener_id = ?"_s,
                            {id.value(), m_listenerId}, Operation);
        if (!removed)
            return removed.error();
        if (removed.value().rowsAffected == 0)
            return noSuchBookmark(Operation);
        return ok();
    });
}

Result<Bookmark> BookmarkRepository::find(BookmarkId id) const
{
    constexpr auto Operation = "find bookmark"_L1;
    return detail::withSession(m_database, [&](Session &session) -> Result<Bookmark> {
        std::optional<Bookmark> found;
        DOGEAR_TRY(
            session.query(u"SELECT id, book_id, position_ms, note, kind, created_at FROM bookmarks "
                          u"WHERE id = ? AND listener_id = ?"_s,
                          {id.value(), m_listenerId}, Operation,
                          [&](const Row &row) { found = readBookmark(row); }));
        if (!found)
            return noSuchBookmark(Operation);
        return *found;
    });
}

Result<QList<Bookmark>> BookmarkRepository::listForBook(BookId bookId) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<QList<Bookmark>> {
        QList<Bookmark> bookmarks;
        DOGEAR_TRY(
            session.query(u"SELECT id, book_id, position_ms, note, kind, created_at FROM bookmarks "
                          u"WHERE book_id = ? AND listener_id = ? ORDER BY position_ms, id"_s,
                          {bookId.value(), m_listenerId}, "list bookmarks"_L1,
                          [&](const Row &row) { bookmarks.append(readBookmark(row)); }));
        return bookmarks;
    });
}

} // namespace dogear::storage
