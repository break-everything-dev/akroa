// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/recommend/Ranking.h>
#include <akroa/recommend/Recommender.h>
#include <akroa/recommend/Scorer.h>

#include <memory>

namespace akroa::recommend {

/// Turns any Scorer into a Recommender that follows the module's rules
/// (RankingConfig). This is how a new strategy joins a CompositeRecommender
/// without touching existing code.
class ScorerRecommender final : public Recommender
{
public:
    explicit ScorerRecommender(std::unique_ptr<const Scorer> scorer, RankingConfig config = {});

    [[nodiscard]] QString id() const override;
    /// Results are marked personalised when the context has a listening history.
    [[nodiscard]] QList<Recommendation>
    recommend(const RecommendationContext &context) const override;

private:
    std::unique_ptr<const Scorer> m_scorer;
    RankingConfig m_config;
};

} // namespace akroa::recommend
