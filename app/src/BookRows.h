// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Conversions from domain values to the model rows of
// docs/ui-backend-contract.md ("Shared role sets").

#include <dogear/core/Book.h>
#include <dogear/core/Progress.h>
#include <dogear/storage/BookRecord.h>

#include <QVariantMap>

#include <optional>

namespace dogear::app {

/// What a book row needs besides the book.
struct RowContext {
    QString coversDirectory;     ///< Absolute; where CoverRef::storeKey files live.
    double defaultSpeed = 1.0;   ///< For books without their own speed.
    bool timeLeftAtSpeed = true; ///< remainingMs is wall-clock time at the book's speed.
};

[[nodiscard]] QList<QByteArray> bookRoleNames();
[[nodiscard]] QList<QByteArray> chapterRoleNames();
[[nodiscard]] QList<QByteArray> bookmarkRoleNames();

[[nodiscard]] QVariantMap bookRow(const Book &book, const std::optional<Progress> &progress,
                                  bool available, const RowContext &context);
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
