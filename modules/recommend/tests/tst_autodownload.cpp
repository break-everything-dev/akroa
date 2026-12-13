// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/AutoDownloadPlanner.h>

#include <QTest>

using namespace dogear::recommend;

namespace {

constexpr qint64 Mb = BytesPerMegabyte;

DownloadOption option(const QString &key, qint64 sizeBytes = 300 * Mb)
{
    DownloadOption result;
    result.key = key;
    result.sizeBytes = sizeBytes;
    return result;
}

AutoDownloadSettings everythingOn()
{
    AutoDownloadSettings settings;
    settings.nextInSeries = true;
    settings.recommended = true;
    return settings;
}

/// Listening to Anne 2, 60% through, on Wi-Fi with plenty of space.
AutoDownloadState listening()
{
    AutoDownloadState state;
    state.currentKey = QStringLiteral("anne-2");
    state.currentFraction = 0.6;
    state.nextInSeries = {option(QStringLiteral("anne-3")), option(QStringLiteral("anne-4"))};
    state.recommended = {option(QStringLiteral("emma")), option(QStringLiteral("oz-1")),
                         option(QStringLiteral("holmes-1"))};
    state.network = NetworkKind::Unmetered;
    state.freeSpaceBytes = 20 * BytesPerGigabyte;
    return state;
}

AutoDownloadReason reasonFor(const AutoDownloadPlan &plan, const QString &key)
{
    for (const AutoDownloadDecision &decision : plan.decisions) {
        if (decision.key == key)
            return decision.reason;
    }
    return AutoDownloadReason::FeatureOff;
}

/// What the app does with a plan: queue every started key.
AutoDownloadState afterExecuting(AutoDownloadState state, const AutoDownloadPlan &plan)
{
    for (QList<DownloadOption> *list : {&state.nextInSeries, &state.recommended}) {
        for (DownloadOption &item : *list) {
            if (plan.toStart.contains(item.key)) {
                item.queued = true;
                state.automaticBytesUsed += item.sizeBytes;
                if (list == &state.recommended)
                    ++state.pendingRecommended;
            }
        }
    }
    return state;
}

} // namespace

