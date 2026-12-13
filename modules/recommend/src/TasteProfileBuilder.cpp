// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/TasteProfileBuilder.h>

#include <algorithm>
#include <cmath>
#include <map>

namespace dogear::recommend {

namespace {

constexpr double MsPerDay = 24.0 * 60.0 * 60.0 * 1000.0;

struct Tally {
    QString label;
    double signal = 0.0; ///< Sum of reaction x recency x share.
    double mass = 0.0;   ///< Sum of recency x share.
    int started = 0;
    int finished = 0;
    int relistened = 0;
    int abandoned = 0;
};

// Ordered maps: iteration order must not depend on the process's hash seed.
using Tallies = std::array<std::map<QString, Tally>, FeatureDimensionCount>;

QList<const ListeningRecord *> sortedByKey(const QList<ListeningRecord> &records)
{
    QList<const ListeningRecord *> sorted;
    sorted.reserve(records.size());
    for (const ListeningRecord &record : records)
        sorted.append(&record);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const ListeningRecord *left, const ListeningRecord *right) {
                         return left->key < right->key;
                     });
    return sorted;
}

void addRecord(Tallies &tallies, const ListeningRecord &record, double signal, double recency)
{
    const FeatureSet features = featureSet(record.features);
    for (const FeatureDimension dimension : AllFeatureDimensions) {
        const QList<FeatureValue> &values = features.of(dimension);
        if (values.isEmpty())
            continue;
        const double share = 1.0 / std::sqrt(static_cast<double>(values.size()));
        for (const FeatureValue &value : values) {
            Tally &tally = tallies[static_cast<std::size_t>(dimension)][value.key];
            if (tally.label.isEmpty())
                tally.label = value.label;
            tally.signal += signal * recency * share;
            tally.mass += recency * share;
            ++tally.started;
            if (record.isFinished())
                ++tally.finished;
            tally.relistened += std::max(0, record.timesFinished - 1);
            if (signal < 0.0)
                ++tally.abandoned;
        }
    }
}

Affinity toAffinity(const QString &key, const Tally &tally, const TasteProfileConfig &config)
{
    Affinity affinity;
    affinity.key = key;
    affinity.label = tally.label;
    const double denominator = tally.mass + std::max(0.0, config.priorStrength);
    affinity.weight = denominator > 0.0 ? std::clamp(tally.signal / denominator, -1.0, 1.0) : 0.0;
    affinity.evidence = tally.mass;
    affinity.booksStarted = tally.started;
    affinity.booksFinished = tally.finished;
    affinity.timesRelistened = tally.relistened;
    affinity.booksAbandoned = tally.abandoned;
    return affinity;
}

} // namespace

double engagementSignal(const ListeningRecord &record, const TasteProfileConfig &config)
{
    if (record.isFinished()) {
        const int relistens =
            std::clamp(record.timesFinished - 1, 0, std::max(0, config.maxRelistensCounted));
        return config.finishedSignal + config.relistenSignal * relistens;
    }
    if (record.abandonedEarly)
        return config.abandonedSignal;
    if (record.status != ReadingStatus::InProgress)
        return 0.0;

    // Sampling a book for a moment says nothing. When the record carries no
    // times at all, any progress counts.
    const qint64 reachedMs = std::max(record.totalListenedMs, record.furthestPositionMs);
    const bool sampledOnly =
        reachedMs > 0 ? reachedMs < config.minEngagementMs : record.furthestFraction() <= 0.0;
    if (sampledOnly)
        return 0.0;
    return config.startedSignal + config.progressSignal * record.furthestFraction();
}

double recencyFactor(const QDateTime &when, const QDateTime &now, const TasteProfileConfig &config)
{
    if (!when.isValid() || !now.isValid() || config.recencyHalfLifeDays <= 0.0)
        return 1.0;
    const double ageDays = std::max(0.0, static_cast<double>(when.msecsTo(now)) / MsPerDay);
    const double decayed = std::pow(0.5, ageDays / config.recencyHalfLifeDays);
    return std::max(decayed, std::clamp(config.recencyFloor, 0.0, 1.0));
}

TasteProfile buildTasteProfile(const QList<ListeningRecord> &records, const QDateTime &now,
                               const TasteProfileConfig &config)
{
    Tallies tallies;
    int engagedBooks = 0;
    for (const ListeningRecord *record : sortedByKey(records)) {
        const double signal = engagementSignal(*record, config);
        if (signal == 0.0)
            continue;
        if (signal > 0.0)
            ++engagedBooks;
        addRecord(tallies, *record, signal, recencyFactor(record->lastActivityAt(), now, config));
    }

    TasteProfile profile;
    profile.setBuiltAt(now);
    profile.setEngagedBooks(engagedBooks);
    for (const FeatureDimension dimension : AllFeatureDimensions) {
        QList<Affinity> affinities;
        for (const auto &[key, tally] : tallies[static_cast<std::size_t>(dimension)])
            affinities.append(toAffinity(key, tally, config));
        profile.setAffinities(dimension, std::move(affinities));
    }
    return profile;
}

} // namespace dogear::recommend
