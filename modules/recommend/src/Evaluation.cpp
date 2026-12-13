// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/Evaluation.h>

#include <algorithm>

namespace dogear::recommend {

namespace {

bool sameBook(const Candidate &candidate, const ListeningRecord &record)
{
    if (candidate.key == record.key || record.aliases.contains(candidate.key))
        return true;
    return candidate.aliases.contains(record.key);
}

Candidate candidateFor(const ListeningRecord &record, const QList<Candidate> &catalogue)
{
    for (const Candidate &candidate : catalogue) {
        if (sameBook(candidate, record))
            return candidate;
    }
    Candidate candidate;
    candidate.key = record.key;
    candidate.aliases = record.aliases;
    candidate.features = record.features;
    return candidate;
}

} // namespace

EvaluationResult evaluateHoldOut(const Recommender &recommender,
                                 const QList<ListeningRecord> &history,
                                 const QList<Candidate> &catalogue, const EvaluationConfig &config)
{
    QList<const ListeningRecord *> finished;
    for (const ListeningRecord &record : history) {
        if (record.isFinished() && record.lastActivityAt().isValid())
            finished.append(&record);
    }
    std::sort(finished.begin(), finished.end(),
              [](const ListeningRecord *left, const ListeningRecord *right) {
                  const QDateTime a = left->lastActivityAt();
                  const QDateTime b = right->lastActivityAt();
                  return a != b ? a < b : left->key < right->key;
              });
    const qsizetype heldOut = std::clamp<qsizetype>(config.heldOut, 0, finished.size());
    const int k = std::max(0, config.k);

    EvaluationResult result;
    double reciprocalRanks = 0.0;
    int hits = 0;
    for (const ListeningRecord *target : finished.mid(finished.size() - heldOut)) {
        const QDateTime cutoff = target->lastActivityAt();
        RecommendationContext context;
        for (const ListeningRecord &record : history) {
            if (record.lastActivityAt().isValid() && record.lastActivityAt() < cutoff)
                context.history.append(record);
        }
        context.profile = buildTasteProfile(context.history, cutoff, config.profile);
        context.preferredLanguages = config.preferredLanguages;
        context.limit = k;

        const Candidate targetCandidate = candidateFor(*target, catalogue);
        context.candidates = catalogue;
        if (!catalogue.contains(targetCandidate))
            context.candidates.append(targetCandidate);

        EvaluationCase evaluated{target->key, 0};
        const QList<Recommendation> ranked = recommender.recommend(context);
        for (qsizetype i = 0; i < ranked.size() && i < k; ++i) {
            if (ranked.at(i).candidateKey == targetCandidate.key) {
                evaluated.rank = static_cast<int>(i) + 1;
                ++hits;
                reciprocalRanks += 1.0 / evaluated.rank;
                break;
            }
        }
        result.details.append(evaluated);
    }

    result.cases = static_cast<int>(result.details.size());
    if (result.cases > 0) {
        result.hitRate = static_cast<double>(hits) / result.cases;
        result.meanReciprocalRank = reciprocalRanks / result.cases;
    }
    return result;
}

} // namespace dogear::recommend
