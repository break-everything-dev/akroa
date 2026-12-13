// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QString>
#include <QUrl>
#include <QVariant>

// Conversions between domain values and what is bound to / read from SQLite.
// Saving and loading both go through these, so a value returned by a
// repository's save is equal to what a later load returns.
namespace dogear::storage::detail {

/// Text that is never SQL NULL: a null QString is stored as ''.
[[nodiscard]] QVariant dbText(const QString &text);

/// UTC milliseconds since the epoch; SQL NULL for a null/invalid time.
[[nodiscard]] QVariant dbTime(const QDateTime &time);
/// The inverse of dbTime(): a UTC QDateTime, null for SQL NULL.
[[nodiscard]] QDateTime timeFromDb(const QVariant &value);
/// @p time as it will come back from the database (UTC, millisecond precision).
[[nodiscard]] QDateTime canonicalTime(const QDateTime &time);

/// QUrl::FullyEncoded text; '' for an empty URL.
[[nodiscard]] QVariant dbUrl(const QUrl &url);
[[nodiscard]] QUrl urlFromDb(const QString &text);
[[nodiscard]] QUrl canonicalUrl(const QUrl &url);

} // namespace dogear::storage::detail
