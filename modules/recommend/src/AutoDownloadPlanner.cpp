// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/AutoDownloadPlanner.h>

#include <algorithm>
#include <optional>

namespace dogear::recommend {

namespace {

class Planner
{
public:
    Planner(const AutoDownloadSettings &settings, const AutoDownloadState &state)
        : m_settings(settings)
        , m_state(state)
    {
        if (!state.currentKey.isEmpty())
            m_seen.insert(state.currentKey);
    }

    void planSeries()
    {
        const auto purpose = AutoDownloadPurpose::NextInSeries;
        const int ahead = std::max(0, m_settings.seriesBooksAhead);
        bool blocked = false;
        for (qsizetype i = 0; i < m_state.nextInSeries.size(); ++i) {
            const DownloadOption &option = m_state.nextInSeries.at(i);
            if (!m_settings.nextInSeries) {
                reject(option, purpose, AutoDownloadReason::FeatureOff);
            } else if (m_state.currentKey.isEmpty()) {
                reject(option, purpose, AutoDownloadReason::NoBookInProgress);
            } else if (m_state.currentFraction < m_settings.seriesTriggerFraction) {
                reject(option, purpose, AutoDownloadReason::NotYetDue);
            } else if (i >= ahead) {
                reject(option, purpose, AutoDownloadReason::BeyondCount);
            } else if (blocked) {
                reject(option, purpose, AutoDownloadReason::BlockedByEarlierBook);
            } else {
                const std::optional<AutoDownloadReason> against = consider(option);
                if (!against) {
                    accept(option, purpose, AutoDownloadReason::SeriesBookDue);
                    continue;
                }
                reject(option, purpose, *against);
                // Fetching book 4 without book 3 would only confuse.
                blocked = *against != AutoDownloadReason::AlreadyDownloaded
                    && *against != AutoDownloadReason::AlreadyQueued
                    && *against != AutoDownloadReason::Duplicate;
            }
        }
    }

    void planRecommendations()
    {
        const auto purpose = AutoDownloadPurpose::Recommended;
        int freeSlots =
            std::max(0, m_settings.recommendedCount - std::max(0, m_state.pendingRecommended));
        for (const DownloadOption &option : m_state.recommended) {
            if (!m_settings.recommended) {
                reject(option, purpose, AutoDownloadReason::FeatureOff);
                continue;
            }
            std::optional<AutoDownloadReason> against = consider(option);
            if (!against && freeSlots <= 0)
                against = AutoDownloadReason::BeyondCount;
            if (against) {
                reject(option, purpose, *against);
            } else {
                accept(option, purpose, AutoDownloadReason::RecommendationDue);
                --freeSlots;
            }
        }
    }

    AutoDownloadPlan finish()
    {
        const bool offline = m_state.network == NetworkKind::Offline;
        const bool metered =
            m_state.network == NetworkKind::Metered || m_state.network == NetworkKind::Unknown;
        if (offline || (metered && m_settings.unmeteredOnly)) {
            const AutoDownloadReason wait =
                offline ? AutoDownloadReason::Offline : AutoDownloadReason::WaitingForUnmetered;
            for (AutoDownloadDecision &decision : m_plan.decisions) {
                if (decision.start) {
                    decision.start = false;
                    decision.reason = wait;
                    m_plan.waitingForNetwork = true;
                }
            }
            m_plan.toStart.clear();
            m_plan.plannedBytes = 0;
        }
        return m_plan;
    }

private:
    /// Checks shared by both purposes: the reason against starting
    /// @p option, or nothing when it may start.
    std::optional<AutoDownloadReason> consider(const DownloadOption &option)
    {
        if (option.key.isEmpty() || m_seen.contains(option.key))
            return AutoDownloadReason::Duplicate;
        m_seen.insert(option.key);
        if (option.downloaded)
            return AutoDownloadReason::AlreadyDownloaded;
        if (option.queued)
            return AutoDownloadReason::AlreadyQueued;
        if (m_state.declinedKeys.contains(option.key))
            return AutoDownloadReason::Declined;
        if (!option.downloadable)
            return AutoDownloadReason::NotDownloadable;
        if (option.sizeBytes < 0)
            return AutoDownloadReason::UnknownSize;
        if (m_settings.maxDownloadBytes > 0 && option.sizeBytes > m_settings.maxDownloadBytes)
            return AutoDownloadReason::OverSizeCap;
        const qint64 used = std::max<qint64>(0, m_state.automaticBytesUsed) + m_plan.plannedBytes;
        if (used + option.sizeBytes > m_settings.budgetBytes)
            return AutoDownloadReason::OverBudget;
        if (m_state.freeSpaceBytes >= 0
            && m_state.freeSpaceBytes - m_plan.plannedBytes - option.sizeBytes
                < m_settings.minFreeSpaceBytes) {
            return AutoDownloadReason::LowFreeSpace;
        }
        return std::nullopt;
    }

