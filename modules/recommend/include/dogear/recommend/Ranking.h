// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Recommender.h>
#include <dogear/recommend/SeriesNavigator.h>

#include <QList>

namespace dogear::recommend {

/// How much one strategy thinks a candidate fits, and why.
struct CandidateScore {
    double relevance = 0.0; ///< 0..1; 0 means "no reason to recommend".
    QList<Reason> reasons;  ///< Strongest first.

    friend bool operator==(const CandidateScore &, const CandidateScore &) = default;
};

/// The rules every ranking strategy shares: what may be shown at all, how
/// series and languages are handled, and how much variety the list has.
///
/// Excluded always: candidates the listener dismissed, books they already
/// started or finished, a second copy of the same book (local copies win
/// over catalogue entries), and later books of a series (book 5 of a series
/// they have not started; book 6 when book 3 is next).
struct RankingConfig {
    /// Score multiplier for a language the listener does not listen in.
    /// 0 excludes such candidates (the default: near-absolute preference).
    double otherLanguageFactor = 0.0;
    /// Score multiplier for another recording of a book already heard.
    double sameWorkFactor = 0.1;
    /// Candidates need more relevance than this to be shown.
    double minRelevance = 0.0;
    /// Next book of each series in progress goes first (LR-SER-4).
    bool pinNextInSeries = true;
    double pinnedScore = 1.0;
    /// Maximal marginal relevance: 0 ranks by relevance only; 0.3 trades
    /// 0.3 of relevance for not repeating authors, series and narrators.
    double diversity = 0.3;
    /// Only the best this many are considered for diversity re-ranking.
    int diversityPool = 200;
    int maxReasons = 3;
    SeriesNavigatorConfig series;
};

} // namespace dogear::recommend
