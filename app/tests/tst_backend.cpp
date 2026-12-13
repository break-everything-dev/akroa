// SPDX-License-Identifier: GPL-3.0-or-later
//
// The composition root with every real module on copies of the fixture
// media: scan (library module), play, resume after a restart, finish/restart,
// missing books and relocation. Plays real audio (QT_MEDIA_BACKEND=gstreamer).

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

#include <QApplication>
#include <QDir>
#include <QFileDialog>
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
const QString TimeMachineFolder = u"The Time Machine"_s;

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

    /// The book whose location contains @p name.
    int bookIdAt(const QString &name)
    {
        for (const storage::LibraryEntry &e : m_context->books().list({}).valueOr({})) {
            if (e.book.rootUrl.toString().contains(name))
                return static_cast<int>(e.book.id.value());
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
        QVERIFY(QFile::copy(Fixtures + u"/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s,
                            media(u"prideandprejudice_librivox.zip"_s)));
        QVERIFY(QDir().mkpath(media(TimeMachineFolder)));
        QVERIFY(QFile::copy(Fixtures + u"/single/The Time Machine.m4b"_s,
                            media(TimeMachineFolder + u"/The Time Machine.m4b"_s)));
        QVERIFY(QFile::copy(Fixtures + u"/archives/corrupt.zip"_s, media(u"corrupt.zip"_s)));
        openContext();
        // Resume must be exact whatever the time between pause and restart.
        QVERIFY(m_context->settings().setValue(u"playback/autoRewind"_s, u"off"_s));
    }

    void cleanupTestCase() { m_context.reset(); }

    void scanFindsBooksWithTheirMetadata()
    {
        QSignalSpy finished(&m_context->scanner(), &app::LibraryScanner::finished);
        QSignalSpy failed(m_context->libraryBackend(), &app::LibraryBackend::scanFailed);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(media()));
        QVERIFY(finished.wait(ScanTimeoutMs));
        const auto summary = finished.first().first().value<app::ScanSummary>();
        QCOMPARE(summary.added, 3);
        // QA-8: the damaged archive is reported by name.
        QCOMPARE(summary.unreadable, 1);
        QCOMPARE(failed.count(), 1);
        const QVariantMap report = m_context->libraryBackend()->lastScanSummary().toMap();
        QCOMPARE(report.value(u"failedCount"_s).toInt(), 1);
        QCOMPARE(report.value(u"newCount"_s).toInt(), 3);
        QVERIFY(report.value(u"failures"_s)
                    .toList()
                    .first()
                    .toMap()
                    .value(u"name"_s)
                    .toString()
                    .contains(u"corrupt.zip"_s));
        QCOMPARE(summary.newlyMissing, 0);
        QVERIFY(!m_context->libraryBackend()->scanning());

        // The same damaged file again: reported in the summary, not re-announced.
        finished.clear();
        m_context->libraryBackend()->rescan();
        QVERIFY(finished.wait(ScanTimeoutMs));
        QCOMPARE(failed.count(), 1);
        QCOMPARE(
            m_context->libraryBackend()->lastScanSummary().toMap().value(u"failedCount"_s).toInt(),
            1);

        m_prideId = bookIdAt(PrideFolder);
        m_archiveId = bookIdAt(u"prideandprejudice_librivox.zip"_s);
        m_timeMachineId = bookIdAt(TimeMachineFolder);
        QVERIFY(m_prideId > 0 && m_archiveId > 0 && m_timeMachineId > 0);

        // Titles and people come from tags and sidecars now, not folder names.
        app::BookDetails pride;
        pride.setBookId(m_prideId);
        pride.refresh();
        QCOMPARE(pride.property("title").toString(), u"Pride and Prejudice"_s);
        QVERIFY(pride.property("authors").toString().contains(u"Jane Austen"_s));
        QVERIFY(pride.property("narrators").toString().contains(u"Karen Savage"_s));
        QCOMPARE(pride.chapters()->count(), 3);
        QCOMPARE(pride.property("formatText").toString(), u"MP3 · 3 files"_s); // QA-14
        QCOMPARE(pride.property("locationHint").toString(), PrideFolder);      // QA-18
        QVERIFY(pride.property("canShowInFileManager").toBool());
        QVERIFY(!pride.property("offline").toBool());
        QVERIFY(pride.property("durationMs").toDouble() > 0); // read from tags at scan time

        const auto archive = m_context->books().load(BookId(m_archiveId));
        QVERIFY(archive);
        QCOMPARE(archive.value().book.sourceKind, BookSourceKind::Archive);
        QCOMPARE(archive.value().tracks.size(), 2);

        app::BookListModel books;
        books.rebuildNow();
        QCOMPARE(books.count(), 3);
        QCOMPARE(books.status(), int(app::qmlenums::LoadStatus::Ready));
        QCOMPARE(m_context->libraryBackend()->bookCount(), 3);
        QCOMPARE(m_context->libraryBackend()->recentlyAdded()->count(), 3);
        QCOMPARE(m_context->libraryBackend()->roots()->count(), 2); // + Downloads
        books.setProperty("filterText", u"austen"_s);
        books.rebuildNow();
        QVERIFY(books.count() >= 1);

        // A second scan changes nothing and says nothing routine (QA-9).
        app::AppBackend *app = m_context->appBackend();
        const int notices = app->notices()->count();
        const auto again = scan();
        for (int i = notices; i < app->notices()->count(); ++i)
            QCOMPARE(app->notices()->get(i).value(u"kind"_s).toInt(),
                     int(app::qmlenums::NoticeKind::Warning)); // only the damaged archive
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

        // Play through the first file into the second; the decoder's
        // durations replace the tags' and are stored.
        QTRY_VERIFY_WITH_TIMEOUT(m_context->player().trackIndex() == 1 && player->playing(),
                                 PlayTimeoutMs);
        const qint64 secondStart = m_context->player().durationMs() > 0
            ? qint64(m_context->player().chapters().at(1).startMs)
            : 0;
        QVERIFY(secondStart > 0);
        const qint64 secondLength = m_context->player().chapters().at(1).durationMs();
        const qint64 target = secondStart + secondLength / 2;
        player->seek(double(target));
        QTRY_VERIFY_WITH_TIMEOUT(player->positionMs() >= double(target), PlayTimeoutMs);
        player->pause();
        QTRY_VERIFY(!player->playing());
        m_pausedAtMs = qint64(player->positionMs());
        QVERIFY(m_pausedAtMs >= target);
        QVERIFY(m_pausedAtMs < secondStart + secondLength);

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

        // The loaded book goes through the player's tracker, not around it.
        library->markFinished(m_prideId);
        QCOMPARE(storedProgress(m_prideId)->status, ReadingStatus::Finished);
        library->markUnfinished(m_prideId);
        QVERIFY(storedProgress(m_prideId)->status != ReadingStatus::Finished);
        QCOMPARE(storedProgress(m_prideId)->positionMs, m_pausedAtMs);
    }

    void aFinishedBookReopensWhereItWasUntilPlayed()
    {
        // QA-3: finish, quit, relaunch: the place is kept and unfinish keeps it.
        m_context->libraryBackend()->markFinished(m_prideId);
        QCOMPARE(storedProgress(m_prideId)->status, ReadingStatus::Finished);
        m_context.reset();
        openContext();
        app::PlayerBackend *player = m_context->playerBackend();
        QCOMPARE(player->bookId(), m_prideId);
        QCOMPARE(qint64(player->positionMs()), m_pausedAtMs);
        QVERIFY(!player->canUndoSeek()); // no "Jumped from" without an action
        m_context->libraryBackend()->markUnfinished(m_prideId);
        QCOMPARE(storedProgress(m_prideId)->positionMs, m_pausedAtMs);
        QVERIFY(storedProgress(m_prideId)->status != ReadingStatus::Finished);

        // Pressing play on a finished book is a re-listen; the place is one undo away.
        m_context->libraryBackend()->markFinished(m_prideId);
        player->play();
        QCOMPARE(qint64(player->positionMs()), qint64(0));
        QVERIFY(player->canUndoSeek());
        player->pause();
        QTRY_VERIFY(!player->playing());
        player->undoSeek();
        m_context->libraryBackend()->markUnfinished(m_prideId);
    }

    void pickFolderWorksWithQtsOwnDialog()
    {
        // QA-1: Qt's non-native dialog never emitted urlSelected.
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        app::AppBackend *app = m_context->appBackend();
        QSignalSpy picked(app, &app::AppBackend::folderPicked);
        app->pickFolder(u"library"_s);
        QFileDialog *dialog = nullptr;
        QTRY_VERIFY([&dialog]() {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->objectName() == "dogearFolderDialog"_L1)
                    dialog = qobject_cast<QFileDialog *>(w);
            }
            return dialog != nullptr;
        }());
        dialog->setDirectory(m_dir.path());
        dialog->selectFile(u"media"_s);
        QMetaObject::invokeMethod(dialog, "accept"); // as the Choose button does
        QCOMPARE(picked.count(), 1);
        QCOMPARE(picked.first().at(0).toString(), u"library"_s);
        QCOMPARE(QDir::cleanPath(picked.first().at(1).toUrl().toLocalFile()),
                 QDir::cleanPath(media()));
    }

    void missingBooksKeepTheirHistoryAndComeBack()
    {
        Bookmark mark;
        mark.bookId = BookId(m_timeMachineId);
        mark.positionMs = 1000;
        mark.note = u"a note"_s;
        mark.createdAt = QDateTime::currentDateTimeUtc();
        QVERIFY(m_context->bookmarks().add(mark));

        QSignalSpy missingFound(&m_context->scanner(), &app::LibraryScanner::missingBooksFound);
        QVERIFY(QDir(media(TimeMachineFolder)).removeRecursively());
        const auto summary = scan();
        QCOMPARE(summary.newlyMissing, 1);
        QCOMPARE(missingFound.count(), 1);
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
        QVERIFY(QDir().mkpath(media(TimeMachineFolder)));
        QVERIFY(QFile::copy(Fixtures + u"/single/The Time Machine.m4b"_s,
                            media(TimeMachineFolder + u"/The Time Machine.m4b"_s)));
        const auto back = scan();
        QCOMPARE(back.relocated, 1); // revived
        QCOMPARE(back.added, 0);
        QCOMPARE(m_context->books().find(BookId(m_timeMachineId)).value().availability,
                 Availability::Present);
        QCOMPARE(m_context->bookmarks().listForBook(BookId(m_timeMachineId)).value().size(), 1);
    }

    void movedBooksKeepTheirHistory()
    {
        QVERIFY(QDir().rename(media(TimeMachineFolder), media(u"Moved Elsewhere"_s)));
        const auto summary = scan();
        QCOMPARE(summary.relocated, 1);
        QCOMPARE(summary.added, 0);
        QCOMPARE(summary.newlyMissing, 0);
        const auto book = m_context->books().find(BookId(m_timeMachineId));
        QVERIFY(book);
        QCOMPARE(book.value().availability, Availability::Present);
        QVERIFY(book.value().rootUrl.toString().contains(u"Moved Elsewhere"_s));
        QCOMPARE(m_context->bookmarks().listForBook(BookId(m_timeMachineId)).value().size(), 1);
    }

    void anUnreachableFolderIsOfflineNotMissing()
    {
        // QA-6: a whole library folder gone is "storage offline", not missing.
        const QString away = m_dir.filePath(u"away"_s);
        QVERIFY(QDir().rename(media(), away));
        const auto summary = scan();
        QCOMPARE(summary.rootsOffline, 1);
        QCOMPARE(summary.newlyMissing, 0);
        bool rootOffline = false;
        for (const QVariantMap &root : m_context->libraryBackend()->roots()->rows())
            rootOffline = rootOffline || root.value(u"offline"_s).toBool();
        QVERIFY(rootOffline);
        app::BookListModel books;
        books.rebuildNow();
        for (const QVariantMap &row : books.rows()) {
            QVERIFY(row.value(u"offline"_s).toBool());
            QVERIFY(row.value(u"available"_s).toBool());
        }
        QVERIFY(QDir().rename(away, media()));
        QCOMPARE(scan().rootsOffline, 0);
    }

    void aFileThatCannotBePlayedIsNamedAndCanBeSkipped()
    {
        // QA-7: the error names the file, says the place is saved, offers skipping.
        QVERIFY(QFile::remove(media(PrideFolder + u"/02 - Chapter 2.mp3"_s)));
        app::PlayerBackend *player = m_context->playerBackend();
        QVERIFY(player->loadBook(BookId(m_prideId)));
        player->goToChapter(1);
        QTRY_VERIFY_WITH_TIMEOUT(player->errorText().contains(u"02 - Chapter 2.mp3"_s),
                                 PlayTimeoutMs);
        QVERIFY(player->errorText().contains(u"saved"_s));
        QVERIFY(player->errorCanSkip());
        player->skipFailedTrack();
        QTRY_COMPARE(m_context->player().trackIndex(), 2);
    }
};

QTEST_MAIN(BackendTest)
#include "tst_backend.moc"