    void accept(const DownloadOption &option, AutoDownloadPurpose purpose,
                AutoDownloadReason reason)
    {
        m_plan.toStart.append(option.key);
        m_plan.plannedBytes += option.sizeBytes;
        m_plan.decisions.append(
            AutoDownloadDecision{option.key, purpose, true, reason, option.sizeBytes});
    }

    void reject(const DownloadOption &option, AutoDownloadPurpose purpose,
                AutoDownloadReason reason)
    {
        m_plan.decisions.append(
            AutoDownloadDecision{option.key, purpose, false, reason, option.sizeBytes});
    }

    const AutoDownloadSettings &m_settings;
    const AutoDownloadState &m_state;
    QSet<QString> m_seen;
    AutoDownloadPlan m_plan;
};

} // namespace

QLatin1StringView autoDownloadReasonName(AutoDownloadReason reason)
{
    switch (reason) {
    case AutoDownloadReason::SeriesBookDue:
        return QLatin1StringView{"seriesBookDue"};
    case AutoDownloadReason::RecommendationDue:
        return QLatin1StringView{"recommendationDue"};
    case AutoDownloadReason::FeatureOff:
        return QLatin1StringView{"featureOff"};
    case AutoDownloadReason::NoBookInProgress:
        return QLatin1StringView{"noBookInProgress"};
    case AutoDownloadReason::NotYetDue:
        return QLatin1StringView{"notYetDue"};
    case AutoDownloadReason::BeyondCount:
        return QLatin1StringView{"beyondCount"};
    case AutoDownloadReason::AlreadyDownloaded:
        return QLatin1StringView{"alreadyDownloaded"};
    case AutoDownloadReason::AlreadyQueued:
        return QLatin1StringView{"alreadyQueued"};
    case AutoDownloadReason::Duplicate:
        return QLatin1StringView{"duplicate"};
    case AutoDownloadReason::Declined:
        return QLatin1StringView{"declined"};
    case AutoDownloadReason::NotDownloadable:
        return QLatin1StringView{"notDownloadable"};
    case AutoDownloadReason::UnknownSize:
        return QLatin1StringView{"unknownSize"};
    case AutoDownloadReason::OverSizeCap:
        return QLatin1StringView{"overSizeCap"};
    case AutoDownloadReason::OverBudget:
        return QLatin1StringView{"overBudget"};
    case AutoDownloadReason::LowFreeSpace:
        return QLatin1StringView{"lowFreeSpace"};
    case AutoDownloadReason::BlockedByEarlierBook:
        return QLatin1StringView{"blockedByEarlierBook"};
    case AutoDownloadReason::WaitingForUnmetered:
        return QLatin1StringView{"waitingForUnmetered"};
    case AutoDownloadReason::Offline:
        return QLatin1StringView{"offline"};
    }
    return {};
}

AutoDownloadPlan planAutoDownloads(const AutoDownloadSettings &settings,
                                   const AutoDownloadState &state)
{
    Planner planner(settings, state);
    planner.planSeries();
    planner.planRecommendations();
    return planner.finish();
}

} // namespace dogear::recommend
