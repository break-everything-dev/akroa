// SPDX-License-Identifier: MIT
//
// Backup and restore through the settings actions, on real files: a round
// trip into an empty data directory, refused files, and the weekly copies.

#include "AppBackend.h"
#include "AppContext.h"
#include "BackupService.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"
#include "SettingsStore.h"

#include <akroa/catalog/FakeHttpClient.h>
#include <akroa/catalog/NetworkPolicy.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace akroa;
using akroa::app::AppContext;

namespace {

constexpr int TimeoutMs = 60'000;
constexpr qint64 PositionMs = 1'700;
const QString Fixtures = QStringLiteral(AKROA_FIXTURES_DIR "/media");
const QString Pride = u"Jane Austen - Pride and Prejudice"_s;

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class BackupTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppContext> m_context;

    [[nodiscard]] QString path(const QString &relative) const { return m_dir.filePath(relative); }
    [[nodiscard]] QString backupFile() const { return path(u"my backup.sqlite"_s); }

    void open(const QString &home)
    {
        m_context.reset();
        AppContext::Options options;
        options.dataDirectory = path(home + u"/data"_s);
        options.settings =
            std::make_unique<QSettings>(path(home + u"/settings.ini"_s), QSettings::IniFormat);
        options.http = std::make_unique<catalog::FakeHttpClient>();
        auto created = AppContext::create(std::move(options));
        QVERIFY2(created, created ? "" : qPrintable(created.error().message));
        m_context = std::move(created).value();
    }

    QStringList files(const QString &directory, const QString &pattern = u"*"_s) const
    {
        return QDir(path(directory)).entryList({pattern}, QDir::Files, QDir::Name);
    }

    QVariantMap lastNotice() const
    {
        const auto *notices = m_context->appBackend()->notices();
        return notices->count() > 0 ? notices->get(notices->count() - 1) : QVariantMap();
    }

    /// Picks @p location for @p purpose and waits for the result's notice.
    void pick(const QString &purpose, const QString &location)
    {
        const int before = m_context->appBackend()->notices()->count();
        Q_EMIT m_context->appBackend()->filePicked(purpose, QUrl::fromLocalFile(location));
        QTRY_COMPARE_WITH_TIMEOUT(m_context->appBackend()->notices()->count(), before + 1,
                                  TimeoutMs);
    }

