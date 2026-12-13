// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Conversions from domain values to the model rows of
// docs/ui-backend-contract.md ("Shared role sets").

#include <dogear/core/Book.h>
#include <dogear/core/Progress.h>
#include <dogear/storage/BookRecord.h>

#include <QVariantMap>

#include <optional>

namespace dogear::storage {
class BookRepository;
}

namespace dogear::app {

/// What a book row needs besides the book.
struct RowContext {
    QString coversDirectory;     ///< Absolute; where CoverRef::storeKey files live.
    double defaultSpeed = 1.0;   ///< For books without their own speed.
    bool timeLeftAtSpeed = true; ///< remainingMs is wall-clock time at the book's speed.
    /// For `formatText`; rows have no format when null.
    storage::BookRepository *books = nullptr;
};

[[nodiscard]] QList<QByteArray> bookRoleNames();
[[nodiscard]] QList<QByteArray> chapterRoleNames();
[[nodiscard]] QList<QByteArray> bookmarkRoleNames();

/// @p offline: the book's library folder cannot be reached (ADR-019), which
/// is not the same as its files being missing (`available`).
[[nodiscard]] QVariantMap bookRow(const Book &book, const std::optional<Progress> &progress,
                                  bool offline, const RowContext &context);
/// "MP3 · 3 files", "M4B · 1 file", "ZIP archive · 57 MP3 files" (QA-14).
[[nodiscard]] QString formatText(const Book &book, const QList<Track> &tracks);
/// Folder or archive name, to tell copies of a book apart (QA-18).
[[nodiscard]] QString locationHint(const Book &book);
[[nodiscard]] QList<QVariantMap> bookRows(const QList<storage::LibraryEntry> &entries,
                                          const RowContext &context);
[[nodiscard]] QVariantMap chapterRow(int index, const Chapter &chapter, qint64 positionMs,
                                     int currentIndex);
[[nodiscard]] QVariantMap bookmarkRow(const Bookmark &bookmark, const QList<Chapter> &chapters);

/// A JavaScript Date for valid times, undefined otherwise.
[[nodiscard]] QVariant jsDate(const QDateTime &time);
[[nodiscard]] QUrl coverUrl(const CoverRef &cover, const QString &coversDirectory);
/// `{available: false}`, the "no such book" series reference.
[[nodiscard]] QVariantMap noSeriesReference();

} // namespace dogear::app
