// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Recommender.h>

#include <memory>
#include <vector>

namespace dogear::recommend {

/// Blends several strategies: each member ranks a longer list, scores are
/// combined as a weighted mean (a member that did not list a candidate
/// counts 0 for it), reasons are merged strongest contribution first, and a
/// candidate any member pinned stays pinned and first.
///
///     CompositeRecommender blend;
///     blend.add(std::make_unique<ContentBasedRecommender>(), 0.7);
///     blend.add(std::make_unique<ScorerRecommender>(std::make_unique<MyScorer>(...)), 0.3);
///     const auto shelf = blend.recommend(context);
///
/// Members keep their own diversity; blending may undo some of it.
class CompositeRecommender final : public Recommender
{
public:
    explicit CompositeRecommender(QString id = QStringLiteral("composite"));

    /// Adds a member. Members with a weight <= 0 are kept but not consulted,
    /// so a strategy can be switched off without rebuilding the composite.
    void add(std::unique_ptr<const Recommender> member, double weight);
    [[nodiscard]] qsizetype size() const { return static_cast<qsizetype>(m_members.size()); }

    /// Each member is asked for this many times the requested limit.
    void setPoolFactor(int factor) { m_poolFactor = factor; }

    [[nodiscard]] QString id() const override;
    /// Recommendation::source names the member that contributed most.
    [[nodiscard]] QList<Recommendation>
    recommend(const RecommendationContext &context) const override;

private:
    struct Member {
        std::unique_ptr<const Recommender> recommender;
        double weight = 0.0;
    };

    QString m_id;
    std::vector<Member> m_members;
    int m_poolFactor = 3;
};

} // namespace dogear::recommend
