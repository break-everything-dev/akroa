// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/recommend/ListeningRecord.h>
#include <dogear/recommend/TasteProfile.h>

#include <QDateTime>
#include <QList>

namespace dogear::recommend {

/// How listening behaviour is turned into taste. The defaults encode:
/// finishing says more than starting, re-listening more than finishing,
/// giving up early is a mild negative, and old listening fades but never
/// disappears.
struct TasteProfileConfig {
    double startedSignal = 0.2;  ///< A book begun in earnest.
    double progressSignal = 0.6; ///< Added in proportion to how far the listener got.
    double finishedSignal = 1.0;
    double relistenSignal = 0.5; ///< Added per completion after the first...
    int maxRelistensCounted = 3; ///< ...up to this many.
    double abandonedSignal = -0.5;

    /// A book's influence halves every this many days since it was last played.
    double recencyHalfLifeDays = 180.0;
    /// ...but never drops below this share: taste fades, it does not vanish.
    double recencyFloor = 0.2;

    /// Pseudo-observations of "no opinion" mixed into every affinity. One
    /// finished book is a hint; several are a pattern. Also what keeps a
    /// prolific feature from drowning a rare one: weights saturate with
    /// evidence instead of growing with the number of books.
    double priorStrength = 2.0;

    /// Listening for less than this (and getting no further) is sampling,
    /// not a signal either way.
    qint64 minEngagementMs = 2LL * 60 * 1000;
};

/// The listener's reaction to one book: negative when abandoned, 0 when the
/// record carries no signal, positive otherwise (above finishedSignal when
/// re-listened).
[[nodiscard]] double engagementSignal(const ListeningRecord &record,
                                      const TasteProfileConfig &config = {});

/// Weight of something that happened at @p when, seen from @p now:
/// 1 for now or an unknown time, halving every half-life down to the floor.
[[nodiscard]] double recencyFactor(const QDateTime &when, const QDateTime &now,
                                   const TasteProfileConfig &config = {});

/// Learns a taste profile from the listening history.
///
/// For every feature value the weight is the recency-weighted mean reaction
/// to the books carrying it, shrunk towards 0 by TasteProfileConfig::priorStrength
/// and clamped to -1..1. A book with several values in one dimension (three
/// genres) spreads its vote so it does not count three times.
///
/// Pure and deterministic; the result does not depend on the order of
/// @p records.
[[nodiscard]] TasteProfile buildTasteProfile(const QList<ListeningRecord> &records,
                                             const QDateTime &now,
                                             const TasteProfileConfig &config = {});

} // namespace dogear::recommend
