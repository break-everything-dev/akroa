// SPDX-License-Identifier: MIT
// Deterministic tests of PlayerController with a scripted engine, a manual
// clock and an in-memory store: no audio, no sleeping.
#include <akroa/playback/PlayerController.h>
#include <akroa/playback/testing/FakeAudioEngine.h>
#include <akroa/playback/testing/TestDoubles.h>

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

using namespace akroa;
using namespace akroa::playback;
using namespace akroa::playback::testing;

namespace {

constexpr qint64 TrackMs = 60'000;
constexpr qint64 BookMs = 3 * TrackMs;
constexpr BookId TheBook{7};

Book folderBook()
{
    Book book;
    book.id = TheBook;
    book.title = QStringLiteral("Pride and Prejudice");
    book.contributors = {
        Contributor{PersonId{1}, QStringLiteral("Jane Austen"), ContributorRole::Author}};
    book.sourceKind = BookSourceKind::Folder;
    book.rootUrl = QUrl(QStringLiteral("file:///books/pp/"));
    return book;
}

Track track(int index, qint64 durationMs = TrackMs, const QString &fingerprint = {})
{
    Track track;
    track.id = TrackId{100 + index};
    track.bookId = TheBook;
    track.index = index;
    track.relativePath = QStringLiteral("t%1.mp3").arg(index);
    track.title = QStringLiteral("Chapter %1").arg(index + 1);
    track.durationMs = durationMs;
    track.fingerprint = fingerprint.isEmpty() ? QStringLiteral("fp%1").arg(index) : fingerprint;
    return track;
}

QList<Track> threeTracks()
{
    return {track(0), track(1), track(2)};
}

Progress storedAt(qint64 positionMs, int trackIndex, qint64 offsetMs, const QString &fingerprint)
{
    Progress progress;
    progress.bookId = TheBook;
    progress.positionMs = positionMs;
    progress.trackIndex = trackIndex;
    progress.trackPositionMs = offsetMs;
    progress.trackFingerprint = fingerprint;
    progress.status = ReadingStatus::InProgress;
    return progress;
}

bool isMonotonic(const QSignalSpy &spy)
{
    qint64 last = -1;
    for (const QList<QVariant> &arguments : spy) {
        const qint64 position = arguments.at(0).toLongLong();
        if (position < last)
            return false;
        last = position;
    }
    return true;
}

} // namespace

class TestPlayerController : public QObject
{
    Q_OBJECT

private:
    void make(const PlaybackConfig &config = {})
    {
        player.reset();
        tracker.reset();
        engine.reset();
        store = std::make_unique<InMemoryProgressStore>();
        engine = std::make_unique<FakeAudioEngine>();
        engine->setDefaultStreamDuration(TrackMs);
        engine->setTickHook([this](qint64 wallMs) { clock.advanceMs(wallMs); });
        tracker = std::make_unique<ProgressTracker>(*store, clock);
        player = std::make_unique<PlayerController>(*engine, *tracker, clock);
        player->setConfig(config);
        book = folderBook();
    }

    void open(const QList<Track> &tracks = threeTracks(), const QList<Chapter> &chapters = {})
    {
        QVERIFY(player->load(book, tracks, chapters).ok());
    }

    [[nodiscard]] bool journalHas(const QString &line) const
    {
        return engine->journal().contains(line);
    }

    [[nodiscard]] Progress stored() const { return store->stored(TheBook).value_or(Progress{}); }

    ManualClock clock;
    Book book;
    std::unique_ptr<InMemoryProgressStore> store;
    std::unique_ptr<FakeAudioEngine> engine;
    std::unique_ptr<ProgressTracker> tracker;
    std::unique_ptr<PlayerController> player;

private Q_SLOTS:
    void init() { make(); }

    void nowPlayingSaysWhetherTheBookIsStreamed()
    {
        open();
        QVERIFY(!player->nowPlaying().streaming);
        book.sourceKind = BookSourceKind::Stream;
        book.rootUrl = QUrl(QStringLiteral("catalog://librivox/1"));
        open();
        QVERIFY(player->nowPlaying().streaming);
    }

    // --- streams ---------------------------------------------------------------

