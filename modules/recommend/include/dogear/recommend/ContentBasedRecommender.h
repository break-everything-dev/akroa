// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Ranking.h>
#include <dogear/recommend/Recommender.h>

#include <array>

namespace dogear::recommend {

struct ContentBasedConfig {
    /// Importance of each dimension, indexed by FeatureDimension. Author is
    /// the best single predictor; in audio the narrator matters too; genres
    /// are broad and topics sparse; era and length are weak hints. Language
    /// is a gate (see RankingConfig), not a score, so its weight is unused.
    std::array<double, FeatureDimensionCount> weights = {
        1.0,  // Author
        0.5,  // Narrator
        0.6,  // Series
        0.7,  // Genre
        0.5,  // Topic
        0.0,  // Language
        0.2,  // Era
        0.15, // Length
    };
    /// Share of the score given to catalogue popularity among books that
    /// already match the listener's taste.
    double popularityWeight = 0.05;
    /// Share of the taste profile in "more like this" scores; the rest is
    /// similarity to the seed book.
    double seedBlend = 0.2;
    /// Cold start: score = popularity percentile x popularity weight + ...
    double coldStartPopularity = 0.5;
    double coldStartStarterPick = 0.3;
    double coldStartDownloaded = 0.2;

    RankingConfig ranking;

    [[nodiscard]] double weight(FeatureDimension dimension) const
    {
        return weights[static_cast<std::size_t>(dimension)];
    }
    void setWeight(FeatureDimension dimension, double value)
    {
        weights[static_cast<std::size_t>(dimension)] = value;
    }
};

/// The default strategy (OB-19): scores candidates against the taste
/// profile, dimension by dimension, and explains each score.
///
/// Per dimension the candidate's values are looked up in the profile; liked
/// values combine as 1 - prod(1 - weight) (two liked genres beat one), the
/// most disliked value subtracts. The weighted mean over dimensions is the
/// relevance. RankingConfig's rules then exclude, pin and diversify.
/// With an empty profile recommend() falls back to coldStart().
class ContentBasedRecommender final : public Recommender
{
public:
    explicit ContentBasedRecommender(ContentBasedConfig config = {});

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QList<Recommendation>
    recommend(const RecommendationContext &context) const override;

    /// Not personalised: popularity, curated starter picks and what is
    /// already on the device, in the preferred languages. Every result has
    /// personalised == false.
    [[nodiscard]] QList<Recommendation> coldStart(const RecommendationContext &context) const;

    /// Item-to-item: books like @p seed (a book page's "More like this").
    /// The seed itself, other recordings of it and other languages are left out.
    [[nodiscard]] QList<Recommendation> moreLikeThis(const BookFeatures &seed,
                                                     const QString &seedKey,
                                                     const RecommendationContext &context) const;

    /// "Because you listened to <title>": moreLikeThis() for a book from
    /// the history; the first reason is SimilarTo that book.
    [[nodiscard]] QList<Recommendation>
    becauseYouListenedTo(const ListeningRecord &record, const RecommendationContext &context) const;

    /// Good seeds for "Because you listened to" shelves: recently finished
    /// or well-advanced books, at most one per author, most recent first.
    [[nodiscard]] static QList<ListeningRecord> shelfSeeds(const QList<ListeningRecord> &history,
                                                           int count);

    /// Taste relevance of one candidate with its reasons, before any rule,
    /// popularity or diversity. For explanations and tests.
    [[nodiscard]] CandidateScore score(const BookFeatures &features,
                                       const TasteProfile &profile) const;

    [[nodiscard]] const ContentBasedConfig &config() const { return m_config; }

private:
    [[nodiscard]] CandidateScore score(const FeatureSet &features,
                                       const TasteProfile &profile) const;

    ContentBasedConfig m_config;
};

} // namespace dogear::recommend
