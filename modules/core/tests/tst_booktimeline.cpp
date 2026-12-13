// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/BookTimeline.h>
#include <dogear/core/Metadata.h>

#include <QTest>

using namespace dogear;

namespace {

QList<Track> tracksWithDurations(const QList<qint64> &durations)
{
    QList<Track> tracks;
    for (qsizetype i = 0; i < durations.size(); ++i) {
        Track track;
        track.index = static_cast<int>(i);
        track.title = QStringLiteral("Chapter %1").arg(i + 1);
        track.durationMs = durations.at(i);
        track.fingerprint = QStringLiteral("fp%1").arg(i);
        tracks.append(track);
    }
    return tracks;
}

QStringList fingerprintsOf(const QList<Track> &tracks)
{
    QStringList fingerprints;
    for (const Track &track : tracks)
        fingerprints.append(track.fingerprint);
    return fingerprints;
}

} // namespace

class TestBookTimeline : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void emptyTimeline()
    {
        const BookTimeline timeline;
        QVERIFY(timeline.isEmpty());
        QCOMPARE(timeline.totalDurationMs(), 0);
        QCOMPARE(timeline.toTrackPosition(1234), TrackPosition{});
        QCOMPARE(timeline.toGlobalMs(3, 500), 0);
        QCOMPARE(timeline.resolve(Progress{}), 0);
    }

    void totalsAndStarts()
    {
        const BookTimeline timeline(tracksWithDurations({1000, 2000, 3000}));
        QCOMPARE(timeline.trackCount(), 3);
        QCOMPARE(timeline.totalDurationMs(), 6000);
        QCOMPARE(timeline.trackStartMs(0), 0);
        QCOMPARE(timeline.trackStartMs(1), 1000);
        QCOMPARE(timeline.trackStartMs(2), 3000);
        QCOMPARE(timeline.trackStartMs(99), 6000);
        QCOMPARE(timeline.trackDurationMs(1), 2000);
        QCOMPARE(timeline.trackDurationMs(-1), 0);
    }

    void globalToTrack_data()
    {
        QTest::addColumn<qint64>("globalMs");
        QTest::addColumn<int>("trackIndex");
        QTest::addColumn<qint64>("offsetMs");

        QTest::newRow("start") << qint64(0) << 0 << qint64(0);
        QTest::newRow("inside first") << qint64(999) << 0 << qint64(999);
        QTest::newRow("boundary belongs to next track") << qint64(1000) << 1 << qint64(0);
        QTest::newRow("inside second") << qint64(2500) << 1 << qint64(1500);
        QTest::newRow("inside last") << qint64(5999) << 2 << qint64(2999);
        QTest::newRow("end maps to end of last track") << qint64(6000) << 2 << qint64(3000);
        QTest::newRow("beyond end is clamped") << qint64(99999) << 2 << qint64(3000);
        QTest::newRow("negative is clamped") << qint64(-5) << 0 << qint64(0);
    }

    void globalToTrack()
    {
        QFETCH(qint64, globalMs);
        QFETCH(int, trackIndex);
        QFETCH(qint64, offsetMs);

        const BookTimeline timeline(tracksWithDurations({1000, 2000, 3000}));
        const TrackPosition expected{trackIndex, offsetMs};
        QCOMPARE(timeline.toTrackPosition(globalMs), expected);
    }

    void roundTripsEveryPosition()
    {
        const BookTimeline timeline(tracksWithDurations({700, 1, 1300, 50}));
        for (qint64 global = 0; global < timeline.totalDurationMs(); ++global)
            QCOMPARE(timeline.toGlobalMs(timeline.toTrackPosition(global)), global);
    }

    void trackToGlobalClamps()
    {
        const BookTimeline timeline(tracksWithDurations({1000, 2000, 3000}));
        QCOMPARE(timeline.toGlobalMs(1, 500), 1500);
        QCOMPARE(timeline.toGlobalMs(1, 999999), 3000);
        QCOMPARE(timeline.toGlobalMs(-4, 10), 10);
        QCOMPARE(timeline.toGlobalMs(42, 10), 3010);
    }

    void zeroLengthTracksAreSkipped()
    {
        // The middle track's duration is not known yet.
        const BookTimeline timeline(tracksWithDurations({1000, 0, 3000}));
        QCOMPARE(timeline.totalDurationMs(), 4000);
        const TrackPosition expected{2, 0};
        QCOMPARE(timeline.toTrackPosition(1000), expected);
    }

    void unknownDurationsStartAtTheFirstTrack()
    {
        // Nothing is known yet: 0:00 is the first track, not the end of the book.
        const BookTimeline timeline(tracksWithDurations({0, 0, 0}));
        const TrackPosition first{0, 0};
        QCOMPARE(timeline.toTrackPosition(0), first);
        QCOMPARE(timeline.resolve(Progress{}, fingerprintsOf(tracksWithDurations({0, 0, 0}))), 0);
    }

    void endOfKnownContentContinuesInTheFirstUnknownTrack()
    {
        const BookTimeline partly(tracksWithDurations({1000, 0, 0}));
        const TrackPosition second{1, 0};
        QCOMPARE(partly.toTrackPosition(1000), second);
        QCOMPARE(partly.toTrackPosition(99999), second);
        const BookTimeline known(tracksWithDurations({1000, 2000}));
        const TrackPosition end{1, 2000};
        QCOMPARE(known.toTrackPosition(3000), end);
    }

    void resolveKeepsTheOffsetInATrackOfUnknownDuration()
    {
        // 700 ms into the third file, whose length was never learned.
        const QList<Track> tracks = tracksWithDurations({1000, 0, 0});
        Progress progress;
        progress.positionMs = 1700;
        progress.trackIndex = 2;
        progress.trackPositionMs = 700;
        progress.trackFingerprint = QStringLiteral("fp2");
        BookTimeline timeline(tracks);
        const TrackPosition expected{2, 700};
        QCOMPARE(timeline.resolvePosition(progress, fingerprintsOf(tracks)), expected);

        // Once the durations are learned, the global position follows.
        timeline.setTrackDuration(1, 2000);
        timeline.setTrackDuration(2, 3000);
        QCOMPARE(timeline.toGlobalMs(expected), 1000 + 2000 + 700);

        // Without fingerprints the stored pair is trusted for an unknown track.
        Progress paired = progress;
        paired.trackFingerprint.clear();
        paired.positionMs = 9999;
        const BookTimeline unknown(tracks);
        QCOMPARE(unknown.resolvePosition(paired), expected);
    }

    void resolvePositionAgreesWithResolveForKnownTracks()
    {
        const QList<Track> tracks = tracksWithDurations({1000, 2000, 3000});
        Progress progress;
        progress.positionMs = 1400;
        progress.trackIndex = 1;
        progress.trackPositionMs = 400;
        progress.trackFingerprint = QStringLiteral("fp1");
        const BookTimeline timeline(tracks);
        const TrackPosition expected{1, 400};
        QCOMPARE(timeline.resolvePosition(progress, fingerprintsOf(tracks)), expected);
        QCOMPARE(timeline.toGlobalMs(expected), timeline.resolve(progress, fingerprintsOf(tracks)));
    }

    void learningADurationShiftsLaterTracks()
    {
        BookTimeline timeline(tracksWithDurations({1000, 0, 3000}));
        timeline.setTrackDuration(1, 500);
        QCOMPARE(timeline.totalDurationMs(), 4500);
        QCOMPARE(timeline.trackStartMs(2), 1500);
    }

    void resolvePrefersFingerprint()
    {
        // The listener was 400 ms into "fp1" when it was the second file.
        Progress progress;
        progress.positionMs = 1400;
        progress.trackIndex = 1;
        progress.trackPositionMs = 400;
        progress.trackFingerprint = QStringLiteral("fp1");

        // Since then a new file was inserted in front of it.
        QList<Track> tracks = tracksWithDurations({1000, 2000, 3000});
        Track inserted;
        inserted.durationMs = 5000;
        inserted.fingerprint = QStringLiteral("new");
        tracks.prepend(inserted);

        const BookTimeline timeline(tracks);
        QCOMPARE(timeline.resolve(progress, fingerprintsOf(tracks)), 5000 + 1000 + 400);
    }

    void resolveUsesTrackPairWhenConsistent()
    {
        Progress progress;
        progress.positionMs = 1400;
        progress.trackIndex = 1;
        progress.trackPositionMs = 400;

        const BookTimeline timeline(tracksWithDurations({1000, 2000, 3000}));
        QCOMPARE(timeline.resolve(progress), 1400);
    }

    void resolveFallsBackToGlobalPosition()
    {
        // Track pair points beyond the layout (files were merged into one).
        Progress progress;
        progress.positionMs = 4200;
        progress.trackIndex = 7;
        progress.trackPositionMs = 100;

        const BookTimeline timeline(tracksWithDurations({6000}));
        QCOMPARE(timeline.resolve(progress), 4200);
    }

    void resolveClampsToBookLength()
    {
        Progress progress;
        progress.positionMs = 999999;
        progress.trackIndex = 12;

        const BookTimeline timeline(tracksWithDurations({1000, 2000}));
        QCOMPARE(timeline.resolve(progress), 3000);
    }

    void chaptersFromTracks()
    {
        const QList<Chapter> chapters =
            BookTimeline::chaptersFromTracks(tracksWithDurations({1000, 2000}));
        QCOMPARE(chapters.size(), 2);
        QCOMPARE(chapters.at(0).title, QStringLiteral("Chapter 1"));
        QCOMPARE(chapters.at(0).startMs, 0);
        QCOMPARE(chapters.at(0).endMs, 1000);
        QCOMPARE(chapters.at(1).startMs, 1000);
        QCOMPARE(chapters.at(1).endMs, 3000);
        QCOMPARE(chapters.at(1).source, ChapterSource::FileBoundary);
    }

    void metadataStrengthFollowsTheDocumentedOrder()
    {
        // Lives here to avoid one more test executable for one function.
        const QList<MetadataSource> weakestFirst = {
            MetadataSource::Inferred,     MetadataSource::Path,    MetadataSource::OnlineLookup,
            MetadataSource::EmbeddedTags, MetadataSource::Catalog, MetadataSource::Sidecar,
            MetadataSource::User};
        for (qsizetype i = 1; i < weakestFirst.size(); ++i)
            QVERIFY(strength(weakestFirst.at(i)) > strength(weakestFirst.at(i - 1)));
        static_assert(strength(MetadataSource::User) > strength(MetadataSource::Sidecar));
    }

    void chapterIndexAt()
    {
        const QList<Chapter> chapters =
            BookTimeline::chaptersFromTracks(tracksWithDurations({1000, 2000, 3000}));
        QCOMPARE(BookTimeline::chapterIndexAt({}, 100), -1);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, 0), 0);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, 999), 0);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, 1000), 1);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, 5999), 2);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, 99999), 2);
        QCOMPARE(BookTimeline::chapterIndexAt(chapters, -10), 0);
    }
};

QTEST_APPLESS_MAIN(TestBookTimeline)
#include "tst_booktimeline.moc"
