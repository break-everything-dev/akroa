// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/TasteProfile.h>

#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::recommend {

enum class CatalogQueryKind {
    Author,
    Narrator,
    Series, ///< Search by series title.
    Genre,
    Topic,
    Language, ///< Browse popular books in a language (cold start).
};

[[nodiscard]] QLatin1StringView catalogQueryKindName(CatalogQueryKind kind);

/// An abstract search intent. The app maps it onto each catalogue
/// provider's search (LibriVox author search, IA subject search ...) to
/// gather candidates: an online catalogue cannot be scanned wholesale.
struct CatalogQuery {
    CatalogQueryKind kind = CatalogQueryKind::Genre;
    QString value;         ///< As written in the metadata ("Jane Austen").
    QStringList languages; ///< Language keys ("en") to filter by; empty = any.
    double weight = 0.0;   ///< How promising, 0..1; queries come strongest first.

    friend bool operator==(const CatalogQuery &, const CatalogQuery &) = default;
};

struct CatalogQueryConfig {
    int maxQueries = 12;
    int perDimension = 4;   ///< At most this many queries of one kind.
    double minWeight = 0.1; ///< Ignore weaker affinities.
};

/// Search intents from the listener's taste: their best-liked authors,
/// series, narrators, genres and topics, restricted to the languages they
/// listen in. With an empty profile, one Language query per
/// @p fallbackLanguages entry (BCP 47; e.g. the device languages).
/// Deterministic.
[[nodiscard]] QList<CatalogQuery> suggestCatalogQueries(const TasteProfile &profile,
                                                        const QStringList &fallbackLanguages = {},
                                                        const CatalogQueryConfig &config = {});

} // namespace dogear::recommend
