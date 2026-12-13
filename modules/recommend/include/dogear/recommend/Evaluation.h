// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Candidate.h>
#include <dogear/recommend/ListeningRecord.h>
#include <dogear/recommend/Recommender.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include <QDateTime>
#include <QList>
#include <QString>

namespace dogear::recommend {

struct EvaluationConfig {
    int heldOut = 3; ///< The most recently finished books to hide and predict.
    int k = 10;      ///< Size of the list a hit must appear in.
    TasteProfileConfig profile;
    QStringList preferredLanguages;
};

struct EvaluationCase {
    QString heldOutKey;
    int rank = 0; ///< 1-based position in the list; 0 when not in the top k.

    friend bool operator==(const EvaluationCase &, const EvaluationCase &) = default;
};

struct EvaluationResult {
    int cases = 0;
    double hitRate = 0.0;            ///< Share of cases with the book in the top k.
    double meanReciprocalRank = 0.0; ///< Mean of 1/rank, 0 for misses (MRR@k).
    QList<EvaluationCase> details;   ///< Oldest held-out book first.
};

/// Offline evaluation: "would the recommender have predicted what the
/// listener actually finished next?" For each of the most recently finished
/// books, oldest first, the recommender sees only what happened before that
/// book was finished (records whose last activity is earlier) and is asked
/// for k recommendations from @p catalogue. A held-out book missing from the
/// catalogue is added as a candidate built from its record.
///
/// Use it to compare strategies (a new AI scorer against the content-based
/// baseline) on real or synthetic histories. Deterministic.
[[nodiscard]] EvaluationResult evaluateHoldOut(const Recommender &recommender,
                                               const QList<ListeningRecord> &history,
                                               const QList<Candidate> &catalogue,
                                               const EvaluationConfig &config = {});

} // namespace dogear::recommend
