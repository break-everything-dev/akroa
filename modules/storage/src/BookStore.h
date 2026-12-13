// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Session.h"

#include <dogear/storage/BookRecord.h>

#include <QHash>
#include <QList>

#include <optional>

// Reading and writing the book aggregate and the rows it shares with other
// books (people, series, tags). Used by BookRepository and the catalogue
// repositories; every function runs on the caller's session and transaction.
namespace dogear::storage::detail {

/// The first column of every row of @p sql, as ids.
[[nodiscard]] Result<QList<qint64>> selectIds(Session &session, const QString &sql,
                                              const QVariantList &bindings,
                                              StatementCache cache = StatementCache::Reuse);

/// Columns read by readBook(), prefixed with "b.".
[[nodiscard]] QString bookColumns();
[[nodiscard]] Book readBook(const Row &row, int first = 0);

/// Books with all their lists, keyed by id. Unknown ids are left out.
[[nodiscard]] Result<QHash<qint64, Book>> loadBooks(Session &session, const QList<qint64> &ids);
/// Like loadBooks(), in the order of @p ids.
[[nodiscard]] Result<QList<Book>> loadBooksInOrder(Session &session, const QList<qint64> &ids);
[[nodiscard]] Result<Book> loadBook(Session &session, BookId id);
[[nodiscard]] Result<QList<Track>> loadTracks(Session &session, BookId id);
[[nodiscard]] Result<QList<Chapter>> loadChapters(Session &session, BookId id);
[[nodiscard]] Result<QList<FieldProvenance>> loadProvenance(Session &session, BookId id);
[[nodiscard]] Result<BookRecord> loadRecord(Session &session, BookId id);

/// Inserts or replaces the record; returns the book's id.
[[nodiscard]] Result<BookId> writeRecord(Session &session, const BookRecord &record);
/// Replaces the book's tracks, keeping valid track ids.
[[nodiscard]] Result<void> writeTracks(Session &session, BookId id, const QList<Track> &tracks);

[[nodiscard]] Result<PersonId> upsertPerson(Session &session, const QString &name);
[[nodiscard]] Result<SeriesId> upsertSeries(Session &session, const QString &name);
[[nodiscard]] Result<TagId> upsertTag(Session &session, TagKind kind, const QString &name);

[[nodiscard]] Result<std::optional<FieldProvenance>> storedProvenance(Session &session, BookId id,
                                                                      const QString &field);
/// Whether @p incoming may replace what is stored for its field: not over a
/// locked field (unless the user edits again), not from a weaker source.
[[nodiscard]] bool mayReplace(const std::optional<FieldProvenance> &stored,
                              const FieldProvenance &incoming);
/// Writes @p incoming when mayReplace() allows it or @p force is set.
/// Returns whether it was written.
[[nodiscard]] Result<bool> applyProvenance(Session &session, BookId id,
                                           const FieldProvenance &incoming, bool force);

} // namespace dogear::storage::detail
