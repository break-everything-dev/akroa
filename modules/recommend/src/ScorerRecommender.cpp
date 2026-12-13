// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/ScorerRecommender.h>

#include "RankingPipeline.h"

namespace dogear::recommend {

ScorerRecommender::ScorerRecommender(std::unique_ptr<const Scorer> scorer, RankingConfig config)
    : m_scorer(std::move(scorer))
    , m_config(std::move(config))
{
    Q_ASSERT(m_scorer);
}

QString ScorerRecommender::id() const
{
    return m_scorer->id();
}

QList<Recommendation> ScorerRecommender::recommend(const RecommendationContext &context) const
{
    const QList<detail::Admitted> admitted = detail::admitCandidates(context, m_config);
    QList<Candidate> eligible;
    eligible.reserve(admitted.size());
    for (const detail::Admitted &item : admitted)
        eligible.append(context.candidates.at(item.index));

    QList<CandidateScore> scores = m_scorer->score(eligible, context);
    // A scorer that returns too few scores has nothing to say about the rest.
    scores.resize(eligible.size());
    return detail::rankAdmitted(context, m_config, admitted, scores, id(),
                                !context.history.isEmpty());
}

} // namespace dogear::recommend
