// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>
#include <dogear/core/Progress.h>
#include <dogear/core/Result.h>
#include <dogear/storage/Listener.h>

#include <QList>

namespace dogear::storage {

class Database;

/// Bookmarks on a book's global timeline. They belong to the book record,
/// so they survive the book being moved or going missing, and go only when
/// the user deletes the book with its history.
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class BookmarkRepository
{
public:
    explicit BookmarkRepository(Database &database, ListenerId listenerId = DefaultListener);

    /// Stores a new bookmark and returns it with its id. `Bookmark::id` of
    /// the argument is ignored. `NotFound` when the book does not exist.
    [[nodiscard]] Result<Bookmark> add(const Bookmark &bookmark);

    /// Replaces position, note and kind of the bookmark with this id.
    /// `NotFound` when there is none.
    [[nodiscard]] Result<void> update(const Bookmark &bookmark);

    /// `NotFound` when there is no such bookmark.
    [[nodiscard]] Result<void> remove(BookmarkId id);

    [[nodiscard]] Result<Bookmark> find(BookmarkId id) const;

    /// Bookmarks of one book in timeline order.
    [[nodiscard]] Result<QList<Bookmark>> listForBook(BookId bookId) const;

private:
    Database &m_database;
    ListenerId m_listenerId;
};

} // namespace dogear::storage
