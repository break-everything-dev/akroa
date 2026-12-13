// SPDX-License-Identifier: GPL-3.0-or-later
#include "RankingPipeline.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>

namespace dogear::recommend::detail {

namespace {

// Diversity similarity weights; they add up to 1.
constexpr double AuthorSimilarity = 0.5;
constexpr double SeriesSimilarity = 0.25;
constexpr double NarratorSimilarity = 0.1;
constexpr double GenreSimilarity = 0.1;
constexpr double TopicSimilarity = 0.05;

constexpr double SingleFigurePercentile = 0.5;

bool isTouched(const ListeningRecord &record)
{
    return record.status != ReadingStatus::NotStarted || record.timesFinished > 0
        || record.abandonedEarly;
}

bool isEngaged(const ListeningRecord &record)
{
    return record.isFinished()
        || (record.status == ReadingStatus::InProgress && !record.abandonedEarly);
}

bool matchesAny(const Candidate &candidate, const QSet<QString> &keys)
{
    if (keys.contains(candidate.key))
        return true;
    return std::any_of(candidate.aliases.cbegin(), candidate.aliases.cend(),
                       [&keys](const QString &alias) { return keys.contains(alias); });
}

QSet<QString> allowedLanguages(const RecommendationContext &context)
{
    QSet<QString> allowed;
    for (const Affinity &affinity : context.profile.affinities(FeatureDimension::Language)) {
        if (affinity.weight > 0.0)
            allowed.insert(affinity.key);
    }
    if (!allowed.isEmpty())
        return allowed;
    for (const QString &language : context.preferredLanguages) {
        const QString key = languageKey(language);
        if (!key.isEmpty())
            allowed.insert(key);
    }
    return allowed;
}

/// Candidate order for de-duplication: a copy on the device beats a library
/// entry beats a catalogue entry; then by key.
QList<qsizetype> dedupOrder(const QList<Candidate> &candidates)
{
    QList<qsizetype> order(candidates.size());
    for (qsizetype i = 0; i < candidates.size(); ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [&candidates](qsizetype left, qsizetype right) {
        const Candidate &a = candidates.at(left);
        const Candidate &b = candidates.at(right);
        if (a.downloaded != b.downloaded)
            return a.downloaded;
        if (a.bookId.isValid() != b.bookId.isValid())
            return a.bookId.isValid();
        return a.key != b.key ? a.key < b.key : left < right;
    });
    return order;
}

/// What the listener has done with a series, and which book comes next.
struct SeriesPlan {
    QString nextKey;
    double anchorLast = 0.0; ///< Last position reached; NaN when unknown.
    int finishedCount = 0;
    QString anchorKey;
    QDateTime activity;
};

const ListeningRecord *pickAnchor(const QList<const ListeningRecord *> &engaged, const QString &key)
{
    const auto lastPosition = [&key](const ListeningRecord *record) {
        for (const SeriesMembership &membership : record->features.series) {
            if (seriesKey(membership) == key)
                return SeriesSequence::parse(membership.sequence).last;
        }
        return std::numeric_limits<double>::quiet_NaN();
    };
    const ListeningRecord *best = nullptr;
    double bestLast = std::numeric_limits<double>::quiet_NaN();
    for (const ListeningRecord *record : engaged) {
        const double last = lastPosition(record);
        bool better = false;
        if (!best) {
            better = true;
        } else if (std::isnan(last) != std::isnan(bestLast)) {
            better = !std::isnan(last);
        } else if (!std::isnan(last) && last != bestLast) {
            better = last > bestLast;
        } else if (record->isFinished() != best->isFinished()) {
            better = record->isFinished();
        } else if (record->lastActivityAt() != best->lastActivityAt()) {
            better = record->lastActivityAt() > best->lastActivityAt();
        }
        if (better) {
            best = record;
            bestLast = last;
        }
    }
    return best;
}

std::map<QString, SeriesPlan> planSeries(const RecommendationContext &context,
                                         const RankingConfig &config,
                                         const QList<qsizetype> &admissible,
                                         const QSet<QString> &admissibleKeys)
{
    std::map<QString, QList<const ListeningRecord *>> recordsBySeries;
    for (const ListeningRecord &record : context.history) {
        QSet<QString> seen;
        for (const SeriesMembership &membership : record.features.series) {
            const QString key = seriesKey(membership);
            if (!key.isEmpty() && !seen.contains(key)) {
                seen.insert(key);
                recordsBySeries[key].append(&record);
            }
        }
    }

    const SeriesNavigator navigator(config.series);
    std::map<QString, SeriesPlan> plans;
    for (auto &[key, records] : recordsBySeries) {
        std::sort(records.begin(), records.end(),
                  [](const ListeningRecord *left, const ListeningRecord *right) {
                      return left->key < right->key;
                  });
        QList<const ListeningRecord *> engaged;
        std::copy_if(records.cbegin(), records.cend(), std::back_inserter(engaged),
                     [](const ListeningRecord *record) { return isEngaged(*record); });
        const ListeningRecord *anchor = pickAnchor(engaged, key);
        if (!anchor)
            continue;

        QList<SeriesBook> known;
        for (const ListeningRecord *record : records)
            known.append(seriesBook(*record));
        for (const qsizetype index : admissible) {
            const Candidate &candidate = context.candidates.at(index);
            const bool inSeries =
                std::any_of(candidate.features.series.cbegin(), candidate.features.series.cend(),
                            [&key](const SeriesMembership &membership) {
                                return seriesKey(membership) == key;
                            });
            if (inSeries)
                known.append(seriesBook(candidate));
        }

        SeriesPlan plan;
        plan.anchorKey = anchor->key;
        for (const ListeningRecord *record : engaged)
            plan.activity = std::max(plan.activity, record->lastActivityAt());
        for (const SeriesNavigation &navigation : navigator.navigate(seriesBook(*anchor), known)) {
            if (navigation.seriesKey != key)
                continue;
            plan.finishedCount = navigation.finishedCount;
            const SeriesSequence anchorSequence = SeriesSequence::parse(navigation.sequence);
            plan.anchorLast = anchorSequence.isValid() ? anchorSequence.last
                                                       : std::numeric_limits<double>::quiet_NaN();
            for (const QString &upcoming : navigation.upcomingKeys) {
                if (admissibleKeys.contains(upcoming)) {
                    plan.nextKey = upcoming;
                    break;
                }
            }
        }
        plans.emplace(key, plan);
    }
    return plans;
}

/// Applies the series rules to one candidate. Returns false to exclude it.
bool admitBySeries(Admitted &admitted, const Candidate &candidate,
                   const std::map<QString, SeriesPlan> &plans)
{
    bool hasSeries = false;
    bool allowed = false;
    for (const SeriesMembership &membership : candidate.features.series) {
        const QString key = seriesKey(membership);
        if (key.isEmpty())
            continue;
        hasSeries = true;
        const SeriesSequence sequence = SeriesSequence::parse(membership.sequence);
        const QString name = membership.name.simplified();
        const auto plan = plans.find(key);
        if (plan != plans.cend()) {
            const SeriesPlan &state = plan->second;
            if (state.nextKey == candidate.key) {
                admitted.next = true;
                admitted.seriesActivity = state.activity;
                admitted.seriesReasons.prepend(Reason{ReasonKind::NextInSeries, name,
                                                      membership.sequence.trimmed(),
                                                      state.anchorKey, state.finishedCount, 1.0});
                allowed = true;
            } else if (!sequence.isValid() || std::isnan(state.anchorLast)
                       || sequence.first < state.anchorLast) {
                allowed = true; // An unplaced book or a gap the listener skipped.
            }
            continue;
        }
        if (!sequence.isValid()) {
            allowed = true;
        } else if (sequence.first <= 1.0) {
            admitted.seriesReasons.append(
                Reason{ReasonKind::StartsSeries, name, membership.sequence.trimmed(), {}, 0, 0.0});
            allowed = true;
        }
    }
    return !hasSeries || allowed;
}

} // namespace

QList<Admitted> admitCandidates(const RecommendationContext &context, const RankingConfig &config,
                                const AdmitOptions &options)
{
    QSet<QString> touchedKeys;
    QSet<QString> touchedWorks;
    for (const ListeningRecord &record : context.history) {
        if (!isTouched(record))
            continue;
        touchedKeys.insert(record.key);
        for (const QString &alias : record.aliases)
            touchedKeys.insert(alias);
        const QString work = featureSet(record.features).work;
        if (!work.isEmpty())
            touchedWorks.insert(work);
    }
    const QSet<QString> languages = allowedLanguages(context);

    // Pass 1: everything except the series rules.
    QSet<QString> seen;
    QList<qsizetype> admissible;
    QSet<QString> admissibleKeys;
    QList<Admitted> pending;
    for (const qsizetype index : dedupOrder(context.candidates)) {
        const Candidate &candidate = context.candidates.at(index);
        if (candidate.key.isEmpty() || matchesAny(candidate, seen))
            continue;
        seen.insert(candidate.key);
        for (const QString &alias : candidate.aliases)
            seen.insert(alias);
        if (matchesAny(candidate, touchedKeys) || matchesAny(candidate, context.dismissedKeys)
            || matchesAny(candidate, options.excludeKeys)) {
            continue;
        }

        Admitted admitted;
        admitted.index = index;
        admitted.features = featureSet(candidate.features);
        if (!options.excludeWork.isEmpty() && admitted.features.work == options.excludeWork)
            continue;
        if (touchedWorks.contains(admitted.features.work))
            admitted.factor *= config.sameWorkFactor;

        const QList<FeatureValue> &language = admitted.features.of(FeatureDimension::Language);
        if (!language.isEmpty()) {
            const QString &key = language.constFirst().key;
            if (!options.requiredLanguage.isEmpty() && key != options.requiredLanguage)
                continue;
            if (!languages.isEmpty() && !languages.contains(key))
                admitted.factor *= config.otherLanguageFactor;
        }
        if (admitted.factor <= 0.0)
            continue;

        admissible.append(index);
        admissibleKeys.insert(candidate.key);
        pending.append(std::move(admitted));
    }

    // Pass 2: series rules, which depend on what else is admissible.
    const std::map<QString, SeriesPlan> plans =
        planSeries(context, config, admissible, admissibleKeys);
    QList<Admitted> result;
    result.reserve(pending.size());
    for (Admitted &admitted : pending) {
        if (admitBySeries(admitted, context.candidates.at(admitted.index), plans))
            result.append(std::move(admitted));
    }
    std::sort(
        result.begin(), result.end(), [&context](const Admitted &left, const Admitted &right) {
            return context.candidates.at(left.index).key < context.candidates.at(right.index).key;
        });
    return result;
}

std::vector<double> popularityPercentiles(const RecommendationContext &context,
                                          const QList<Admitted> &admitted)
{
    std::map<QString, std::vector<double>> figures;
    for (const Admitted &item : admitted) {
        const Candidate &candidate = context.candidates.at(item.index);
        if (candidate.popularity >= 0.0)
            figures[candidate.provider].push_back(candidate.popularity);
    }
    for (auto &[provider, values] : figures)
        std::sort(values.begin(), values.end());

    std::vector<double> percentiles(static_cast<std::size_t>(admitted.size()), 0.0);
    for (qsizetype i = 0; i < admitted.size(); ++i) {
        const Candidate &candidate = context.candidates.at(admitted.at(i).index);
        if (candidate.popularity < 0.0)
            continue;
        const std::vector<double> &values = figures.at(candidate.provider);
        if (values.size() == 1) {
            percentiles[static_cast<std::size_t>(i)] = SingleFigurePercentile;
            continue;
        }
        const auto below = std::lower_bound(values.cbegin(), values.cend(), candidate.popularity);
        percentiles[static_cast<std::size_t>(i)] =
            static_cast<double>(below - values.cbegin()) / static_cast<double>(values.size() - 1);
    }
    return percentiles;
}

double overlap(const QList<FeatureValue> &left, const QList<FeatureValue> &right)
{
    if (left.isEmpty() || right.isEmpty())
        return 0.0;
    int shared = 0;
    auto a = left.cbegin();
    auto b = right.cbegin();
    while (a != left.cend() && b != right.cend()) {
        if (a->key == b->key) {
            ++shared;
            ++a;
            ++b;
        } else if (a->key < b->key) {
            ++a;
        } else {
            ++b;
        }
    }
    return shared / std::sqrt(static_cast<double>(left.size()) * static_cast<double>(right.size()));
}

double diversitySimilarity(const FeatureSet &left, const FeatureSet &right)
{
    if (!left.work.isEmpty() && left.work == right.work)
        return 1.0;
    return AuthorSimilarity
        * overlap(left.of(FeatureDimension::Author), right.of(FeatureDimension::Author))
        + SeriesSimilarity
        * overlap(left.of(FeatureDimension::Series), right.of(FeatureDimension::Series))
        + NarratorSimilarity
        * overlap(left.of(FeatureDimension::Narrator), right.of(FeatureDimension::Narrator))
        + GenreSimilarity
        * overlap(left.of(FeatureDimension::Genre), right.of(FeatureDimension::Genre))
        + TopicSimilarity
        * overlap(left.of(FeatureDimension::Topic), right.of(FeatureDimension::Topic));
}

ReasonKind reasonFor(FeatureDimension dimension)
{
    switch (dimension) {
    case FeatureDimension::Author:
        return ReasonKind::SameAuthor;
    case FeatureDimension::Narrator:
        return ReasonKind::SameNarrator;
    case FeatureDimension::Series:
        return ReasonKind::SameSeries;
    case FeatureDimension::Genre:
        return ReasonKind::SimilarGenre;
    case FeatureDimension::Topic:
        return ReasonKind::SimilarTopic;
    case FeatureDimension::Era:
        return ReasonKind::SameEra;
    case FeatureDimension::Length:
        return ReasonKind::SimilarLength;
    case FeatureDimension::Language:
        break;
    }
    return ReasonKind::Model;
}

QList<Recommendation> rankAdmitted(const RecommendationContext &context,
                                   const RankingConfig &config, const QList<Admitted> &admitted,
                                   const QList<CandidateScore> &scores, const QString &source,
                                   bool personalised)
{
    struct Entry {
        qsizetype item = 0;
        double score = 0.0;
        QList<Reason> reasons;
    };
    const auto keyOf = [&](const Entry &entry) -> const QString & {
        return context.candidates.at(admitted.at(entry.item).index).key;
    };
    const qsizetype maxReasons = std::max(1, config.maxReasons);

    QList<Entry> pinned;
    QList<Entry> regular;
    for (qsizetype i = 0; i < admitted.size() && i < scores.size(); ++i) {
        const Admitted &item = admitted.at(i);
        const CandidateScore &score = scores.at(i);
        QList<Reason> reasons = score.reasons.mid(0, maxReasons);
        if (item.next) {
            reasons = item.seriesReasons + score.reasons.mid(0, maxReasons - 1);
            if (config.pinNextInSeries) {
                pinned.append(Entry{i, config.pinnedScore, reasons});
                continue;
            }
        } else {
            reasons += item.seriesReasons;
        }
        const double relevance = std::clamp(score.relevance, 0.0, 1.0) * item.factor;
        if (relevance > config.minRelevance && !score.reasons.isEmpty())
            regular.append(Entry{i, relevance, reasons});
    }

    std::sort(pinned.begin(), pinned.end(), [&](const Entry &left, const Entry &right) {
        const QDateTime &a = admitted.at(left.item).seriesActivity;
        const QDateTime &b = admitted.at(right.item).seriesActivity;
        return a != b ? a > b : keyOf(left) < keyOf(right);
    });
    const qsizetype limit = std::max(0, context.limit);
    pinned = pinned.mid(0, limit);

    std::sort(regular.begin(), regular.end(), [&](const Entry &left, const Entry &right) {
        return left.score != right.score ? left.score > right.score : keyOf(left) < keyOf(right);
    });
    const qsizetype wanted = limit - pinned.size();
    regular = regular.mid(0, std::max<qsizetype>(wanted, config.diversityPool));

    // Maximal marginal relevance against everything already chosen.
    QList<Entry> chosen = pinned;
    const double diversity = std::clamp(config.diversity, 0.0, 1.0);
    std::vector<double> maxSimilarity(static_cast<std::size_t>(regular.size()), 0.0);
    std::vector<bool> used(static_cast<std::size_t>(regular.size()), false);
    const auto absorb = [&](const Entry &picked) {
        if (diversity <= 0.0)
            return;
        const FeatureSet &features = admitted.at(picked.item).features;
        for (qsizetype j = 0; j < regular.size(); ++j) {
            const auto slot = static_cast<std::size_t>(j);
            if (!used[slot]) {
                maxSimilarity[slot] = std::max(
                    maxSimilarity[slot],
                    diversitySimilarity(features, admitted.at(regular.at(j).item).features));
            }
        }
    };
    for (const Entry &entry : pinned)
        absorb(entry);
    for (qsizetype round = 0; round < wanted && round < regular.size(); ++round) {
        qsizetype best = -1;
        double bestValue = 0.0;
        for (qsizetype j = 0; j < regular.size(); ++j) {
            const auto slot = static_cast<std::size_t>(j);
            if (used[slot])
                continue;
            const double value =
                (1.0 - diversity) * regular.at(j).score - diversity * maxSimilarity[slot];
            if (best < 0 || value > bestValue) {
                best = j;
                bestValue = value;
            }
        }
        used[static_cast<std::size_t>(best)] = true;
        chosen.append(regular.at(best));
        absorb(regular.at(best));
    }

    QList<Recommendation> recommendations;
    recommendations.reserve(chosen.size());
    for (const Entry &entry : chosen) {
        const bool isPinned = config.pinNextInSeries && admitted.at(entry.item).next;
        recommendations.append(Recommendation{keyOf(entry), entry.score, entry.reasons,
                                              personalised, isPinned, source});
    }
    return recommendations;
}

} // namespace dogear::recommend::detail
