// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Private: the shared rules and re-ranking behind every Recommender in this
// module. Not installed; strategies outside the module use ScorerRecommender.

#include <dogear/recommend/Features.h>
#include <dogear/recommend/Ranking.h>
#include <dogear/recommend/Recommender.h>

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>

#include <vector>

namespace dogear::recommend::detail {

/// A candidate that passed the rules.
struct Admitted {
    qsizetype index = 0; ///< In RecommendationContext::candidates.
    FeatureSet features;
    double factor = 1.0;      ///< Demotion (other language, same work).
    bool next = false;        ///< Next book of a series in progress.
    QDateTime seriesActivity; ///< When the listener last played that series.
    QList<Reason> seriesReasons;
};

/// Extra exclusions for item-to-item shelves.
struct AdmitOptions {
    QSet<QString> excludeKeys;
    QString excludeWork;      ///< Work key; see workKey().
    QString requiredLanguage; ///< Language key; candidates in another are dropped.
};

/// Applies the rules of RankingConfig. The result is sorted by candidate key
/// and does not depend on the order of the context's lists.
[[nodiscard]] QList<Admitted> admitCandidates(const RecommendationContext &context,
                                              const RankingConfig &config,
                                              const AdmitOptions &options = {});

/// Popularity of each admitted candidate as a percentile among the admitted
/// candidates of the same provider, 0..1; 0 without a figure.
[[nodiscard]] std::vector<double> popularityPercentiles(const RecommendationContext &context,
                                                        const QList<Admitted> &admitted);

/// Similarity used for diversity, 0..1: author, series, narrator, genre and
/// topic overlap; 1 for two recordings of the same work.
[[nodiscard]] double diversitySimilarity(const FeatureSet &left, const FeatureSet &right);

/// Overlap of two sorted value lists: |A n B| / sqrt(|A| |B|), 0..1.
[[nodiscard]] double overlap(const QList<FeatureValue> &left, const QList<FeatureValue> &right);

/// Pins, filters, diversifies and truncates. @p scores is parallel to
/// @p admitted.
[[nodiscard]] QList<Recommendation> rankAdmitted(const RecommendationContext &context,
                                                 const RankingConfig &config,
                                                 const QList<Admitted> &admitted,
                                                 const QList<CandidateScore> &scores,
                                                 const QString &source, bool personalised);

/// ReasonKind for a match on @p dimension.
[[nodiscard]] ReasonKind reasonFor(FeatureDimension dimension);

} // namespace dogear::recommend::detail
