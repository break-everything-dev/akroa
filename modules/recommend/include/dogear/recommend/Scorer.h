// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Ranking.h>
#include <dogear/recommend/Recommender.h>

#include <QList>
#include <QString>

namespace dogear::recommend {

/// The extension point for new ranking ideas, AI-based ones included
/// (embeddings, a learned model, an LLM re-ranker over a short list).
///
/// A Scorer only judges relevance. Wrapped in a ScorerRecommender it gets
/// the module's rules for free: dismissed, heard and duplicate books are
/// removed before it is called, series and language rules are applied, the
/// next book of a series in progress is pinned and the list is diversified.
///
/// Implementations are pure and synchronous: no I/O, no network, no waiting.
/// Anything slow (computing embeddings, asking a service) happens in the app
/// beforehand; its results are handed to the scorer's constructor.
class Scorer
{
public:
    virtual ~Scorer() = default;
    Scorer(const Scorer &) = delete;
    Scorer &operator=(const Scorer &) = delete;

    /// Short stable identifier, recorded in Recommendation::source.
    [[nodiscard]] virtual QString id() const = 0;

    /// One score per candidate, in the same order. Candidates that passed the
    /// rules, sorted by key. Return relevance 0 for "do not recommend"; give
    /// every non-zero score at least one reason (ReasonKind::Model when none
    /// of the structured kinds fits).
    [[nodiscard]] virtual QList<CandidateScore>
    score(const QList<Candidate> &candidates, const RecommendationContext &context) const = 0;

protected:
    Scorer() = default;
};

} // namespace dogear::recommend
