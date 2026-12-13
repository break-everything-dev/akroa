// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/Candidate.h>
#include <dogear/recommend/ListeningRecord.h>
#include <dogear/recommend/TasteProfile.h>

#include <QLatin1StringView>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace dogear::recommend {

/// What a reason refers to. The UI turns a Reason into a sentence; this module
/// never produces user-visible text.
enum class ReasonKind {
    NextInSeries,  ///< value: series; detail: position ("3"); relatedKey: the book before it.
    StartsSeries,  ///< value: series; detail: position ("1").
    SameAuthor,    ///< value: author; count: their books the listener finished.
    SameNarrator,  ///< value: narrator; count as above.
    SameSeries,    ///< value: series; count as above.
    SimilarGenre,  ///< value: genre; count as above.
    SimilarTopic,  ///< value: topic; count as above.
    SameEra,       ///< value: "1850-1899" or an era tag; count as above.
    SimilarLength, ///< value: "short", "medium", "long" or "epic"; count as above.
    SimilarTo,     ///< value: title of relatedKey ("more like this", "because you listened to").
    Popular,       ///< Not personalised: popular in its catalogue.
    StarterPick,   ///< Not personalised: curated good first listen.
    Downloaded,    ///< Not personalised: already on this device.
    Model,         ///< From a strategy outside this module (e.g. AI); value: its own words.
};

/// Stable lower-case name ("sameAuthor"), for logs, JSON and UI string lookup.
[[nodiscard]] QLatin1StringView reasonKindName(ReasonKind kind);

/// One structured explanation: "Because you finished 3 books by Jane Austen"
/// is {SameAuthor, "Jane Austen", count 3}.
struct Reason {
    ReasonKind kind = ReasonKind::Model;
    QString value;         ///< Display form of what matched.
    QString detail;        ///< Kind-specific extra, see ReasonKind.
    QString relatedKey;    ///< The book the reason refers to, when there is one.
    int count = 0;         ///< Supporting books, see ReasonKind.
    double strength = 0.0; ///< Share of the score this reason accounts for, 0..1.

    friend bool operator==(const Reason &, const Reason &) = default;
};

struct Recommendation {
    QString candidateKey;
    /// Relevance 0..1. The list order is the ranking: diversity re-ranking
    /// may place a slightly lower score before a higher one.
    double score = 0.0;
    QList<Reason> reasons; ///< Strongest first. Never empty.
    /// False on the cold-start path: label the shelf "Popular", not "For you".
    bool personalised = true;
    /// Next book of a series in progress: shown first (LR-SER-4).
    bool pinned = false;
    QString source; ///< Recommender::id() of the strategy that produced it.

    friend bool operator==(const Recommendation &, const Recommendation &) = default;
};

/// Everything a recommender may look at. Assembled by the app.
struct RecommendationContext {
    TasteProfile profile;
    QList<ListeningRecord> history;
    QList<Candidate> candidates;
    /// "Not interested" (LR-DSC-11): candidate keys or aliases, never shown again.
    QSet<QString> dismissedKeys;
    /// BCP 47 tags (device languages). Used only when the history says nothing
    /// about language, e.g. on first start.
    QStringList preferredLanguages;
    int limit = 10; ///< Maximum number of recommendations.
};

/// A recommendation strategy. Implementations are pure and deterministic:
/// the same context gives the same list in the same order. Calls are
/// synchronous and can take tens of milliseconds for tens of thousands of
/// candidates, so the app calls them off the GUI thread. Implementations are
/// immutable after construction and therefore safe to call from any thread.
class Recommender
{
public:
    virtual ~Recommender() = default;
    Recommender(const Recommender &) = delete;
    Recommender &operator=(const Recommender &) = delete;

    /// Short stable identifier ("content"), recorded in Recommendation::source.
    [[nodiscard]] virtual QString id() const = 0;
    [[nodiscard]] virtual QList<Recommendation>
    recommend(const RecommendationContext &context) const = 0;

protected:
    Recommender() = default;
};

} // namespace dogear::recommend
