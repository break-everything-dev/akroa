// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/CompositeRecommender.h>

#include <algorithm>
#include <limits>
#include <map>

namespace dogear::recommend {

namespace {

constexpr int MaxMergedReasons = 3;

struct WeightedReason {
    Reason reason;
    double weight = 0.0;
};

struct Blend {
    QString key;
    double score = 0.0;
    double bestScore = 0.0;
    bool pinned = false;
    qsizetype pinnedRank = std::numeric_limits<qsizetype>::max();
    bool personalised = false;
    double topContribution = -1.0;
    QString source;
    QList<WeightedReason> reasons;
};

void mergeReason(Blend &blend, const Reason &reason, double weight)
{
    for (WeightedReason &existing : blend.reasons) {
        if (existing.reason.kind == reason.kind && existing.reason.value == reason.value
            && existing.reason.relatedKey == reason.relatedKey) {
            existing.weight += weight;
            return;
        }
    }
    blend.reasons.append(WeightedReason{reason, weight});
}

QList<Reason> finalReasons(QList<WeightedReason> reasons)
{
    std::stable_sort(reasons.begin(), reasons.end(),
                     [](const WeightedReason &left, const WeightedReason &right) {
                         return left.weight > right.weight;
                     });
    double total = 0.0;
    for (const WeightedReason &reason : reasons)
        total += reason.weight;
    QList<Reason> result;
    for (const WeightedReason &reason : reasons.mid(0, MaxMergedReasons)) {
        Reason merged = reason.reason;
        merged.strength = total > 0.0 ? reason.weight / total : 0.0;
        result.append(merged);
    }
    return result;
}

} // namespace

CompositeRecommender::CompositeRecommender(QString id)
    : m_id(std::move(id))
{
}

void CompositeRecommender::add(std::unique_ptr<const Recommender> member, double weight)
{
    if (member)
        m_members.push_back(Member{std::move(member), weight});
}

QString CompositeRecommender::id() const
{
    return m_id;
}

QList<Recommendation> CompositeRecommender::recommend(const RecommendationContext &context) const
{
    double totalWeight = 0.0;
    for (const Member &member : m_members)
        totalWeight += std::max(0.0, member.weight);
    if (context.limit <= 0 || totalWeight <= 0.0)
        return {};

    RecommendationContext wider = context;
    wider.limit = context.limit * std::max(1, m_poolFactor);

    std::map<QString, Blend> blends;
    for (const Member &member : m_members) {
        if (member.weight <= 0.0)
            continue;
        const QList<Recommendation> ranked = member.recommender->recommend(wider);
        for (qsizetype rank = 0; rank < ranked.size(); ++rank) {
            const Recommendation &recommendation = ranked.at(rank);
            Blend &blend = blends[recommendation.candidateKey];
            blend.key = recommendation.candidateKey;
            const double contribution = member.weight * recommendation.score / totalWeight;
            blend.score += contribution;
            blend.bestScore = std::max(blend.bestScore, recommendation.score);
            blend.personalised = blend.personalised || recommendation.personalised;
            if (recommendation.pinned) {
                blend.pinned = true;
                blend.pinnedRank = std::min(blend.pinnedRank, rank);
            }
            if (contribution > blend.topContribution) {
                blend.topContribution = contribution;
                blend.source = recommendation.source;
            }
            for (const Reason &reason : recommendation.reasons)
                mergeReason(blend, reason, contribution * std::max(reason.strength, 0.01));
        }
    }

    QList<const Blend *> order;
    order.reserve(static_cast<qsizetype>(blends.size()));
    for (const auto &[key, blend] : blends)
        order.append(&blend);
    std::sort(order.begin(), order.end(), [](const Blend *left, const Blend *right) {
        if (left->pinned != right->pinned)
            return left->pinned;
        if (left->pinned && left->pinnedRank != right->pinnedRank)
            return left->pinnedRank < right->pinnedRank;
        if (!left->pinned && left->score != right->score)
            return left->score > right->score;
        return left->key < right->key;
    });

    QList<Recommendation> result;
    for (const Blend *blend : order.mid(0, context.limit)) {
        result.append(Recommendation{blend->key, blend->pinned ? blend->bestScore : blend->score,
                                     finalReasons(blend->reasons), blend->personalised,
                                     blend->pinned, blend->source});
    }
    return result;
}

} // namespace dogear::recommend
