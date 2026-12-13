// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/metadata/Evidence.h>

#include <QByteArray>
#include <QString>

#include <optional>

namespace dogear::library::detail {

/// Catalogue evidence from the download manifest `<file>.dogear.json` that
/// `catalog` writes next to each finished download (ADR-011).
///
/// The format belongs to the catalogue module, so this parser is defensive
/// and small: it takes the first JSON object among the root and its "book",
/// "catalogBook", "catalogue", "catalog", "snapshot" and "metadata" members
/// that has a "title", and reads title, subtitle, description, language,
/// publisher, year / copyrightYear, authors, narrators / readers,
/// translators (strings or objects with name / displayName / firstName +
/// lastName), section readers, genres, series (string or {name, sequence}),
/// externalIds, archiveIdentifier and a LibriVox id (provider + id / bookId). Anything else is
/// ignored; malformed input gives nullopt. Source: MetadataSource::Catalog.
[[nodiscard]] std::optional<metadata::Evidence> parseDownloadManifest(const QByteArray &bytes,
                                                                      const QString &locator);

} // namespace dogear::library::detail
