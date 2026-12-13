// SPDX-License-Identifier: GPL-3.0-or-later
//
// The composition root with every real module on copies of the fixture
// media: scan, play, resume after a restart, finish/restart, missing books
// and relocation. Plays real audio (QT_MEDIA_BACKEND=gstreamer in ctest).

#include "AppBackend.h"
#include "AppContext.h"
#include "BookDetails.h"
#include "BookListModel.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"
#include "PlayerBackend.h"
#include "SettingsStore.h"

#include <dogear/playback/PlayerController.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/BookmarkRepository.h>
#include <dogear/storage/ProgressRepository.h>

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace dogear;
using dogear::app::AppContext;

namespace {

constexpr int ScanTimeoutMs = 60'000;
constexpr int PlayTimeoutMs = 30'000;
const QString Fixtures = QStringLiteral(DOGEAR_FIXTURES_DIR "/media");
const QString PrideFolder = u"Jane Austen - Pride and Prejudice"_s;

bool copyTree(const QString &from, const QString &to)
{
    QDir source(from);
    if (!QDir().mkpath(to))
        return false;
    for (const QFileInfo &info :
         source.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString target = QDir(to).filePath(info.fileName());
        if (info.isDir() ? !copyTree(info.filePath(), target)
                         : !QFile::copy(info.filePath(), target))
            return false;
    }
    return true;
}

} // namespace

class BackendTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppContext> m_context;
    int m_prideId = 0;
    int m_archiveId = 0;
    int m_timeMachineId = 0;
    qint64 m_pausedAtMs = 0;

    [[nodiscard]] QString media(const QString &path = {}) const
    {
        return QDir(m_dir.filePath(u"media"_s)).filePath(path);
    }

    void openContext()
    {
        AppContext::Options options;
        options.dataDirectory = m_dir.filePath(u"data"_s);
        options.settings =
            std::make_unique<QSettings>(m_dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        auto created = AppContext::create(std::move(options));
        QVERIFY2(created, created ? "" : qPrintable(created.error().message));
        m_context = std::move(created).value();
        QCOMPARE(AppContext::current(), m_context.get());
    }

    app::ScanSummary scan()
    {
        QSignalSpy finished(&m_context->scanner(), &app::LibraryScanner::finished);
        m_context->libraryBackend()->rescan();
        if (!finished.wait(ScanTimeoutMs))
            return {};
        m_context->libraryBackend()->refresh();
        return finished.first().first().value<app::ScanSummary>();
    }

    int bookIdByTitle(app::RoleListModel &model, const QString &title)
    {
        for (const QVariantMap &row : model.rows()) {
            if (row.value(u"title"_s).toString() == title)
                return row.value(u"bookId"_s).toInt();
        }
        return 0;
    }

    std::optional<Progress> storedProgress(int bookId)
    {
        return m_context->progress().load(BookId(bookId)).valueOr(std::nullopt);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QVERIFY(copyTree(Fixtures + u"/folder-book"_s, media()));
        QVERIFY(
            QFile::copy(Fixtures + u"/archives/pride-stored.zip"_s, media(u"pride-stored.zip"_s)));
        QVERIFY(QFile::copy(Fixtures + u"/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s,
                            media(u"prideandprejudice_librivox.zip"_s)));
        QVERIFY(QDir().mkpath(media(u"The Time Machine"_s)));
        QVERIFY(QFile::copy(Fixtures + u"/single/The Time Machine.m4b"_s,
                            media(u"The Time Machine/The Time Machine.m4b"_s)));
        openContext();
        // Resume must be exact whatever the time between pause and restart.
        QVERIFY(m_context->settings().setValue(u"playback/autoRewind"_s, u"off"_s));
    }

    void cleanupTestCase() { m_context.reset(); }

    void scanFindsFolderAndArchiveBooks()
    {
        QSignalSpy finished(&m_context->scanner(), &app::LibraryScanner::finished);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(media()));
        QVERIFY(m_context->libraryBackend()->scanning());
        QVERIFY(finished.wait(ScanTimeoutMs));
        const auto summary = finished.first().first().value<app::ScanSummary>();
        QCOMPARE(summary.added, 3);
        QCOMPARE(summary.duplicates, 1); // pride-stored.zip holds the same files as the folder
        QCOMPARE(summary.newlyMissing, 0);
        QVERIFY(!m_context->libraryBackend()->scanning());

        app::BookListModel books;
        books.rebuildNow();
        QCOMPARE(books.count(), 3);
        QCOMPARE(books.status(), int(app::qmlenums::LoadStatus::Ready));
        m_prideId = bookIdByTitle(books, PrideFolder);
        m_archiveId = bookIdByTitle(books, u"prideandprejudice_librivox"_s);
        m_timeMachineId = bookIdByTitle(books, u"The Time Machine"_s);
        QVERIFY(m_prideId > 0 && m_archiveId > 0 && m_timeMachineId > 0);
        const auto archive = m_context->books().load(BookId(m_archiveId));
        QVERIFY(archive);
        QCOMPARE(archive.value().book.sourceKind, BookSourceKind::Archive);
        QCOMPARE(archive.value().tracks.size(), 2);
        QCOMPARE(m_context->libraryBackend()->bookCount(), 3);
        QCOMPARE(m_context->libraryBackend()->recentlyAdded()->count(), 3);
        QCOMPARE(m_context->libraryBackend()->roots()->count(), 1);

        books.setProperty("filterText", u"librivox"_s);
        books.rebuildNow();
        QCOMPARE(books.count(), 1);

        // A second scan changes nothing.
        const auto again = scan();
        QCOMPARE(again.booksSeen, 3);
        QCOMPARE(again.added + again.relocated + again.updated + again.newlyMissing, 0);
    }

    void resumesAtTheExactPositionAfterARestart()
    {
        app::PlayerBackend *player = m_context->playerBackend();
        player->playBook(m_prideId);
        QVERIFY(player->hasBook());
        QCOMPARE(player->bookId(), m_prideId);
        QCOMPARE(player->chapterCount(), 3);

        // Play through the first file into the second: durations are learned
        // while playing and must be stored for an exact resume.
        QTRY_VERIFY_WITH_TIMEOUT(m_context->player().trackIndex() == 1 && player->playing(),
                                 PlayTimeoutMs);
        auto trackDurations = [this]() {
            QList<qint64> durations;
            for (const Track &t : m_context->books().tracks(BookId(m_prideId)).valueOr({}))
                durations.append(t.durationMs);
            return durations;
        };
        QTRY_VERIFY_WITH_TIMEOUT(trackDurations().value(0) > 0 && trackDurations().value(1) > 0,
                                 PlayTimeoutMs);
        const QList<qint64> durations = trackDurations();
        const qint64 target = durations.at(0) + durations.at(1) / 2;
        player->seek(double(target));
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() >= double(target), PlayTimeoutMs);
        player->pause();
        QTRY_VERIFY(!player->playing());
        m_pausedAtMs = qint64(player->positionMs());
        QVERIFY(m_pausedAtMs >= target);
        QVERIFY(m_pausedAtMs < durations.at(0) + durations.at(1));

        const auto stored = storedProgress(m_prideId);
        QVERIFY(stored);
        QCOMPARE(stored->positionMs, m_pausedAtMs);
        QCOMPARE(stored->trackIndex, 1);

        // Tear the whole application down and build it again.
        m_context.reset();
        QCOMPARE(AppContext::current(), nullptr);
        openContext();
        player = m_context->playerBackend();
        QVERIFY(player->hasBook());
        QCOMPARE(player->bookId(), m_prideId);
        QCOMPARE(qint64(player->positionMs()), m_pausedAtMs);
        QVERIFY(!player->playing());

        // …and the engine really continues from there, in the second file.
        player->play();
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() > double(m_pausedAtMs) && player->playing(),
                                 PlayTimeoutMs);
        QCOMPARE(m_context->player().trackIndex(), 1);
        player->pause();
        QTRY_VERIFY(!player->playing());
        m_pausedAtMs = qint64(player->positionMs());
    }

    void markFinishedAndRestartFollowTheirRules()
    {
        app::LibraryBackend *library = m_context->libraryBackend();
        app::AppBackend *app = m_context->appBackend();

        library->markFinished(m_archiveId);
        auto progress = storedProgress(m_archiveId);
        QVERIFY(progress);
        QCOMPARE(progress->status, ReadingStatus::Finished);
        QCOMPARE(progress->timesFinished, 1);

        // The notice offers Undo, which takes the finish back.
        const QVariantMap notice = app->notices()->get(app->notices()->count() - 1);
        QCOMPARE(notice.value(u"actionLabel"_s).toString(), u"Undo"_s);
        app->triggerNoticeAction(notice.value(u"noticeId"_s).toInt());
        progress = storedProgress(m_archiveId);
        QCOMPARE(progress->status, ReadingStatus::NotStarted);
        QCOMPARE(progress->timesFinished, 0);

        // Restart keeps the history: a finished book starts again at 0:00.
        library->markFinished(m_archiveId);
        library->restart(m_archiveId);
        progress = storedProgress(m_archiveId);
        QCOMPARE(progress->status, ReadingStatus::InProgress);
        QCOMPARE(progress->positionMs, qint64(0));
        QCOMPARE(progress->timesFinished, 1);

        app::BookDetails details;
        details.setBookId(m_archiveId);
        details.refresh();
        QCOMPARE(details.property("readingStatus").toInt(),
                 int(app::qmlenums::ReadingStatus::InProgress));
        QCOMPARE(details.property("timesFinished").toInt(), 1);
        QCOMPARE(details.property("sourceKind").toInt(), int(app::qmlenums::SourceKind::Archive));
        QCOMPARE(details.chapters()->count(), 2);

        // The loaded book goes through the player's tracker, not around it.
        library->markFinished(m_prideId);
        QCOMPARE(storedProgress(m_prideId)->status, ReadingStatus::Finished);
        library->markUnfinished(m_prideId);
        QVERIFY(storedProgress(m_prideId)->status != ReadingStatus::Finished);
        QCOMPARE(storedProgress(m_prideId)->positionMs, m_pausedAtMs);
    }

    void missingBooksKeepTheirHistoryAndComeBack()
    {
        Bookmark mark;
        mark.bookId = BookId(m_timeMachineId);
        mark.positionMs = 1000;
        mark.note = u"a note"_s;
        mark.createdAt = QDateTime::currentDateTimeUtc();
        QVERIFY(m_context->bookmarks().add(mark));

        QVERIFY(QDir(media(u"The Time Machine"_s)).removeRecursively());
        const auto summary = scan();
        QCOMPARE(summary.newlyMissing, 1);
        app::LibraryBackend *library = m_context->libraryBackend();
        QVERIFY(library->missingPromptPending());
        QCOMPARE(library->missingBooks()->count(), 1);
        QCOMPARE(library->missingBooks()->get(0).value(u"available"_s).toBool(), false);

        app::BookListModel missing;
        missing.setProperty("missingOnly", true);
        missing.rebuildNow();
        QCOMPARE(missing.count(), 1);

        library->resolveMissing({}, true);
        QVERIFY(!library->missingPromptPending());
        const auto kept = m_context->books().find(BookId(m_timeMachineId));
        QVERIFY(kept);
        QCOMPARE(kept.value().availability, Availability::Missing);
        QCOMPARE(m_context->bookmarks().listForBook(BookId(m_timeMachineId)).value().size(), 1);

        // The same files reappear: the same record comes back with its history.
        QVERIFY(QDir().mkpath(media(u"The Time Machine"_s)));
        QVERIFY(QFile::copy(Fixtures + u"/single/The Time Machine.m4b"_s,
                            media(u"The Time Machine/The Time Machine.m4b"_s)));
        const auto back = scan();
        QCOMPARE(back.relocated, 1);
        QCOMPARE(back.added, 0);
        QCOMPARE(m_context->books().find(BookId(m_timeMachineId)).value().availability,
                 Availability::Present);
        QCOMPARE(m_context->bookmarks().listForBook(BookId(m_timeMachineId)).value().size(), 1);
    }

    void movedBooksKeepTheirPlace()
    {
        // The folder goes; an identical copy of its files lives in pride-stored.zip.
        QVERIFY(QDir(media(PrideFolder)).removeRecursively());
        const auto summary = scan();
        QCOMPARE(summary.relocated, 1);
        QCOMPARE(summary.newlyMissing, 0);
        const auto book = m_context->books().find(BookId(m_prideId));
        QVERIFY(book);
        QCOMPARE(book.value().sourceKind, BookSourceKind::Archive);
        QCOMPARE(book.value().availability, Availability::Present);
        QCOMPARE(storedProgress(m_prideId)->positionMs, m_pausedAtMs);
        const auto tracks = m_context->books().tracks(BookId(m_prideId)).valueOr({});
        QCOMPARE(tracks.size(), 3);
        QVERIFY(tracks.at(0).durationMs > 0); // learned durations follow the files
    }
};

QTEST_MAIN(BackendTest)
#include "tst_backend.moc"