    static QList<Track> streamedTracks(qint64 durationMs = TrackMs)
    {
        QList<Track> tracks{track(0, durationMs), track(1, durationMs), track(2, durationMs)};
        for (Track &t : tracks)
            t.url = QUrl(QStringLiteral("https://archive.org/download/a/") + t.relativePath);
        return tracks;
    }

    void streamThis()
    {
        book.sourceKind = BookSourceKind::Stream;
        book.rootUrl = QUrl(QStringLiteral("catalog://librivox/1"));
    }

    void aStreamIsNotRequestedBeforePlay()
    {
        streamThis();
        store->put(storedAt(TrackMs + 20'000, 1, 20'000, QStringLiteral("fp1")));
        open(streamedTracks());
        QCOMPARE(player->positionMs(), TrackMs + 20'000);
        QCOMPARE(player->trackIndex(), 1);
        QVERIFY(!player->isLoading());
        player->seek(10'000); // moving around while paused is not listening either
        player->nextChapter();
        player->undoSeek();
        QCOMPARE(engine->loadCount(), 0);

        const qint64 from = player->positionMs();
        player->play();
        QCOMPARE(engine->loadCount(), 1);
        QVERIFY(engine->locator().isRemote());
        engine->finishLoading();
        engine->advance(5'000);
        QVERIFY(player->isPlaying());
        QCOMPARE(player->positionMs(), from + 5'000);
    }

    void aStreamOfUnknownLengthKeepsItsPlaceUntilPlay()
    {
        PlaybackConfig config;
        config.rewindMode = RewindMode::Off;
        make(config);
        streamThis();
        store->put(storedAt(0, 1, 20'000, QStringLiteral("fp1")));
        open(streamedTracks(0));
        QCOMPARE(engine->loadCount(), 0);
        player->play();
        QCOMPARE(engine->loadCount(), 1);
        QVERIFY2(journalHas(QStringLiteral("load t1.mp3 @20000 play")),
                 qPrintable(engine->journal().join(QLatin1Char('|'))));
    }

    void localFilesAreStillOpenedAtOnce()
    {
        open();
        QCOMPARE(engine->loadCount(), 1);
    }

    void cleanup()
    {
        player.reset();
        tracker.reset();
        engine.reset();
        store.reset();
    }

    // --- resume ---------------------------------------------------------------

    void aNeverOpenedBookStartsAtZeroPaused()
    {
        open();
        QCOMPARE(player->positionMs(), 0);
        QCOMPARE(player->durationMs(), BookMs);
        QCOMPARE(player->chapterCount(), 3);
        QVERIFY(!player->isPlaying());
        QVERIFY(journalHas(QStringLiteral("load t0.mp3 @0")));
        QCOMPARE(store->saveCount, 0);
    }

    void resumesInTheRightFileAtTheRightOffset()
    {
        store->put(storedAt(75'000, 1, 15'000, QStringLiteral("fp1")));
        open();
        QCOMPARE(player->positionMs(), 75'000);
        QCOMPARE(player->trackIndex(), 1);
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @15000")));
    }

    void resumesExactlyOnATrackBoundary()
    {
        // Saved as "the end of track 0": resumes at the start of track 1.
        store->put(storedAt(60'000, 0, 60'000, QStringLiteral("fp0")));
        open();
        QCOMPARE(player->positionMs(), 60'000);
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @0")));
    }

    void resumesInTheSameAudioAfterFilesWereInsertedAndReordered()
    {
        store->put(storedAt(75'000, 1, 15'000, QStringLiteral("fp1")));
        open({track(0, TrackMs, QStringLiteral("new")), track(1, TrackMs, QStringLiteral("fp0")),
              track(2, TrackMs, QStringLiteral("fp2")), track(3, TrackMs, QStringLiteral("fp1"))});
        QCOMPARE(player->positionMs(), 3 * TrackMs + 15'000);
        QVERIFY(journalHas(QStringLiteral("load t3.mp3 @15000")));
    }

    void resumesAtTheOffsetInATrackOfUnknownDuration()
    {
        // The listener was 700 ms into the second file, whose length was
        // never learned: it must not restart that file from its beginning.
        store->put(storedAt(TrackMs + 700, 1, 700, QStringLiteral("fp1")));
        open({track(0), track(1, 0), track(2, 0)});
        QCOMPARE(player->trackIndex(), 1);
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @700")));
    }

    void seeksGoExactlyWhereAskedButSkipsStopAtTheEndGuard()
    {
        // QA-10: on the 9.2 s fixture book a scrubber seek past 6.9 s "landed
        // at 6896" because the end guard applied to seeks. It now applies to
        // skips only (guard: 5 s, capped at a quarter of the book).
        engine->setDefaultStreamDuration(0); // keep the fixture's decoder durations
        open({track(0, 2063), track(1, 3056), track(2, 4075)});
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        player->seek(7500);
        QCOMPARE(player->positionMs(), 7500);
        player->seek(9194);
        QCOMPARE(player->positionMs(), 9194);
        QCOMPARE(finished.count(), 0); // a seek alone never finishes the book

        player->seek(5000);
        player->skipBy(30'000);
        QCOMPARE(player->positionMs(), 9194 - 9194 / 4);
    }

    void fallsBackToTheGlobalPositionWhenTheLayoutShrank()
    {
        store->put(storedAt(150'000, 7, 30'000, QStringLiteral("gone")));
        open();
        QCOMPARE(player->positionMs(), 150'000);
        QVERIFY(journalHas(QStringLiteral("load t2.mp3 @30000")));
    }

    void aFinishedBookReopensAtTheStartWithAnUndo()
    {
        Progress finished = storedAt(BookMs, 2, TrackMs, QStringLiteral("fp2"));
        finished.status = ReadingStatus::Finished;
        finished.timesFinished = 1;
        store->put(finished);
        open();
        QCOMPARE(player->positionMs(), 0);
        QVERIFY(player->canUndoSeek());
        QCOMPARE(player->undoSeekTargetMs(), BookMs);

        player->play();
        engine->advance(12'000);
        player->pause();
        QCOMPARE(stored().status, ReadingStatus::InProgress);
        QCOMPARE(stored().timesFinished, 1);
        QCOMPARE(store->eventsOfKind(ListeningEventKind::Restarted).size(), 1);
    }

    void aStoreThatCannotBeReadLoadsNothing()
    {
        store->failLoads = true;
        QVERIFY(!player->load(book, threeTracks()).ok());
        QVERIFY(!player->hasBook());
        QCOMPARE(engine->loadCount(), 0);
    }

    // --- tracks and the end of the book ---------------------------------------------

    void playsAcrossTrackBoundariesAndFinishesExactlyOnce()
    {
        open();
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        QSignalSpy positions(player.get(), &PlayerController::positionChanged);
        player->play();
        engine->advance(BookMs + 20'000);

        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.at(0).at(0).value<BookId>(), TheBook);
        QVERIFY(isMonotonic(positions));
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @0 play")));
        QVERIFY(journalHas(QStringLiteral("load t2.mp3 @0 play")));
        QCOMPARE(player->positionMs(), BookMs);
        QVERIFY(!player->isPlaying());
        QCOMPARE(stored().status, ReadingStatus::Finished);
        QCOMPARE(stored().timesFinished, 1);
        QVERIFY(stored().finishedAt.isValid());
        QCOMPARE(stored().furthestPositionMs, BookMs);
        QCOMPARE(store->eventsOfKind(ListeningEventKind::Finished).size(), 1);

        engine->advance(10'000);
        QCOMPARE(finished.size(), 1);

        // Play at the end starts a re-listen with an undo back to the end.
        player->play();
        QCOMPARE(player->positionMs(), 0);
        QVERIFY(player->isPlaying());
        QCOMPARE(player->undoSeekTargetMs(), BookMs);
    }

    void learnsRealTrackDurationsWithoutMovingBackwards()
    {
        engine->setStreamDuration(locatorFor(book, track(0)), 57'000);
        engine->setStreamDuration(locatorFor(book, track(1)), 63'000);
        open();
        QSignalSpy learned(player.get(), &PlayerController::trackDurationLearned);
        QSignalSpy positions(player.get(), &PlayerController::positionChanged);
        player->play();
        engine->advance(70'000);

        QCOMPARE(learned.size(), 1); // track 1 is reported when it loads
        QCOMPARE(learned.at(0).at(1).toInt(), 1);
        QCOMPARE(learned.at(0).at(2).toLongLong(), 63'000);
        QCOMPARE(player->durationMs(), 57'000 + 63'000 + TrackMs);
        QCOMPARE(player->positionMs(), 70'000);
        QCOMPARE(player->trackIndex(), 1);
        QVERIFY(isMonotonic(positions));
        QCOMPARE(player->chapters().at(1).startMs, 57'000);
    }

    void aSeekAloneNeverFinishesABook()
    {
        open();
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        player->play();
        engine->advance(1'000);
        player->seek(170'000); // 10 s left; threshold for 3 min is 18 s
        player->pause();
        QCOMPARE(finished.size(), 0);
        player->undoSeek();
        QCOMPARE(player->positionMs(), 1'000);
        QVERIFY(stored().status != ReadingStatus::Finished);

        // Seeking into the last seconds and letting it run out is not
        // listening to the end either.
        player->seek(BookMs - 4'000); // a seek lands exactly, even near the end
        QCOMPARE(player->positionMs(), BookMs - 4'000);
        player->play();
        engine->advance(6'000);
        QCOMPARE(player->positionMs(), BookMs);
        QCOMPARE(finished.size(), 0);
        QVERIFY(stored().status != ReadingStatus::Finished);
    }

    void stoppingInTheEndCreditsCountsAsFinished()
    {
        open();
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        player->play();
        engine->advance(1'000);
        player->seek(165'000);
        engine->advance(11'000); // 176 s: 4 s left, 11 s heard since the jump
        player->pause();
        QCOMPARE(finished.size(), 1);
        QCOMPARE(stored().status, ReadingStatus::Finished);
        QCOMPARE(stored().positionMs, 176'000);

        player->play(); // plays the credits to the end: still counted once
        engine->advance(10'000);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(stored().timesFinished, 1);
    }

    // --- smart rewind ---------------------------------------------------------------

    void smartRewindScalesWithThePause()
    {
        open();
        player->play();
        engine->advance(30'000);
        player->pause();
        clock.advanceMs(30 * 60'000);
        player->play();
        QCOMPARE(player->positionMs(), 10'000); // 30 min -> 20 s
        player->pause();
        clock.advanceMs(4'000);
        player->play();
        QCOMPARE(player->positionMs(), 10'000); // 4 s -> nothing
    }

    void smartRewindCrossesFileBoundaries()
    {
        open();
        player->play();
        engine->advance(62'000);
        player->pause();
        clock.advanceMs(2 * 3'600'000);
        player->play();
        QCOMPARE(player->positionMs(), 32'000);
        QVERIFY(journalHas(QStringLiteral("load t0.mp3 @32000 play")));
    }

    void smartRewindCanStayInTheChapter()
    {
        PlaybackConfig config;
        config.rewindStaysInChapter = true;
        make(config);
        open();
        player->play();
        engine->advance(65'000);
        player->pause();
        clock.advanceMs(30 * 60'000);
        player->play();
        QCOMPARE(player->positionMs(), 60'000);
    }

    void repeatedResumesNeverWalkBackPastThePreviousResume()
    {
        open();
        player->play();
        engine->advance(100'000);
        for (int round = 0; round < 3; ++round) {
            player->pause();
            clock.advanceMs(15 * 60'000);
            player->play();
            QVERIFY(player->positionMs() >= 80'000);
            engine->advance(3'000);
        }
    }

    void noRewindAfterSeekingWhilePaused()
    {
        open();
        player->play();
        engine->advance(30'000);
        player->pause();
        clock.advanceMs(30 * 60'000);
        player->seek(50'000);
        player->play();
        QCOMPARE(player->positionMs(), 50'000);
    }

    // --- seeking and chapters --------------------------------------------------------

    void seeksAcrossTracksAndSkipsClampAtBothEnds()
    {
        open();
        player->play();
        engine->advance(5'000);
        player->seek(130'000);
        QCOMPARE(player->positionMs(), 130'000);
        QVERIFY(journalHas(QStringLiteral("load t2.mp3 @10000 play")));
        player->skipBack();
        QCOMPARE(player->positionMs(), 115'000);
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @55000 play")));

        player->seek(2'000);
        player->skipBack();
        QCOMPARE(player->positionMs(), 0);
        player->seek(500'000); // beyond the end: clamped to it, no guard for seeks
        QCOMPARE(player->positionMs(), BookMs);
        player->seek(BookMs - 10'000);
        player->skipForward(); // skips stop at the end guard...
        QCOMPARE(player->positionMs(), BookMs - 5'000);
        engine->advance(1'000);
        player->skipForward(); // ...and never move backwards to reach it
        QCOMPARE(player->positionMs(), BookMs - 4'000);
    }

    void previousChapterRestartsOrGoesBack()
    {
        open();
        player->play();
        engine->advance(70'000);
        player->previousChapter();
        QCOMPARE(player->positionMs(), 60'000); // restart the current chapter
        player->previousChapter();
        QCOMPARE(player->positionMs(), 0); // just started: the one before
        player->nextChapter();
        QCOMPARE(player->positionMs(), 60'000);
        player->goToChapter(2);
        QCOMPARE(player->positionMs(), 120'000);
        player->nextChapter();
        QCOMPARE(player->positionMs(), 120'000);
        QCOMPARE(player->chapterIndex(), 2);
    }

    void navigatesChaptersInsideOneFile()
    {
        book.sourceKind = BookSourceKind::SingleFile;
        book.rootUrl = QUrl(QStringLiteral("file:///books/time.m4b"));
        const Track only = track(0, 600'000);
        engine->setStreamDuration(locatorFor(book, only), 600'000);
        const QList<Chapter> chapters{
            {0, QStringLiteral("Introduction"), 0, 200'000, ChapterSource::Embedded},
            {1, QStringLiteral("The Machine"), 200'000, 450'000, ChapterSource::Embedded},
            {2, QStringLiteral("The Return"), 450'000, 600'000, ChapterSource::Embedded}};
        open({only}, chapters);
        QSignalSpy nowPlaying(player.get(), &PlayerController::nowPlayingChanged);
        player->play();
        engine->advance(1'000);
        engine->clearJournal();

        player->nextChapter();
        QCOMPARE(player->positionMs(), 200'000);
        QCOMPARE(player->chapterIndex(), 1);
        QCOMPARE(engine->journal(), QStringList{QStringLiteral("seek 200000")});
        QCOMPARE(nowPlaying.last().at(0).value<NowPlaying>().subtitle,
                 QStringLiteral("The Machine"));
        player->goToChapter(2);
        player->previousChapter();
        QCOMPARE(player->positionMs(), 200'000);
        QCOMPARE(engine->loadCount(), 1);
        QCOMPARE(player->chapterPositionMs(), 0);
        QCOMPARE(player->chapterDurationMs(), 250'000);
    }

    // --- undo -----------------------------------------------------------------------

    void undoReturnsToWhereTheListenerWas()
    {
        open();
        player->play();
        engine->advance(30'000);
        player->seek(150'000);
        QVERIFY(player->canUndoSeek());
        QCOMPARE(player->undoSeekTargetMs(), 30'000);
        player->undoSeek();
        QCOMPARE(player->positionMs(), 30'000);
        QVERIFY(!player->canUndoSeek());
        QCOMPARE(store->eventsOfKind(ListeningEventKind::Seeked).size(), 1);
        QCOMPARE(player->seekHistory().size(), 1);
    }

    void aBurstOfSkipsIsOneUndo()
    {
        open();
        player->play();
        engine->advance(100'000);
        for (int press = 0; press < 3; ++press) {
            player->skipBack();
            clock.advanceMs(500);
        }
        QCOMPARE(player->positionMs(), 55'000);
        QCOMPARE(player->undoSeekTargetMs(), 100'000);
        QCOMPARE(player->seekHistory().size(), 1);
        player->skipBy(-2'000); // too small to offer, too late to join the burst
        QCOMPARE(player->undoSeekTargetMs(), 100'000);
    }

    void theUndoOfferLapses()
    {
        open();
        player->play();
        engine->advance(10'000);
        player->seek(100'000);
        engine->advance(31'000); // heard 31 s at the new place
        QVERIFY(!player->canUndoSeek());

        player->pause();
        player->seek(20'000);
        QVERIFY(player->canUndoSeek());
        clock.advanceMs(61'000);
        player->heartbeat();
        QVERIFY(!player->canUndoSeek());
    }

    // --- speed ----------------------------------------------------------------------

    void speedIsPerBookWithADefault()
    {
        PlaybackConfig config;
        config.defaultSpeed = 1.25;
        make(config);
        open();
        QCOMPARE(player->speed(), 1.25);
        QCOMPARE(engine->rate(), 1.25);
        player->setSpeed(1.73);
        QCOMPARE(player->speed(), 1.75);
        QCOMPARE(stored().speed, 1.75);
        player->setSpeed(9.0);
        QCOMPARE(player->speed(), 4.0);
        QCOMPARE(player->remainingWallMs(), BookMs / 4);

        player->setSpeed(1.5);
        player->unload();
        open();
        QCOMPARE(player->speed(), 1.5);

        config.perBookSpeed = false;
        player->setConfig(config);
        QCOMPARE(player->speed(), 1.25);
        QCOMPARE(player->pitchHandling(), PitchHandling::Preserved);
    }

    // --- sleep timer -------------------------------------------------------------------

    void sleepTimerFadesPausesBookmarksAndRestoresVolume()
    {
        open();
        QSignalSpy fired(player.get(), &PlayerController::sleepTimerFired);
        player->play();
        engine->advance(10'000);
        player->startSleepTimer(60'000);
        engine->advance(45'000);
        QVERIFY(qAbs(engine->volume() - 0.5) < 0.01);
        QCOMPARE(player->volume(), 1.0);
        QCOMPARE(player->sleepRemainingMs(), 15'000);
        engine->advance(15'000);

        QCOMPARE(fired.size(), 1);
        QVERIFY(!player->isPlaying());
        QCOMPARE(engine->volume(), 1.0);
        QCOMPARE(player->sleepMode(), SleepMode::Off);
        const auto marks = fired.at(0).at(0).value<QList<Bookmark>>();
        QCOMPARE(marks.size(), 2);
        QCOMPARE(marks.at(0).kind, BookmarkKind::SleepTimer);
        QCOMPARE(marks.at(0).positionMs, 70'000);
        QCOMPARE(marks.at(1).positionMs, 10'000);
        QCOMPARE(stored().positionMs, 70'000);
    }

    void sleepTimerCountsOnlyPlayingTime()
    {
        open();
        QSignalSpy fired(player.get(), &PlayerController::sleepTimerFired);
        player->play();
        player->startSleepTimer(60'000);
        engine->advance(20'000);
        player->pause();
        clock.advanceMs(10 * 60'000);
        player->heartbeat();
        player->play();
        engine->advance(39'000);
        QCOMPARE(fired.size(), 0);
        engine->advance(1'000);
        QCOMPARE(fired.size(), 1);
    }

    void playSoonAfterTheTimerRestartsItFromTheFade()
    {
        open();
        player->play();
        engine->advance(10'000);
        player->startSleepTimer(60'000);
        engine->advance(60'000);
        QVERIFY(!player->isPlaying());
        clock.advanceMs(30'000);
        player->play();
        QCOMPARE(player->positionMs(), 40'000); // where the 30 s fade began
        QCOMPARE(player->sleepMode(), SleepMode::Duration);
        QCOMPARE(player->sleepRemainingMs(), 60'000);
    }

    void sleepAtEndOfChapterStopsOnTheBoundary()
    {
        open();
        QSignalSpy fired(player.get(), &PlayerController::sleepTimerFired);
        player->play();
        engine->advance(50'000);
        player->sleepAtEndOfChapter();
        QCOMPARE(player->sleepRemainingMs(), 10'000);
        engine->advance(20'000);
        QCOMPARE(fired.size(), 1);
        QVERIFY(!player->isPlaying());
        QCOMPARE(player->positionMs(), 60'000);
        QCOMPARE(player->chapterIndex(), 1);
        QVERIFY(journalHas(QStringLiteral("load t1.mp3 @0")));
    }

    void extendingOrCancellingRestoresTheVolume()
    {
        open();
        player->play();
        player->startSleepTimer(40'000);
        engine->advance(30'000);
        QVERIFY(engine->volume() < 0.5);
        player->extendSleepTimer(60'000);
        QCOMPARE(engine->volume(), 1.0);
        QCOMPARE(player->sleepRemainingMs(), 70'000);
        engine->advance(55'000);
        QVERIFY(engine->volume() < 1.0);
        player->cancelSleepTimer();
        QCOMPARE(engine->volume(), 1.0);
        QCOMPARE(player->sleepMode(), SleepMode::Off);
        QVERIFY(player->isPlaying());
    }

    // --- interruptions --------------------------------------------------------------------

    void aCallPausesAndResumesWithRewind()
    {
        open();
        player->play();
        engine->advance(20'000);
        player->beginInterruption(false);
        QVERIFY(!player->isPlaying());
        clock.advanceMs(3 * 60'000);
        player->endInterruption(true);
        QVERIFY(player->isPlaying());
        QCOMPARE(player->positionMs(), 10'000);
    }

    void interruptionsNeverResumeWhatTheListenerPaused()
    {
        open();
        player->play();
        engine->advance(5'000);
        player->pause();
        player->beginInterruption(false);
        player->endInterruption(true);
        QVERIFY(!player->isPlaying());

        player->play();
        player->beginInterruption(false);
        player->pause(); // the listener pauses during the call
        player->endInterruption(true);
        QVERIFY(!player->isPlaying());

        player->play();
        player->beginInterruption(false);
        clock.advanceMs(31 * 60'000); // too long ago to pick up again
        player->endInterruption(true);
        QVERIFY(!player->isPlaying());

        player->play();
        player->audioBecomingNoisy();
        player->endInterruption(true);
        QVERIFY(!player->isPlaying());
    }

    void duckingPausesByDefaultAndCanLowerTheVolume()
    {
        open();
        player->play();
        engine->advance(20'000);
        player->beginInterruption(true);
        QVERIFY(!player->isPlaying());
        clock.advanceMs(4'000);
        player->endInterruption(true);
        QVERIFY(player->isPlaying());
        QCOMPARE(player->positionMs(), 17'000); // at least 3 s back

        PlaybackConfig config;
        config.duckPolicy = DuckPolicy::LowerVolume;
        player->setConfig(config);
        player->beginInterruption(true);
        QVERIFY(player->isPlaying());
        QCOMPARE(engine->volume(), 0.25);
        player->endInterruption(true);
        QCOMPARE(engine->volume(), 1.0);
    }

    // --- failures and saving ------------------------------------------------------------------

    void anUnplayableTrackStopsThereAndCanBeSkipped()
    {
        engine->setLoadError(locatorFor(book, track(1)),
                             makeError(ErrorCode::Corrupt, QStringLiteral("bad frames")));
        open();
        QSignalSpy errors(player.get(), &PlayerController::errorOccurred);
        player->play();
        engine->advance(70'000);
        QCOMPARE(errors.size(), 1);
        QVERIFY(player->hasError());
        QVERIFY(!player->isPlaying());
        QCOMPARE(player->positionMs(), 60'000);
        QCOMPARE(stored().positionMs, 60'000);
        const int loads = engine->loadCount();
        engine->advance(10'000); // no retry storm
        QCOMPARE(engine->loadCount(), loads);
        QVERIFY(player->canSkipFailedTrack());

        player->skipFailedTrack();
        QVERIFY(!player->hasError());
        QVERIFY(player->isPlaying());
        QCOMPARE(player->positionMs(), 120'000);
        QCOMPARE(player->trackIndex(), 2);
    }

    void playAfterAnErrorRetriesTheSamePlace()
    {
        engine->setLoadError(locatorFor(book, track(0)),
                             makeError(ErrorCode::Io, QStringLiteral("storage offline")));
        store->put(storedAt(30'000, 0, 30'000, QStringLiteral("fp0")));
        open();
        QVERIFY(player->hasError());
        QCOMPARE(player->positionMs(), 30'000);
        engine->clearLoadErrors();
        player->play();
        QVERIFY(!player->hasError());
        QVERIFY(player->isPlaying());
        QVERIFY(journalHas(QStringLiteral("load t0.mp3 @30000 play")));
        QCOMPARE(stored().positionMs, 30'000);
    }

    void savesOnCadenceAndIgnoresLateTicksAfterASeek()
    {
        open();
        player->play();
        engine->advance(4'000);
        QCOMPARE(stored().positionMs, 4'000);
        player->seek(30'000); // same track: an engine seek
        engine->emitStalePosition(4'250);
        QCOMPARE(player->positionMs(), 30'000);
        QCOMPARE(stored().positionMs, 30'000);
        player->seek(100'000); // other track: a reload
        engine->emitStalePosition(30'250);
        QCOMPARE(player->positionMs(), 100'000);
        engine->advance(1'000);
        QCOMPARE(player->positionMs(), 101'000);
        QVERIFY(player->flush().ok());
        QCOMPARE(stored().positionMs, 101'000);
    }

    void publishesSnapshotsOnChangesNotOnTicks()
    {
        open();
        QSignalSpy snapshots(player.get(), &PlayerController::snapshotChanged);
        QSignalSpy nowPlaying(player.get(), &PlayerController::nowPlayingChanged);
        player->play();
        QVERIFY(!snapshots.isEmpty());
        QVERIFY(snapshots.last().at(0).value<PlaybackSnapshot>().playing);
        const qsizetype afterPlay = snapshots.size();
        engine->advance(10'000);
        QCOMPARE(snapshots.size(), afterPlay);
        engine->advance(55'000);
        QCOMPARE(nowPlaying.size(), 1);
        QCOMPARE(nowPlaying.last().at(0).value<NowPlaying>().subtitle, QStringLiteral("Chapter 2"));
        QCOMPARE(nowPlaying.last().at(0).value<NowPlaying>().author, QStringLiteral("Jane Austen"));
    }

    // --- property -------------------------------------------------------------------------------

    void randomCommandsKeepTheInvariants()
    {
        open();
        QRandomGenerator random(20'261'213);
        qint64 furthest = 0;
        constexpr int Steps = 600;
        for (int step = 0; step < Steps; ++step) {
            switch (random.bounded(16)) {
            case 0:
                player->play();
                break;
            case 1:
                player->pause();
                break;
            case 2:
                player->seek(random.bounded(static_cast<int>(BookMs) + 20'000) - 10'000);
                break;
            case 3:
                player->skipForward();
                break;
            case 4:
                player->skipBack();
                break;
            case 5:
                player->nextChapter();
                break;
            case 6:
                player->previousChapter();
                break;
            case 7:
                player->undoSeek();
                break;
            case 8:
                player->setSpeed(0.5 + 0.25 * random.bounded(12));
                break;
            case 9:
                player->startSleepTimer(1'000 * random.bounded(1, 90));
                break;
            case 10:
                player->beginInterruption(random.bounded(2) == 1);
                break;
            case 11:
                player->endInterruption(random.bounded(2) == 1);
                break;
            case 12:
                clock.advanceMs(random.bounded(3'600'000));
                player->heartbeat();
                break;
            default:
                engine->advance(random.bounded(40'000));
                break;
            }
            QVERIFY(player->positionMs() >= 0);
            QVERIFY(player->positionMs() <= player->durationMs());
            if (const auto saved = store->stored(TheBook)) {
                QVERIFY(saved->furthestPositionMs >= furthest);
                furthest = saved->furthestPositionMs;
                QVERIFY(saved->positionMs >= 0 && saved->positionMs <= BookMs);
            }
        }
        QVERIFY(player->flush().ok());
        QCOMPARE(stored(), tracker->progress());
        QCOMPARE(stored().positionMs, player->positionMs());
    }
};

QTEST_GUILESS_MAIN(TestPlayerController)
#include "tst_playercontroller.moc"
