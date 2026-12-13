// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/ContentBasedRecommender.h>

#include "RankingPipeline.h"

#include <algorithm>
#include <map>

namespace dogear::recommend {

namespace {

constexpr double SeedFractionForShelf = 0.5;

struct Contribution {
    FeatureDimension dimension;
    QString label;
    int count = 0;
    double amount = 0.0;
};

/// Turns per-dimension contributions into reasons, strongest first, with
/// strengths that add up to 1.
QList<Reason> reasonsFrom(QList<Contribution> contributions)
{
    double total = 0.0;
    for (const Contribution &contribution : contributions)
        total += contribution.amount;
    std::stable_sort(contributions.begin(), contributions.end(),
                     [](const Contribution &left, const Contribution &right) {
                         return left.amount > right.amount;
                     });
    QList<Reason> reasons;
    for (const Contribution &contribution : contributions) {
        reasons.append(Reason{detail::reasonFor(contribution.dimension),
                              contribution.label,
                              {},
                              {},
                              contribution.count,
                              total > 0.0 ? contribution.amount / total : 0.0});
    }
    return reasons;
}

const FeatureValue *firstShared(const QList<FeatureValue> &left, const QList<FeatureValue> &right)
{
    for (const FeatureValue &value : left) {
        const bool shared =
            std::any_of(right.cbegin(), right.cend(),
                        [&value](const FeatureValue &other) { return other.key == value.key; });
        if (shared)
            return &value;
    }
    return nullptr;
}

int finishedWith(const TasteProfile &profile, FeatureDimension dimension, const QString &key)
{
    const Affinity *affinity = profile.find(dimension, key);
    return affinity ? affinity->booksFinished : 0;
}

QString firstAuthorKey(const ListeningRecord &record)
{
    const FeatureSet features = featureSet(record.features);
    const QList<FeatureValue> &authors = features.of(FeatureDimension::Author);
    return authors.isEmpty() ? QLatin1Char('#') + record.key : authors.constFirst().key;
}

} // namespace

ContentBasedRecommender::ContentBasedRecommender(ContentBasedConfig config)
    : m_config(config)
{
}

QString ContentBasedRecommender::id() const
{
    return QStringLiteral("content");
}

CandidateScore ContentBasedRecommender::score(const BookFeatures &features,
                                              const TasteProfile &profile) const
{
    return score(featureSet(features), profile);
}

CandidateScore ContentBasedRecommender::score(const FeatureSet &features,
                                              const TasteProfile &profile) const
{
    double totalWeight = 0.0;
    double weighted = 0.0;
    QList<Contribution> contributions;
    for (const FeatureDimension dimension : AllFeatureDimensions) {
        const double weight = m_config.weight(dimension);
        if (dimension == FeatureDimension::Language || weight <= 0.0)
            continue;
        totalWeight += weight;

        double unliked = 1.0; // Probability-style "or" over the liked values.
        double disliked = 0.0;
        const Affinity *best = nullptr;
        for (const FeatureValue &value : features.of(dimension)) {
            const Affinity *affinity = profile.find(dimension, value.key);
            if (!affinity)
                continue;
            if (affinity->weight > 0.0) {
                unliked *= 1.0 - affinity->weight;
                if (!best || affinity->weight > best->weight)
                    best = affinity;
            } else {
                disliked = std::min(disliked, affinity->weight);
            }
        }
        const double amount = weight * ((1.0 - unliked) + disliked);
        weighted += amount;
        if (best && amount > 0.0)
            contributions.append(Contribution{dimension, best->label, best->booksFinished, amount});
    }

    const double relevance = totalWeight > 0.0 ? std::clamp(weighted / totalWeight, 0.0, 1.0) : 0.0;
    if (relevance <= 0.0)
        return {};
    return {relevance, reasonsFrom(contributions)};
}

QList<Recommendation> ContentBasedRecommender::recommend(const RecommendationContext &context) const
{
    if (context.profile.isEmpty())
        return coldStart(context);

    const QList<detail::Admitted> admitted = detail::admitCandidates(context, m_config.ranking);
    const std::vector<double> popularity = detail::popularityPercentiles(context, admitted);
    const double popularityWeight = std::clamp(m_config.popularityWeight, 0.0, 1.0);

    QList<CandidateScore> scores;
    scores.reserve(admitted.size());
    for (qsizetype i = 0; i < admitted.size(); ++i) {
        CandidateScore candidateScore = score(admitted.at(i).features, context.profile);
        if (candidateScore.relevance > 0.0) {
            candidateScore.relevance = (1.0 - popularityWeight) * candidateScore.relevance
                + popularityWeight * popularity[static_cast<std::size_t>(i)];
        }
        scores.append(std::move(candidateScore));
    }
    return detail::rankAdmitted(context, m_config.ranking, admitted, scores, id(), true);
}

QList<Recommendation> ContentBasedRecommender::coldStart(const RecommendationContext &context) const
{
    // Taste is unknown, so the history's languages are too: use the device's.
    RecommendationContext neutral = context;
    neutral.profile = TasteProfile();

    const QList<detail::Admitted> admitted = detail::admitCandidates(neutral, m_config.ranking);
    const std::vector<double> popularity = detail::popularityPercentiles(neutral, admitted);

    QList<CandidateScore> scores;
    scores.reserve(admitted.size());
    for (qsizetype i = 0; i < admitted.size(); ++i) {
        const Candidate &candidate = neutral.candidates.at(admitted.at(i).index);
        const double popular =
            m_config.coldStartPopularity * popularity[static_cast<std::size_t>(i)];
        const double starter = candidate.starterPick ? m_config.coldStartStarterPick : 0.0;
        const double local = candidate.downloaded ? m_config.coldStartDownloaded : 0.0;
        const double total = popular + starter + local;

        CandidateScore candidateScore;
        candidateScore.relevance = total;
        if (starter > 0.0)
            candidateScore.reasons.append(
                Reason{ReasonKind::StarterPick, {}, {}, {}, 0, starter / total});
        if (popular > 0.0) {
            candidateScore.reasons.append(
                Reason{ReasonKind::Popular, candidate.provider, {}, {}, 0, popular / total});
        }
        if (local > 0.0)
            candidateScore.reasons.append(
                Reason{ReasonKind::Downloaded, {}, {}, {}, 0, local / total});
        std::stable_sort(
            candidateScore.reasons.begin(), candidateScore.reasons.end(),
            [](const Reason &left, const Reason &right) { return left.strength > right.strength; });
        scores.append(std::move(candidateScore));
    }
    return detail::rankAdmitted(neutral, m_config.ranking, admitted, scores, id(), false);
}

QList<Recommendation>
ContentBasedRecommender::moreLikeThis(const BookFeatures &seed, const QString &seedKey,
                                      const RecommendationContext &context) const
{
    const FeatureSet seedFeatures = featureSet(seed);
    detail::AdmitOptions options;
    options.excludeKeys.insert(seedKey);
    options.excludeWork = seedFeatures.work;
    if (!seedFeatures.of(FeatureDimension::Language).isEmpty())
        options.requiredLanguage = seedFeatures.of(FeatureDimension::Language).constFirst().key;

    const QList<detail::Admitted> admitted =
        detail::admitCandidates(context, m_config.ranking, options);
    const double blend = context.profile.isEmpty() ? 0.0 : std::clamp(m_config.seedBlend, 0.0, 1.0);

    QList<CandidateScore> scores;
    scores.reserve(admitted.size());
    for (const detail::Admitted &item : admitted) {
        double totalWeight = 0.0;
        double similar = 0.0;
        QList<Contribution> contributions;
        for (const FeatureDimension dimension : AllFeatureDimensions) {
            const double weight = m_config.weight(dimension);
            const QList<FeatureValue> &values = seedFeatures.of(dimension);
            if (dimension == FeatureDimension::Language || weight <= 0.0 || values.isEmpty())
                continue;
            totalWeight += weight;
            const double amount = weight * detail::overlap(values, item.features.of(dimension));
            if (amount <= 0.0)
                continue;
            similar += amount;
            const FeatureValue *shared = firstShared(values, item.features.of(dimension));
            contributions.append(Contribution{dimension, shared->label,
                                              finishedWith(context.profile, dimension, shared->key),
                                              amount});
        }
        if (similar <= 0.0) {
            scores.append(CandidateScore{});
            continue;
        }

        const double similarity = similar / totalWeight;
        CandidateScore candidateScore;
        candidateScore.relevance =
            (1.0 - blend) * similarity + blend * score(item.features, context.profile).relevance;
        candidateScore.reasons = reasonsFrom(contributions);
        for (Reason &reason : candidateScore.reasons)
            reason.strength *= 1.0 - blend;
        candidateScore.reasons.prepend(
            Reason{ReasonKind::SimilarTo, seed.title, {}, seedKey, 0, 1.0 - blend});
        scores.append(std::move(candidateScore));
    }
    return detail::rankAdmitted(context, m_config.ranking, admitted, scores, id(),
                                !context.profile.isEmpty());
}

QList<Recommendation>
ContentBasedRecommender::becauseYouListenedTo(const ListeningRecord &record,
                                              const RecommendationContext &context) const
{
    QList<Recommendation> recommendations = moreLikeThis(record.features, record.key, context);
    for (Recommendation &recommendation : recommendations)
        recommendation.personalised = true;
    return recommendations;
}

QList<ListeningRecord> ContentBasedRecommender::shelfSeeds(const QList<ListeningRecord> &history,
                                                           int count)
{
    QList<const ListeningRecord *> eligible;
    for (const ListeningRecord &record : history) {
        if (!record.abandonedEarly
            && (record.isFinished() || record.furthestFraction() >= SeedFractionForShelf)) {
            eligible.append(&record);
        }
    }
    std::sort(eligible.begin(), eligible.end(),
              [](const ListeningRecord *left, const ListeningRecord *right) {
                  const QDateTime a = left->lastActivityAt();
                  const QDateTime b = right->lastActivityAt();
                  return a != b ? a > b : left->key < right->key;
              });

    QList<ListeningRecord> seeds;
    QSet<QString> authors;
    for (const ListeningRecord *record : eligible) {
        if (seeds.size() >= count)
            break;
        const QString author = firstAuthorKey(*record);
        if (authors.contains(author))
            continue;
        authors.insert(author);
        seeds.append(*record);
    }
    return seeds;
}

} // namespace dogear::recommend
