// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The bridge between catalogue books (`catalog::CatalogBook`) and library
// records: streamed books are ordinary records of kind Stream (OB-22), and
// the catalogue id → record link survives the book being downloaded.

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Ids.h>
#include <dogear/core/Result.h>

#include <QVariantMap>

#include <optional>

namespace dogear::app {

class AppContext;

/// Catalogue roles of docs/ui-backend-contract.md (+ bookId, 0 when not local).
[[nodiscard]] QList<QByteArray> catalogBookRoleNames();
[[nodiscard]] QVariantMap catalogRow(AppContext &context, const catalog::CatalogBook &book);

/// The location of a streamed book: `catalog://<provider>/<book id>`. Never
/// fetched; identifies the catalogue entry the record streams from.
[[nodiscard]] QUrl streamRootUrl(const QString &provider, const QString &bookId);

/// The library record that belongs to this catalogue book (streamed or
/// downloaded), if there is one.
[[nodiscard]] std::optional<BookId> catalogBookRecord(AppContext &context, const QString &provider,
                                                      const QString &bookId);
void rememberCatalogBookRecord(AppContext &context, const QString &provider, const QString &bookId,
                               BookId record);

/// Stores @p book as a Stream record (one track per section, playable URLs,
/// catalogue metadata with Catalog provenance) or returns the existing one.
[[nodiscard]] Result<BookId> ensureStreamBook(AppContext &context,
                                              const catalog::CatalogBook &book);

} // namespace dogear::app
