// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/Recommender.h>

namespace dogear::recommend {

QLatin1StringView reasonKindName(ReasonKind kind)
{
    switch (kind) {
    case ReasonKind::NextInSeries:
        return QLatin1StringView{"nextInSeries"};
    case ReasonKind::StartsSeries:
        return QLatin1StringView{"startsSeries"};
    case ReasonKind::SameAuthor:
        return QLatin1StringView{"sameAuthor"};
    case ReasonKind::SameNarrator:
        return QLatin1StringView{"sameNarrator"};
    case ReasonKind::SameSeries:
        return QLatin1StringView{"sameSeries"};
    case ReasonKind::SimilarGenre:
        return QLatin1StringView{"similarGenre"};
    case ReasonKind::SimilarTopic:
        return QLatin1StringView{"similarTopic"};
    case ReasonKind::SameEra:
        return QLatin1StringView{"sameEra"};
    case ReasonKind::SimilarLength:
        return QLatin1StringView{"similarLength"};
    case ReasonKind::SimilarTo:
        return QLatin1StringView{"similarTo"};
    case ReasonKind::Popular:
        return QLatin1StringView{"popular"};
    case ReasonKind::StarterPick:
        return QLatin1StringView{"starterPick"};
    case ReasonKind::Downloaded:
        return QLatin1StringView{"downloaded"};
    case ReasonKind::Model:
        break;
    }
    return QLatin1StringView{"model"};
}

} // namespace dogear::recommend
