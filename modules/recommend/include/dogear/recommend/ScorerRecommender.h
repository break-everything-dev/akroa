// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Ranking.h>
#include <dogear/recommend/Recommender.h>
#include <dogear/recommend/Scorer.h>

#include <memory>

namespace dogear::recommend {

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

} // namespace dogear::recommend