class TestAutoDownload : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void everythingIsOffByDefault()
    {
        const AutoDownloadPlan plan = planAutoDownloads({}, listening());
        QVERIFY(plan.toStart.isEmpty());
        QCOMPARE(plan.decisions.size(), 5);
        for (const AutoDownloadDecision &decision : plan.decisions) {
            QVERIFY(!decision.start);
            QCOMPARE(decision.reason, AutoDownloadReason::FeatureOff);
        }
        const AutoDownloadSettings defaults;
        QVERIFY(defaults.unmeteredOnly);
        QCOMPARE(defaults.recommendedCount, 2);
        QCOMPARE(defaults.budgetBytes, BytesPerGigabyte);
    }

    void fetchesTheNextBookOncePastTheTrigger()
    {
        AutoDownloadSettings settings;
        settings.nextInSeries = true;
        AutoDownloadState state = listening();

        state.currentFraction = 0.4;
        QVERIFY(planAutoDownloads(settings, state).toStart.isEmpty());
        QCOMPARE(reasonFor(planAutoDownloads(settings, state), QStringLiteral("anne-3")),
                 AutoDownloadReason::NotYetDue);

        state.currentFraction = 0.5;
        const AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart, QStringList{QStringLiteral("anne-3")});
        QCOMPARE(plan.plannedBytes, 300 * Mb);
        QCOMPARE(plan.decisions.constFirst().reason, AutoDownloadReason::SeriesBookDue);
        QCOMPARE(plan.decisions.constFirst().purpose, AutoDownloadPurpose::NextInSeries);
        QCOMPARE(reasonFor(plan, QStringLiteral("anne-4")), AutoDownloadReason::BeyondCount);

        settings.seriesBooksAhead = 2;
        QCOMPARE(planAutoDownloads(settings, state).toStart,
                 (QStringList{QStringLiteral("anne-3"), QStringLiteral("anne-4")}));

        state.currentKey.clear();
        QCOMPARE(reasonFor(planAutoDownloads(settings, state), QStringLiteral("anne-3")),
                 AutoDownloadReason::NoBookInProgress);
    }

    void aBookAlreadyThereStillCountsAsAhead()
    {
        AutoDownloadSettings settings = everythingOn();
        settings.recommended = false;
        settings.seriesBooksAhead = 2;
        AutoDownloadState state = listening();
        state.nextInSeries.first().downloaded = true;
        state.nextInSeries.append(option(QStringLiteral("anne-5")));
        const AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart, QStringList{QStringLiteral("anne-4")});
        QCOMPARE(reasonFor(plan, QStringLiteral("anne-3")), AutoDownloadReason::AlreadyDownloaded);
        QCOMPARE(reasonFor(plan, QStringLiteral("anne-5")), AutoDownloadReason::BeyondCount);
    }

    void recommendationsAreFetchedUpToTheirCount()
    {
        AutoDownloadSettings settings;
        settings.recommended = true;
        AutoDownloadState state = listening();
        AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart, (QStringList{QStringLiteral("emma"), QStringLiteral("oz-1")}));
        QCOMPARE(reasonFor(plan, QStringLiteral("emma")), AutoDownloadReason::RecommendationDue);
        QCOMPARE(reasonFor(plan, QStringLiteral("holmes-1")), AutoDownloadReason::BeyondCount);

        state.pendingRecommended = 1;
        QCOMPARE(planAutoDownloads(settings, state).toStart, QStringList{QStringLiteral("emma")});
        state.pendingRecommended = 5;
        QVERIFY(planAutoDownloads(settings, state).toStart.isEmpty());
    }

    void neverUsesMeteredDataUnlessAllowed()
    {
        AutoDownloadState state = listening();
        for (const NetworkKind network : {NetworkKind::Metered, NetworkKind::Unknown}) {
            state.network = network;
            const AutoDownloadPlan plan = planAutoDownloads(everythingOn(), state);
            QVERIFY(plan.toStart.isEmpty());
            QVERIFY(plan.waitingForNetwork);
            QCOMPARE(plan.plannedBytes, 0);
            QCOMPARE(reasonFor(plan, QStringLiteral("anne-3")),
                     AutoDownloadReason::WaitingForUnmetered);
        }
        AutoDownloadSettings allowed = everythingOn();
        allowed.unmeteredOnly = false;
        state.network = NetworkKind::Metered;
        QCOMPARE(planAutoDownloads(allowed, state).toStart.size(), 3);

        state.network = NetworkKind::Offline;
        const AutoDownloadPlan offline = planAutoDownloads(allowed, state);
        QVERIFY(offline.toStart.isEmpty());
        QCOMPARE(reasonFor(offline, QStringLiteral("anne-3")), AutoDownloadReason::Offline);
    }

    void neverExceedsTheBudget()
    {
        AutoDownloadSettings settings = everythingOn();
        settings.budgetBytes = 1000 * Mb;
        AutoDownloadState state = listening();
        state.recommended = {option(QStringLiteral("big"), 500 * Mb),
                             option(QStringLiteral("small"), 200 * Mb)};

        // Exactly at the budget is allowed.
        AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart,
                 (QStringList{QStringLiteral("anne-3"), QStringLiteral("big"),
                              QStringLiteral("small")}));
        QCOMPARE(plan.plannedBytes, 1000 * Mb);

        // One byte over is not; a later, smaller recommendation may still fit.
        state.automaticBytesUsed = 200 * Mb + 1;
        plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart, (QStringList{QStringLiteral("anne-3"), QStringLiteral("small")}));
        QCOMPARE(reasonFor(plan, QStringLiteral("big")), AutoDownloadReason::OverBudget);
        QVERIFY(plan.plannedBytes + state.automaticBytesUsed <= settings.budgetBytes);
    }

    void aSeriesBookThatCannotBeFetchedBlocksTheOnesAfterIt()
    {
        AutoDownloadSettings settings = everythingOn();
        settings.recommended = false;
        settings.seriesBooksAhead = 3;
        settings.maxDownloadBytes = 400 * Mb;
        AutoDownloadState state = listening();
        state.nextInSeries = {option(QStringLiteral("anne-3"), 600 * Mb),
                              option(QStringLiteral("anne-4")), option(QStringLiteral("anne-5"))};
        const AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QVERIFY(plan.toStart.isEmpty());
        QCOMPARE(reasonFor(plan, QStringLiteral("anne-3")), AutoDownloadReason::OverSizeCap);
        QCOMPARE(reasonFor(plan, QStringLiteral("anne-4")),
                 AutoDownloadReason::BlockedByEarlierBook);
    }

    void keepsTheMinimumFreeSpace()
    {
        AutoDownloadState state = listening();
        state.freeSpaceBytes = 500 * Mb + 300 * Mb; // Exactly enough for one.
        const AutoDownloadPlan plan = planAutoDownloads(everythingOn(), state);
        QCOMPARE(plan.toStart, QStringList{QStringLiteral("anne-3")});
        QCOMPARE(reasonFor(plan, QStringLiteral("emma")), AutoDownloadReason::LowFreeSpace);
    }

    void skipsWhatCannotOrShouldNotBeFetched()
    {
        AutoDownloadState state = listening();
        state.recommended = {option(QStringLiteral("anne-3")),      // also next in series
                             option(QStringLiteral("anne-2")),      // being heard
                             option(QStringLiteral("removed")),     // listener removed it
                             option(QStringLiteral("unsized"), -1), // size unknown
                             option(QStringLiteral("queued")),      // already queued
                             option(QStringLiteral("streamonly"))}; // nothing to download
        state.recommended[4].queued = true;
        state.recommended[5].downloadable = false;
        state.declinedKeys = {QStringLiteral("removed")};
        AutoDownloadSettings settings = everythingOn();
        settings.recommendedCount = 10;

        const AutoDownloadPlan plan = planAutoDownloads(settings, state);
        QCOMPARE(plan.toStart, QStringList{QStringLiteral("anne-3")});
        QCOMPARE(plan.decisions.at(2).reason, AutoDownloadReason::Duplicate);
        QCOMPARE(plan.decisions.at(3).reason, AutoDownloadReason::Duplicate);
        QCOMPARE(reasonFor(plan, QStringLiteral("removed")), AutoDownloadReason::Declined);
        QCOMPARE(reasonFor(plan, QStringLiteral("unsized")), AutoDownloadReason::UnknownSize);
        QCOMPARE(reasonFor(plan, QStringLiteral("queued")), AutoDownloadReason::AlreadyQueued);
        QCOMPARE(reasonFor(plan, QStringLiteral("streamonly")),
                 AutoDownloadReason::NotDownloadable);
        for (const AutoDownloadDecision &decision : plan.decisions)
            QVERIFY(!autoDownloadReasonName(decision.reason).isEmpty());
    }

    void planningIsIdempotent()
    {
        const AutoDownloadState state = listening();
        const AutoDownloadPlan plan = planAutoDownloads(everythingOn(), state);
        QCOMPARE(plan.toStart.size(), 3);
        QCOMPARE(planAutoDownloads(everythingOn(), state), plan);

        // Once carried out, planning again starts nothing new.
        const AutoDownloadPlan again =
            planAutoDownloads(everythingOn(), afterExecuting(state, plan));
        QVERIFY(again.toStart.isEmpty());
        QCOMPARE(again.plannedBytes, 0);
    }

    void degenerateInputsPlanNothing()
    {
        QVERIFY(planAutoDownloads(everythingOn(), {}).toStart.isEmpty());
        AutoDownloadState state = listening();
        state.nextInSeries = {option(QString())};
        AutoDownloadSettings settings = everythingOn();
        settings.seriesBooksAhead = -1;
        settings.recommendedCount = -1;
        settings.budgetBytes = 0;
        QVERIFY(planAutoDownloads(settings, state).toStart.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestAutoDownload)
#include "tst_autodownload.moc"
