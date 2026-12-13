// SPDX-License-Identifier: GPL-3.0-or-later
// Real playback of the fixture books through QtMultimediaEngine and
// PlayerController. Registered once per Qt Multimedia backend; see
// CMakeLists.txt. Waits are QTRY_* with generous timeouts, never sleeps.
#include <dogear/playback/PlayerController.h>
#include <dogear/playback/QtMultimediaEngine.h>
#include <dogear/playback/testing/TestDoubles.h>

#include <QAudioDevice>
#include <QElapsedTimer>
#include <QMediaDevices>
#include <QSignalSpy>
#include <QTest>

using namespace dogear;
using namespace dogear::playback;
using namespace dogear::playback::testing;

namespace {

constexpr int Generous = 30'000;
constexpr BookId Folder{1};
constexpr BookId Single{2};

QString media(const QString &relative)
{
    return QStringLiteral(DOGEAR_FIXTURES_DIR "/media/") + relative;
}

/// The 3-file folder book. Durations are what a tag reader might say
/// (2/3/4 s); the decoder reports 2063/3056/4075 ms.
QList<Track> folderTracks()
{
    QList<Track> tracks;
    for (int i = 0; i < 3; ++i) {
        Track track;
        track.id = TrackId{10 + i};
        track.bookId = Folder;
        track.index = i;
        track.title = QStringLiteral("Chapter %1").arg(i + 1);
        track.url = QUrl::fromLocalFile(media(
            QStringLiteral("folder-book/Jane Austen - Pride and Prejudice/0%1 - Chapter %1.mp3")
                .arg(i + 1)));
        track.relativePath = track.url.fileName();
        track.durationMs = 2'000 + 1'000 * i;
        track.fingerprint = QStringLiteral("fp%1").arg(i);
        tracks.append(track);
    }
    return tracks;
}

Book bookWithId(BookId id, BookSourceKind kind)
{
    Book book;
    book.id = id;
    book.title = QStringLiteral("Fixture");
    book.sourceKind = kind;
    return book;
}

} // namespace

class TestQtMultimediaEngine : public QObject
{
    Q_OBJECT

private:
    void make(FileMediaOpener::Mode mode = FileMediaOpener::Mode::DirectUrl)
    {
        player.reset();
        tracker.reset();
        engine.reset();
        opener = std::make_unique<FileMediaOpener>(mode);
        store = std::make_unique<InMemoryProgressStore>();
        engine = std::make_unique<QtMultimediaEngine>(*opener);
        tracker = std::make_unique<ProgressTracker>(*store, clock);
        player = std::make_unique<PlayerController>(*engine, *tracker, clock);
        PlaybackConfig config;
        config.sleepFadeMs = 0;
        player->setConfig(config);
    }

    SystemClock clock;
    std::unique_ptr<FileMediaOpener> opener;
    std::unique_ptr<InMemoryProgressStore> store;
    std::unique_ptr<QtMultimediaEngine> engine;
    std::unique_ptr<ProgressTracker> tracker;
    std::unique_ptr<PlayerController> player;

private Q_SLOTS:
    void initTestCase()
    {
        const QString backend = QtMultimediaEngine::backendName();
        qInfo() << "Qt" << qVersion() << "backend" << backend << "audio outputs"
                << QMediaDevices::audioOutputs().size();
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
        if (backend == QLatin1String("ffmpeg") && QMediaDevices::audioOutputs().isEmpty())
            QSKIP("Qt 6.4's FFmpeg backend crashes without an audio output device");
#endif
    }

    void cleanup()
    {
        player.reset();
        tracker.reset();
        engine.reset();
        store.reset();
        opener.reset();
    }

    void playsTheFolderBookToTheEndAtDoubleSpeed()
    {
        make();
        QVERIFY(player->load(bookWithId(Folder, BookSourceKind::Folder), folderTracks()).ok());
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        QSignalSpy positions(player.get(), &PlayerController::positionChanged);
        QSignalSpy chapters(player.get(), &PlayerController::chapterChanged);
        QSignalSpy learned(player.get(), &PlayerController::trackDurationLearned);
        player->setSpeed(2.0);
        QElapsedTimer wall;
        wall.start();
        player->play();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, Generous);
        const qint64 wallMs = wall.elapsed();

