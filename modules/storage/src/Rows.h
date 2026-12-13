// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Session.h"

#include <dogear/core/Progress.h>
#include <dogear/storage/Listener.h>

#include <QLatin1StringView>
#include <QString>

// Column lists and row readers shared by more than one repository, so that
// the order of columns is written down exactly once per table.
namespace dogear::storage::detail {

inline constexpr int ProgressColumnCount = 12;

/// The progress columns readProgress() expects, each prefixed with
/// "<alias>." when @p alias is not empty.
[[nodiscard]] QString progressColumns(QLatin1StringView alias = {});

/// Reads a Progress whose first column is at index @p first.
[[nodiscard]] Progress readProgress(const Row &row, int first = 0);

[[nodiscard]] QString eventColumns();
[[nodiscard]] ListeningEvent readEvent(const Row &row);

/// Appends @p event for @p listener. `NotFound` when the book does not exist.
[[nodiscard]] Result<void> insertEvent(Session &session, ListenerId listener,
                                       const ListeningEvent &event);

/// `NotFound` unless a book with this id exists.
[[nodiscard]] Result<void> requireBook(Session &session, BookId bookId,
                                       QLatin1StringView operation);

/// Rewords the foreign-key failure of a write that referred to a missing book.
[[nodiscard]] Error orNoSuchBook(const Error &error, QLatin1StringView operation);

} // namespace dogear::storage::detail