    std::optional<Book> book() const
    {
        for (const storage::LibraryEntry &e : m_context->books().list({}).valueOr({})) {
            if (e.book.rootUrl.toString().contains(u"Pride"_s))
                return e.book;
        }
        return std::nullopt;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(QDir().mkpath(path(u"media/"_s + Pride)));
        const QDir from(Fixtures + u"/folder-book/"_s + Pride);
        for (const QString &name : from.entryList(QDir::Files))
            QVERIFY(QFile::copy(from.filePath(name), path(u"media/"_s + Pride + u'/' + name)));

        open(u"first"_s);
        QSignalSpy finished(&m_context->scanner(), &app::LibraryScanner::finished);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(path(u"media"_s)));
        QVERIFY(finished.wait(TimeoutMs));
        QVERIFY(book());
        Progress progress;
        progress.bookId = book()->id;
        progress.positionMs = PositionMs;
        progress.status = ReadingStatus::InProgress;
        progress.lastPlayedAt = QDateTime::currentDateTimeUtc();
        QVERIFY(m_context->progress().save(progress));
        Bookmark mark;
        mark.bookId = book()->id;
        mark.positionMs = 900;
        mark.note = u"the good part"_s;
        QVERIFY(m_context->bookmarks().add(mark));
        QVERIFY(m_context->settings().setValue(u"playback/skipBackSeconds"_s, 20));
        QVERIFY(m_context->settings().setValue(u"privacy/offlineMode"_s, true));
    }

    void cleanupTestCase() { m_context.reset(); }

    void aBackupIsOneFileWhereTheListenerWantsIt()
    {
        pick(u"backup"_s, backupFile());
        QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Success));
        QVERIFY(lastNotice().value(u"text"_s).toString().contains(u"my backup.sqlite"_s));
        QCOMPARE(files(u"."_s), QStringList{u"my backup.sqlite"_s}); // no -wal, no .part
        QCOMPARE(files(u"first/data"_s, u"*.part*"_s), QStringList());

        // Choosing the same file again replaces it; a place that cannot be
        // written says so and leaves nothing behind.
        const QByteArray first = contentOf(backupFile());
        QVERIFY(first.startsWith("SQLite format 3"));
        pick(u"backup"_s, backupFile());
        QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Success));
        pick(u"backup"_s, path(u"no such folder/backup.sqlite"_s));
        QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Error));
        QCOMPARE(files(u"."_s), QStringList{u"my backup.sqlite"_s});
    }

    void aFileThatIsNoBackupChangesNothing()
    {
        const QString junk = path(u"junk.sqlite"_s);
        QFile file(junk);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("SQLite format 3 but not really"));
        file.close();
        for (const QString &wrong : {junk, path(u"media/"_s + Pride + u"/cover.jpg"_s),
                                     path(u"does not exist.sqlite"_s)}) {
            pick(u"restore"_s, wrong);
            QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Error));
        }
        QCOMPARE(contentOf(junk), QByteArray("SQLite format 3 but not really"));
        QVERIFY(QFile::remove(junk));
        QVERIFY(!QDir(path(u"first/data/restore"_s)).exists());
        open(u"first"_s);
        QVERIFY(book());
        QCOMPARE(m_context->progress().load(book()->id).value()->positionMs, PositionMs);
    }

    void aRestoreBringsEverythingBackIntoAnEmptyInstallation()
    {
        const QByteArray before = contentOf(backupFile());
        open(u"second"_s); // another computer: no library, default settings
        QVERIFY(!book());
        QVERIFY(m_context->networkPolicy().isOnline());
        pick(u"restore"_s, backupFile());
        QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Success));
        QCOMPARE(contentOf(backupFile()), before); // only read
        QVERIFY(!book());                          // nothing changes while the app runs

        open(u"second"_s);
        QVERIFY(book());
        const BookId id = book()->id;
        QCOMPARE(m_context->progress().load(id).value()->positionMs, PositionMs);
        QCOMPARE(m_context->progress().load(id).value()->status, ReadingStatus::InProgress);
        const auto marks = m_context->bookmarks().listForBook(id).value();
        QCOMPARE(marks.size(), 1);
        QCOMPARE(marks.first().note, u"the good part"_s);
        QCOMPARE(m_context->settings().value(u"playback/skipBackSeconds"_s), QVariant(20));
        // Offline mode is in force from the first moment.
        QCOMPARE(m_context->settings().value(u"privacy/offlineMode"_s), QVariant(true));
        QVERIFY(!m_context->networkPolicy().isOnline());

        // What was there before is kept, and the staged copy is gone.
        QCOMPARE(files(u"second/data/backups"_s, u"before-restore-*.sqlite"_s).size(), 1);
        QVERIFY(!QDir(path(u"second/data/restore"_s)).exists());

        // One downloads folder: this installation's own.
        int managed = 0;
        const QList<LibraryRoot> roots = m_context->roots().list().valueOr({});
        for (const LibraryRoot &root : roots) {
            if (root.managedDownloads) {
                ++managed;
                QCOMPARE(root.id, m_context->downloadsRoot());
                QVERIFY(root.url.toLocalFile().contains(u"/second/"_s));
            }
        }
        QCOMPARE(managed, 1);

        // Covers are not in the backup; the scan that follows finds them again.
        QTRY_VERIFY_WITH_TIMEOUT(!m_context->scanner().isRunning(), TimeoutMs);
        QVERIFY(!book()->cover.isNull());
        QVERIFY(!files(u"second/data/covers"_s).isEmpty()
                || !QDir(path(u"second/data/covers"_s))
                        .entryList(QDir::Dirs | QDir::NoDotAndDotDot)
                        .isEmpty());

        // And it happens once.
        QVERIFY(m_context->settings().setValue(u"playback/skipBackSeconds"_s, 25));
        open(u"second"_s);
        QCOMPARE(m_context->settings().value(u"playback/skipBackSeconds"_s), QVariant(25));
    }

    void theWeeklyBackupKeepsTheLastFour()
    {
        const QString weekly = u"akroa-weekly-*.sqlite"_s;
        const QString backups = path(u"second/data/backups"_s);
        QVERIFY(files(u"second/data/backups"_s, weekly).isEmpty()); // off by default
        for (const QString &old :
             {u"20250101"_s, u"20250108"_s, u"20250115"_s, u"20250122"_s, u"20250129"_s}) {
            QFile file(QDir(backups).filePath(u"akroa-weekly-%1-120000.sqlite"_s.arg(old)));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(m_context->settings().setValue(u"data/scheduledBackup"_s, true));
        QTRY_COMPARE_WITH_TIMEOUT(files(u"second/data/backups"_s, weekly).size(),
                                  app::BackupService::WeeklyCopies, TimeoutMs);
        QTRY_VERIFY(!m_context->backups().isBusy());
        const QStringList kept = files(u"second/data/backups"_s, weekly);
        QCOMPARE(kept.first(), u"akroa-weekly-20250115-120000.sqlite"_s);
        const QString newest = QDir(backups).filePath(kept.last());
        QVERIFY(contentOf(newest).startsWith("SQLite format 3"));

        // Not again before a week has passed.
        m_context->backups().runWeekly();
        QVERIFY(!m_context->backups().isBusy());

        // It restores like any other backup.
        pick(u"restore"_s, newest);
        QCOMPARE(lastNotice().value(u"kind"_s).toInt(), int(app::qmlenums::NoticeKind::Success));
        QCOMPARE(lastNotice().value(u"actionLabel"_s).toString(), u"Close Akroa"_s);
    }
};

QTEST_MAIN(BackupTest)
#include "tst_backup.moc"