        qint64 last = -1;
        for (const QList<QVariant> &arguments : positions) {
            const qint64 position = arguments.at(0).toLongLong();
            QVERIFY2(position >= last, "the global position moved backwards");
            last = position;
        }
        QList<int> visited;
        for (const QList<QVariant> &arguments : chapters)
            visited.append(arguments.at(0).toInt());
        QVERIFY(visited.contains(1));
        QVERIFY(visited.contains(2));
        QVERIFY(learned.size() >= 2);
        QVERIFY(qAbs(player->durationMs() - 9'194) < 300);
        QCOMPARE(player->positionMs(), player->durationMs());
        QCOMPARE(store->stored(Folder)->status, ReadingStatus::Finished);
        const double effective =
            static_cast<double>(player->durationMs()) / static_cast<double>(wallMs);
        qInfo() << "9.2 s of audio at 2x took" << wallMs << "ms: effective rate" << effective;
        QVERIFY2(effective > 1.2, "the playback rate was not applied");
    }

    void seeksAcrossATrackBoundaryAndPausesAndResumes()
    {
        make();
        QVERIFY(player->load(bookWithId(Folder, BookSourceKind::Folder), folderTracks()).ok());
        QTRY_VERIFY_WITH_TIMEOUT(!player->isLoading(), Generous);
        player->seek(2'500); // track 1 at ~0.44 s once track 0's real duration is known
        QTRY_COMPARE_WITH_TIMEOUT(player->trackIndex(), 1, Generous);
        player->play();
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > 3'000, Generous);
        QCOMPARE(player->trackIndex(), 1);
        player->pause();
        QTRY_COMPARE_WITH_TIMEOUT(engine->state(), EngineState::Paused, Generous);
        const qint64 pausedAt = player->positionMs();
        QCOMPARE(store->stored(Folder)->positionMs, pausedAt);
        player->play();
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > pausedAt + 300, Generous);
        player->pause();
    }

    void jumpsBetweenTheChaptersOfAnM4b()
    {
        make();
        Book book = bookWithId(Single, BookSourceKind::SingleFile);
        book.rootUrl = QUrl::fromLocalFile(media(QStringLiteral("single/The Time Machine.m4b")));
        Track only;
        only.id = TrackId{20};
        only.bookId = Single;
        only.durationMs = 6'000;
        only.fingerprint = QStringLiteral("m4b");
        const QList<Chapter> chapters{
            {0, QStringLiteral("Introduction"), 0, 2'000, ChapterSource::Embedded},
            {1, QStringLiteral("The Machine"), 2'000, 4'500, ChapterSource::Embedded},
            {2, QStringLiteral("The Time Traveller Returns"), 4'500, 6'000,
             ChapterSource::Embedded}};
        QVERIFY(player->load(book, {only}, chapters).ok());
        player->play();
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > 200, Generous);
        player->goToChapter(2);
        QCOMPARE(player->chapterIndex(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > 4'700, Generous);
        player->previousChapter(); // < 3 s into chapter 3: goes to chapter 2
        QCOMPARE(player->chapterIndex(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > 2'200, Generous);
        QVERIFY(player->positionMs() < 4'500);
        player->pause();
    }

    void playsFromADeviceSource()
    {
        make(FileMediaOpener::Mode::Device);
        QList<Track> tracks = folderTracks();
        tracks.resize(1);
        QVERIFY(player->load(bookWithId(Folder, BookSourceKind::Folder), tracks).ok());
        QSignalSpy finished(player.get(), &PlayerController::bookFinished);
        player->play();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, Generous);
        QVERIFY(opener->openCount >= 1);
        QVERIFY(qAbs(player->durationMs() - 2'063) < 150);
    }

    void unplayableFilesFailInsteadOfHanging_data()
    {
        QTest::addColumn<QString>("path");
        QTest::newRow("missing") << media(QStringLiteral("folder-book/no such file.mp3"));
        QTest::newRow("text") << media(
            QStringLiteral("folder-book/Jane Austen - Pride and Prejudice/desc.txt"));
        QTest::newRow("picture") << media(
            QStringLiteral("folder-book/Jane Austen - Pride and Prejudice/cover.jpg"));
    }

    void unplayableFilesFailInsteadOfHanging()
    {
        QFETCH(QString, path);
        make();
        QList<Track> tracks = folderTracks();
        tracks[0].url = QUrl::fromLocalFile(path);
        QVERIFY(player->load(bookWithId(Folder, BookSourceKind::Folder), tracks).ok());
        QSignalSpy errors(player.get(), &PlayerController::errorOccurred);
        player->play();
        QTRY_VERIFY_WITH_TIMEOUT(player->hasError(), Generous);
        QCOMPARE(errors.size(), 1);
        QVERIFY(!player->isPlaying());
        QCOMPARE(player->positionMs(), 0);
        QVERIFY(player->canSkipFailedTrack());
        qInfo() << "reported:" << player->error().code << player->error().message;
    }
};

QTEST_MAIN(TestQtMultimediaEngine)
#include "tst_qtmultimediaengine.moc"
