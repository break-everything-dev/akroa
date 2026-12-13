// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/CatalogQuery.h>

#include <dogear/recommend/Features.h>

#include <algorithm>
#include <array>

namespace dogear::recommend {

namespace {

struct Source {
    FeatureDimension dimension;
    CatalogQueryKind kind;
    double priority; ///< Authors find the most relevant books; topics the least.
};

constexpr std::array<Source, 5> Sources = {{
    {FeatureDimension::Author, CatalogQueryKind::Author, 1.0},
    {FeatureDimension::Series, CatalogQueryKind::Series, 0.9},
    {FeatureDimension::Genre, CatalogQueryKind::Genre, 0.8},
    {FeatureDimension::Narrator, CatalogQueryKind::Narrator, 0.7},
    {FeatureDimension::Topic, CatalogQueryKind::Topic, 0.6},
}};

QStringList listenedLanguages(const TasteProfile &profile)
{
    QStringList languages;
    for (const Affinity &affinity : profile.affinities(FeatureDimension::Language)) {
        if (affinity.weight > 0.0)
            languages.append(affinity.key);
    }
    return languages;
}

QStringList languageKeys(const QStringList &bcp47Tags)
{
    QStringList keys;
    for (const QString &tag : bcp47Tags) {
        const QString key = languageKey(tag);
        if (!key.isEmpty() && !keys.contains(key))
            keys.append(key);
    }
    return keys;
}

} // namespace

QLatin1StringView catalogQueryKindName(CatalogQueryKind kind)
{
    switch (kind) {
    case CatalogQueryKind::Author:
        return QLatin1StringView{"author"};
    case CatalogQueryKind::Narrator:
        return QLatin1StringView{"narrator"};
    case CatalogQueryKind::Series:
        return QLatin1StringView{"series"};
    case CatalogQueryKind::Genre:
        return QLatin1StringView{"genre"};
    case CatalogQueryKind::Topic:
        return QLatin1StringView{"topic"};
    case CatalogQueryKind::Language:
        return QLatin1StringView{"language"};
    }
    return {};
}

QList<CatalogQuery> suggestCatalogQueries(const TasteProfile &profile,
                                          const QStringList &fallbackLanguages,
                                          const CatalogQueryConfig &config)
{
    QStringList languages = listenedLanguages(profile);
    if (languages.isEmpty())
        languages = languageKeys(fallbackLanguages);

    QList<CatalogQuery> queries;
    for (const Source &source : Sources) {
        for (const Affinity &affinity : profile.top(source.dimension, config.perDimension)) {
            if (affinity.weight < config.minWeight)
                break;
            queries.append(CatalogQuery{source.kind, affinity.label, languages,
                                        affinity.weight * source.priority});
        }
    }
    if (queries.isEmpty()) {
        for (const QString &language : languages)
            queries.append(CatalogQuery{CatalogQueryKind::Language, language, {language}, 1.0});
    }

    std::stable_sort(queries.begin(), queries.end(),
                     [](const CatalogQuery &left, const CatalogQuery &right) {
                         if (left.weight != right.weight)
                             return left.weight > right.weight;
                         if (left.kind != right.kind)
                             return left.kind < right.kind;
                         return left.value < right.value;
                     });
    return queries.mid(0, std::max(0, config.maxQueries));
}

} // namespace dogear::recommend
