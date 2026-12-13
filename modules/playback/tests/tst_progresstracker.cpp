// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/PlaybackConfig.h>
#include <dogear/playback/ProgressTracker.h>
#include <dogear/playback/testing/TestDoubles.h>

#include <QSignalSpy>
#include <QTest>

using namespace dogear;
using namespace dogear::playback;
using namespace dogear::playback::testing;

namespace {

constexpr BookId Book1{1};
constexpr BookId Book2{2};

/// One 60 s track per minute of book: easy to reason about.
PositionSample at(qint64 positionMs)
{
    constexpr qint64 TrackMs = 60'000;
    const auto track = static_cast<int>(positionMs / TrackMs);
    return PositionSample{positionMs, track, positionMs % TrackMs,
                          QStringLiteral("fp%1").arg(track)};
}

} // namespace

class TestProgressTracker : public QObject
{
    Q_OBJECT

private:
    /// Plays from the current position for @p wallMs at @p speed, ticking
    /// every 250 ms like an engine does.
    void listen(qint64 wallMs, double speed = 1.0)
    {
        for (qint64 done = 0; done < wallMs; done += 250) {
            clock.advanceMs(250);
            const auto next = tracker->progress().positionMs + static_cast<qint64>(250 * speed);
            QVERIFY(tracker->playbackAdvanced(at(next)));
        }
    }

    ManualClock clock;
    std::unique_ptr<InMemoryProgressStore> store;
    std::unique_ptr<ProgressTracker> tracker;

private Q_SLOTS:
    void init()
    {
        store = std::make_unique<InMemoryProgressStore>();
        tracker = std::make_unique<ProgressTracker>(*store, clock);
    }

    void cleanup()
    {
        tracker.reset();
        store.reset();
    }

    void neverOpenedBookWritesNothingUntilSomethingHappens()
    {
        const auto loaded = tracker->begin(Book1);
        QVERIFY(loaded.ok());
        QVERIFY(!loaded.value().has_value());
        tracker->end();
        QCOMPARE(store->saveCount, 0);
        QVERIFY(store->events.isEmpty());
    }

