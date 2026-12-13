// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace dogear::recommend {

inline constexpr qint64 BytesPerMegabyte = 1000LL * 1000;
inline constexpr qint64 BytesPerGigabyte = 1000LL * BytesPerMegabyte;

/// The listener's automatic-download settings (OB-18). The defaults follow
/// ADR-018 and LR-DSC-12: everything off, unmetered only, 2 books / 1 GB.
struct AutoDownloadSettings {
    bool nextInSeries = false;
    int seriesBooksAhead = 1; ///< How many upcoming books of the series to fetch.
    /// Fetch the next book once the current one is this far along, 0..1.
    double seriesTriggerFraction = 0.5;

    bool recommended = false;
    int recommendedCount = 2; ///< Unstarted automatic recommendations kept at most.

    bool unmeteredOnly = true;             ///< "Wi-Fi only". Off means metered data may be used.
    qint64 budgetBytes = BytesPerGigabyte; ///< All automatic downloads together.
    qint64 maxDownloadBytes = 0;           ///< Per download; 0 means only the budget applies.
    /// Never leave less than this free on the device (LR-DSC-6).
    qint64 minFreeSpaceBytes = 500 * BytesPerMegabyte;
};

enum class NetworkKind {
    Offline,
    Unmetered,
    Metered,
    Unknown, ///< Treated as metered.
};

/// A book that could be fetched.
struct DownloadOption {
    QString key;           ///< Candidate key.
    qint64 sizeBytes = -1; ///< -1 when unknown; unknown sizes are never fetched automatically.
    bool downloaded = false;
    bool queued = false;      ///< Queued or downloading already.
    bool downloadable = true; ///< The catalogue offers a file to download.

    friend bool operator==(const DownloadOption &, const DownloadOption &) = default;
};

/// What is true right now. Assembled by the app.
struct AutoDownloadState {
    QString currentKey;           ///< Book in progress; empty when none.
    double currentFraction = 0.0; ///< How far along it is, 0..1.
    /// Upcoming books of its series, nearest first (SeriesNavigation::upcomingKeys).
    QList<DownloadOption> nextInSeries;
    /// Recommendations in rank order.
    QList<DownloadOption> recommended;
    /// Automatic recommendation downloads (queued or done) not yet started.
    int pendingRecommended = 0;

    NetworkKind network = NetworkKind::Unknown;
    qint64 freeSpaceBytes = -1; ///< -1 when unknown.
    /// Bytes held or being fetched by automatic downloads the listener kept.
    qint64 automaticBytesUsed = 0;
    /// Automatic downloads the listener removed: never fetched again.
    QSet<QString> declinedKeys;
};

enum class AutoDownloadPurpose {
    NextInSeries,
    Recommended,
};

enum class AutoDownloadReason {
    // For: the download starts.
    SeriesBookDue,
    RecommendationDue,
    // Against.
    FeatureOff,
    NoBookInProgress,
    NotYetDue,   ///< The current book is not far enough along.
    BeyondCount, ///< More books ahead / recommendations than the settings allow.
    AlreadyDownloaded,
    AlreadyQueued,
    Duplicate, ///< Listed twice, or the book being heard.
    Declined,  ///< The listener removed it before.
    NotDownloadable,
    UnknownSize,
    OverSizeCap,
    OverBudget,
    LowFreeSpace,
    BlockedByEarlierBook, ///< An earlier book of the series could not be fetched.
    WaitingForUnmetered,  ///< Would start, but only on Wi-Fi / unmetered data.
    Offline,              ///< Would start, but there is no network.
};

[[nodiscard]] QLatin1StringView autoDownloadReasonName(AutoDownloadReason reason);

struct AutoDownloadDecision {
    QString key;
    AutoDownloadPurpose purpose = AutoDownloadPurpose::NextInSeries;
    bool start = false;
    AutoDownloadReason reason = AutoDownloadReason::FeatureOff;
    qint64 sizeBytes = -1;

    friend bool operator==(const AutoDownloadDecision &, const AutoDownloadDecision &) = default;
};

struct AutoDownloadPlan {
    /// Keys to start now, in order. The app enqueues them and announces each
    /// with a one-action Remove (LR-DSC-12).
    QStringList toStart;
    qint64 plannedBytes = 0;
    /// Every option considered, in order, with the reason for or against it.
    QList<AutoDownloadDecision> decisions;
    /// Something would start on an unmetered connection.
    bool waitingForNetwork = false;

    friend bool operator==(const AutoDownloadPlan &, const AutoDownloadPlan &) = default;
};

/// Decides which automatic downloads to start (OB-18). Pure: the same inputs
/// always give the same plan, and once the plan has been carried out
/// (options marked queued, their bytes added to automaticBytesUsed) planning
/// again starts nothing new. Series books come first, nearest first, then
/// recommendations in rank order. The app executes the plan.
[[nodiscard]] AutoDownloadPlan planAutoDownloads(const AutoDownloadSettings &settings,
                                                 const AutoDownloadState &state);

} // namespace dogear::recommend