    void savesAtTheCadenceWhilePlayingAndNotMoreOften()
    {
        PlaybackConfig config;
        config.saveIntervalMs = 4'000;
        tracker->setConfig(config);
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(3'750);
        QCOMPARE(store->saveCount, 0);
        listen(250);
        QCOMPARE(store->saveCount, 1);
        QCOMPARE(store->stored(Book1)->positionMs, 4'000);
        listen(12'000);
        QCOMPARE(store->saveCount, 4);
    }

    void savesImmediatelyOnStopJumpTrackChangeAndSpeed()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(1'000);
        tracker->playbackStopped(at(1'000));
        QCOMPARE(store->stored(Book1)->positionMs, 1'000);

        tracker->jumped(at(90'000), true);
        QCOMPARE(store->stored(Book1)->positionMs, 90'000);
        QCOMPARE(store->stored(Book1)->trackIndex, 1);
        QCOMPARE(store->stored(Book1)->trackPositionMs, 30'000);
        QCOMPARE(store->stored(Book1)->trackFingerprint, QStringLiteral("fp1"));

        tracker->speedChanged(1.5, true);
        QCOMPARE(store->stored(Book1)->speed, 1.5);

        tracker->trackChanged(at(120'000));
        QCOMPARE(store->stored(Book1)->trackIndex, 2);
    }

    void doesNotWriteWhenNothingChanged()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(1'000);
        tracker->playbackStopped(at(1'000));
        const int saves = store->saveCount;
        QVERIFY(tracker->flush().ok());
        tracker->playbackStopped(at(1'000));
        QCOMPARE(store->saveCount, saves);
    }

    void lateTickAfterAJumpDoesNotOverwriteTheNewPosition()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(10'000), 1.0);
        listen(1'000);
        tracker->jumped(at(200'000), true);
        clock.advanceMs(250);
        QVERIFY(!tracker->playbackAdvanced(at(11'250))); // from before the jump
        QCOMPARE(tracker->progress().positionMs, 200'000);
        QCOMPARE(store->stored(Book1)->positionMs, 200'000);
        clock.advanceMs(250);
        QVERIFY(tracker->playbackAdvanced(at(200'250)));
        QCOMPARE(tracker->progress().positionMs, 200'250);
    }

    void persistentDisagreementIsAcceptedSoTheTrackerCannotGetStuck()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(100'000), 1.0);
        bool accepted = false;
        for (int tick = 0; tick < 20 && !accepted; ++tick) {
            clock.advanceMs(250);
            accepted = tracker->playbackAdvanced(at(5'000 + tick * 250));
        }
        QVERIFY(accepted);
        QVERIFY(tracker->progress().positionMs < 100'000);
    }

    void furthestPositionNeverMovesBackwards()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(20'000);
        tracker->jumped(at(5'000), true);
        listen(2'000);
        tracker->playbackStopped(at(7'000));
        QCOMPARE(store->stored(Book1)->furthestPositionMs, 20'000);
        QCOMPARE(store->stored(Book1)->positionMs, 7'000);
    }

    void writesOnePlayedEventPerStretchAndOneSeekedPerBurst()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(8'000);
        tracker->playbackStopped(at(8'000));
        tracker->playbackStarted(at(8'000), 2.0);
        listen(2'000, 2.0);
        tracker->jumped(at(30'000), true);
        clock.advanceMs(500);
        tracker->jumped(at(60'000), true, true); // same burst
        tracker->playbackStopped(at(60'000));

        const auto played = store->eventsOfKind(ListeningEventKind::Played);
        QCOMPARE(played.size(), 2);
        QCOMPARE(played.at(0).fromMs, 0);
        QCOMPARE(played.at(0).toMs, 8'000);
        QCOMPARE(played.at(1).fromMs, 8'000);
        QCOMPARE(played.at(1).toMs, 12'000);
        QCOMPARE(played.at(1).speed, 2.0);
        const auto seeks = store->eventsOfKind(ListeningEventKind::Seeked);
        QCOMPARE(seeks.size(), 1);
        QCOMPARE(seeks.at(0).fromMs, 12'000);
        QCOMPARE(seeks.at(0).toMs, 60'000);
    }

    void aBookStartsOnlyAfterTenSecondsOfListening()
    {
        QVERIFY(tracker->begin(Book1).ok());
        const QDateTime begun = clock.nowUtc();
        tracker->playbackStarted(at(0), 1.0);
        listen(5'000);
        tracker->playbackStopped(at(5'000));
        QCOMPARE(store->stored(Book1)->status, ReadingStatus::NotStarted);
        QVERIFY(!store->stored(Book1)->lastPlayedAt.isValid());

        tracker->playbackStarted(at(5'000), 1.0);
        listen(6'000);
        tracker->playbackStopped(at(11'000));
        const Progress saved = *store->stored(Book1);
        QCOMPARE(saved.status, ReadingStatus::InProgress);
        QCOMPARE(saved.startedAt, begun);
        QCOMPARE(saved.lastPlayedAt, clock.nowUtc());
    }

    void aFailedSaveIsReportedKeptAndRetried()
    {
        PlaybackConfig config;
        config.saveRetryIntervalMs = 1'000;
        tracker->setConfig(config);
        QVERIFY(tracker->begin(Book1).ok());
        QSignalSpy failures(tracker.get(), &ProgressTracker::saveFailed);
        tracker->playbackStarted(at(0), 1.0);
        listen(3'000);
        store->failSaves = true;
        tracker->playbackStopped(at(3'000));
        QCOMPARE(failures.size(), 1);
        QVERIFY(tracker->hasUnsavedChanges());
        QCOMPARE(tracker->progress().positionMs, 3'000);

        store->failSaves = false;
        tracker->retryIfDue(); // too early
        QVERIFY(!store->stored(Book1).has_value());
        clock.advanceMs(1'000);
        tracker->retryIfDue();
        QCOMPARE(*store->stored(Book1), tracker->progress());
        QVERIFY(!tracker->hasUnsavedChanges());
    }

    void switchingBooksKeepsTheOutgoingStateEvenWhenTheStoreIsDown()
    {
        QVERIFY(tracker->begin(Book1).ok());
        tracker->playbackStarted(at(0), 1.0);
        listen(2'000);
        store->failSaves = true;
        QVERIFY(tracker->begin(Book2).ok());
        store->failSaves = false;
        QVERIFY(tracker->flush().ok());
        QCOMPARE(store->stored(Book1)->positionMs, 2'000);
    }

    void finishingCountsOnceAndUnfinishingRestores()
    {
        Progress before;
        before.bookId = Book1;
        before.positionMs = 50'000;
        before.status = ReadingStatus::InProgress;
        before.timesFinished = 2;
        store->put(before);
        QVERIFY(tracker->begin(Book1).ok());

        QVERIFY(tracker->markFinished(true));
        QVERIFY(!tracker->markFinished(true));
        QCOMPARE(store->stored(Book1)->timesFinished, 3);
        QCOMPARE(store->stored(Book1)->status, ReadingStatus::Finished);
        QCOMPARE(store->eventsOfKind(ListeningEventKind::Finished).size(), 1);

        tracker->markUnfinished();
        QCOMPARE(store->stored(Book1)->timesFinished, 2);
        QCOMPARE(store->stored(Book1)->status, ReadingStatus::InProgress);
        QCOMPARE(store->stored(Book1)->positionMs, 50'000);
    }

    void smartRewindTableAndFinishedThreshold()
    {
        const PlaybackConfig config;
        QCOMPARE(config.rewindForPauseMs(4'000), 0);
        QCOMPARE(config.rewindForPauseMs(30'000), 3'000);
        QCOMPARE(config.rewindForPauseMs(5 * 60'000), 10'000);
        QCOMPARE(config.rewindForPauseMs(30 * 60'000), 20'000);
        QCOMPARE(config.rewindForPauseMs(2 * 3'600'000), 30'000);
        QCOMPARE(config.rewindForPauseMs(3 * 86'400'000LL), 60'000);
        PlaybackConfig off = config;
        off.rewindMode = RewindMode::Off;
        QCOMPARE(off.rewindForPauseMs(86'400'000), 0);

        QCOMPARE(config.finishedThresholdForMs(40 * 3'600'000LL), 60'000);
        QCOMPARE(config.finishedThresholdForMs(5 * 60'000), 30'000); // 10 % cap
        QCOMPARE(config.seekEndGuardForMs(8'000), 2'000);
    }
};

QTEST_GUILESS_MAIN(TestProgressTracker)
#include "tst_progresstracker.moc"
