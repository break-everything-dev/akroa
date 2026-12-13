// SPDX-License-Identifier: MIT
#include "TestSupport.h"

#include <dogear/storage/ProgressRepository.h>

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>

#include <thread>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

class TestDatabase : public QObject
{
    Q_OBJECT

private:
    QString freshPath() { return m_directory.filePath(u"db-%1/dogear.sqlite"_s.arg(++m_counter)); }

    static DatabaseConfig configFor(const QString &path)
    {
        DatabaseConfig config;
        config.filePath = path;
        return config;
    }

    static Result<void> savePosition(Database &database, BookId book, qint64 positionMs)
    {
        Progress progress;
        progress.bookId = book;
        progress.positionMs = positionMs;
        return ProgressRepository(database).save(progress);
    }

    static qint64 storedPosition(Database &database, BookId book)
    {
        const auto loaded = ProgressRepository(database).load(book);
        return loaded && loaded.value() ? loaded.value()->positionMs : -1;
    }

    /// A database file with one book at position 5000, closed again.
    BookId createDatabaseWithOneBook(const QString &path)
    {
        auto opened = Database::open(configFor(path));
        if (!opened)
            qFatal("could not create database: %s", qPrintable(opened.error().message));
        const BookId book = insertBareBook(*opened.value());
        if (!savePosition(*opened.value(), book, 5000))
            qFatal("could not save progress");
        return book;
    }

    QTemporaryDir m_directory;
    int m_counter = 0;

private Q_SLOTS:
    void createsAFreshDatabaseAtTheLatestSchemaVersion()
    {
        const QString path = freshPath();
        OpenReport report;
        const auto opened = Database::open(configFor(path), &report);
        VERIFY_OK(opened);
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(report.createdNewFile);
        QCOMPARE(report.schemaVersionBefore, 0);
        QCOMPARE(report.schemaVersionAfter, Database::latestSchemaVersion());
        QCOMPARE(opened.value()->schemaVersion(), Database::latestSchemaVersion());
        QCOMPARE(opened.value()->filePath(), path);
        QVERIFY(Database::latestSchemaVersion() >= 1);
    }

    void usesWriteAheadLogForeignKeysAndNormalSynchronousByDefault()
    {
        const auto opened = Database::open(configFor(freshPath()));
        VERIFY_OK(opened);
        const Database &database = *opened.value();
        QCOMPARE(rawScalar(database, u"PRAGMA journal_mode"_s).toString(), u"wal"_s);
        QCOMPARE(rawScalar(database, u"PRAGMA foreign_keys"_s).toInt(), 1);
        constexpr int SynchronousNormal = 1; // ADR-028
        QCOMPARE(rawScalar(database, u"PRAGMA synchronous"_s).toInt(), SynchronousNormal);
        constexpr int TempStoreMemory = 2;
        QCOMPARE(rawScalar(database, u"PRAGMA temp_store"_s).toInt(), TempStoreMemory);
        QCOMPARE(rawScalar(database, u"PRAGMA busy_timeout"_s).toInt(), 5000);
    }

    void everyThreadGetsTheSamePragmas()
    {
        const auto database = temporaryDatabase(SynchronousMode::Full);
        int foreignKeys = 0;
        int synchronous = 0;
        std::thread worker([&] {
            foreignKeys = rawScalar(*database, u"PRAGMA foreign_keys"_s).toInt();
            synchronous = rawScalar(*database, u"PRAGMA synchronous"_s).toInt();
        });
        worker.join();
        QCOMPARE(foreignKeys, 1);
        QCOMPARE(synchronous, 2);
    }

    void keepsDataAcrossCloseAndReopen()
    {
        const QString path = freshPath();
        const BookId book = createDatabaseWithOneBook(path);

        OpenReport report;
        const auto reopened = Database::open(configFor(path), &report);
        VERIFY_OK(reopened);
        QVERIFY(!report.createdNewFile);
        QCOMPARE(report.schemaVersionBefore, Database::latestSchemaVersion());
        QCOMPARE(storedPosition(*reopened.value(), book), qint64(5000));
    }

    void reportsALocationThatCannotBeUsed()
    {
        // The "directory" of the database is a regular file.
        const QString blocker = m_directory.filePath(u"blocker"_s);
        QFile file(blocker);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();

        const auto opened = Database::open(configFor(blocker + u"/dogear.sqlite"_s));
        QVERIFY(!opened);
        QCOMPARE(opened.error().code, ErrorCode::Io);

        const auto unnamed = Database::open(DatabaseConfig{});
        QVERIFY(!unnamed);
        QCOMPARE(unnamed.error().code, ErrorCode::InvalidArgument);
    }

    void opensOneConnectionPerThreadAndClosesItWhenTheThreadEnds()
    {
        const auto database = temporaryDatabase();
        const BookId book = insertBareBook(*database);
        QCOMPARE(database->connectionCount(), 1);

        bool saved = false;
        int connectionsWhileRunning = 0;
        std::thread plainThread([&] {
            saved = savePosition(*database, book, 42).ok();
            connectionsWhileRunning = database->connectionCount();
        });
        plainThread.join();
        QVERIFY(saved);
        QCOMPARE(connectionsWhileRunning, 2);
        QCOMPARE(database->connectionCount(), 1);

        const std::unique_ptr<QThread> qtThread(QThread::create([&] {
            saved = savePosition(*database, book, 43).ok();
            connectionsWhileRunning = database->connectionCount();
        }));
        qtThread->start();
        QVERIFY(qtThread->wait());
        QVERIFY(saved);
        QCOMPARE(connectionsWhileRunning, 2);
        // QThread::wait() returns before the OS thread has run its
        // thread_local destructors, which is where the connection is
        // released; under load that lands a moment later.
        QTRY_COMPARE(database->connectionCount(), 1);
        QCOMPARE(storedPosition(*database, book), qint64(43));
    }

    void temporaryDatabaseRemovesItsFilesWhenDestroyed()
    {
        QString directory;
        {
            const auto database = temporaryDatabase();
            directory = QFileInfo(database->filePath()).absolutePath();
            QVERIFY(QFileInfo::exists(database->filePath()));
        }
        QVERIFY(!QFileInfo::exists(directory));
    }

    void commitsATransactionThatSucceeds()
    {
        const auto database = temporaryDatabase();
        const BookId book = insertBareBook(*database);
        const Result<void> done = database->transaction(
            [&]() -> Result<void> { return savePosition(*database, book, 100); });
        VERIFY_OK(done);
        QCOMPARE(storedPosition(*database, book), qint64(100));
    }

    void rollsBackATransactionThatFails()
    {
        const auto database = temporaryDatabase();
        const BookId book = insertBareBook(*database);
        const Result<void> done = database->transaction([&]() -> Result<void> {
            if (const Result<void> saved = savePosition(*database, book, 100); !saved)
                return saved;
            return makeError(ErrorCode::Cancelled, u"changed my mind"_s);
        });
        QVERIFY(!done);
        QCOMPARE(done.error().code, ErrorCode::Cancelled);
        QCOMPARE(storedPosition(*database, book), qint64(-1));
    }

    void transactionCanReturnAValue()
    {
        const auto database = temporaryDatabase();
        const Result<int> answer =
            database->transaction([]() -> Result<int> { return 42; }, TransactionMode::Read);
        VERIFY_OK(answer);
        QCOMPARE(answer.value(), 42);
    }

    void nestedTransactionRollsBackOnlyItsOwnWork()
    {
        const auto database = temporaryDatabase();
        const BookId outerBook = insertBareBook(*database, u"Outer"_s);
        const BookId innerBook = insertBareBook(*database, u"Inner"_s);

        const Result<void> done = database->transaction([&]() -> Result<void> {
            if (const Result<void> saved = savePosition(*database, outerBook, 1); !saved)
                return saved;
            const Result<void> inner = database->transaction([&]() -> Result<void> {
                if (const Result<void> saved = savePosition(*database, innerBook, 7); !saved)
                    return saved;
                return makeError(ErrorCode::Cancelled, u"inner work failed"_s);
            });
            if (inner)
                return makeError(ErrorCode::Unknown, u"inner transaction should have failed"_s);
            return savePosition(*database, outerBook, 2);
        });
        VERIFY_OK(done);
        QCOMPARE(storedPosition(*database, outerBook), qint64(2));
        QCOMPARE(storedPosition(*database, innerBook), qint64(-1));
    }

    void nothingNestedSurvivesWhenTheOuterTransactionRollsBack()
    {
        const auto database = temporaryDatabase();
        const BookId book = insertBareBook(*database);
        const Result<void> done = database->transaction([&]() -> Result<void> {
            const Result<void> inner = database->transaction(
                [&]() -> Result<void> { return savePosition(*database, book, 7); });
            if (!inner)
                return inner;
            return makeError(ErrorCode::Cancelled, u"outer work failed"_s);
        });
        QVERIFY(!done);
        QCOMPARE(storedPosition(*database, book), qint64(-1));
    }

    void refusesAWriteTransactionInsideAReadTransaction()
    {
        const auto database = temporaryDatabase();
        const Result<void> done = database->transaction(
            [&]() -> Result<void> {
                return database->transaction([]() -> Result<void> { return ok(); },
                                             TransactionMode::Write);
            },
            TransactionMode::Read);
        QVERIFY(!done);
        QCOMPARE(done.error().code, ErrorCode::InvalidArgument);
        // The connection is still usable afterwards.
        VERIFY_OK(database->transaction([]() -> Result<void> { return ok(); }));
    }

    void transactionGuardRollsBackUnlessCommitted()
    {
        const auto database = temporaryDatabase();
        const BookId book = insertBareBook(*database);
        {
            Transaction abandoned(*database);
            QVERIFY(abandoned.isActive());
            VERIFY_OK(savePosition(*database, book, 9));
        }
        QCOMPARE(storedPosition(*database, book), qint64(-1));
        {
            Transaction kept(*database);
            QVERIFY(kept.isActive());
            VERIFY_OK(savePosition(*database, book, 9));
            VERIFY_OK(kept.commit());
            QVERIFY(!kept.commit());
        }
        QCOMPARE(storedPosition(*database, book), qint64(9));
    }

    void healthyDatabasePassesEveryIntegrityCheck()
    {
        const auto database = temporaryDatabase();
        insertBareBook(*database);
        VERIFY_OK(database->checkIntegrity(IntegrityCheck::None));
        VERIFY_OK(database->checkIntegrity(IntegrityCheck::Quick));
        VERIFY_OK(database->checkIntegrity(IntegrityCheck::Full));
    }

    void fullIntegrityCheckReportsDanglingReferences()
    {
        const auto database = temporaryDatabase();
        VERIFY_OK(rawExec(*database, u"PRAGMA foreign_keys = OFF"_s));
        VERIFY_OK(rawExec(*database, u"INSERT INTO progress (book_id) VALUES (999)"_s));
        VERIFY_OK(rawExec(*database, u"PRAGMA foreign_keys = ON"_s));
        const Result<void> checked = database->checkIntegrity(IntegrityCheck::Full);
        QVERIFY(!checked);
        QCOMPARE(checked.error().code, ErrorCode::Corrupt);
    }

    void snapshotIsACompleteCopyThatOpensOnItsOwn()
    {
        const QString path = freshPath();
        const BookId book = createDatabaseWithOneBook(path);
        const QString snapshot = m_directory.filePath(u"backups/first.sqlite"_s);
        {
            const auto opened = Database::open(configFor(path));
            VERIFY_OK(opened);
            VERIFY_OK(opened.value()->snapshotTo(snapshot));
            // Later changes do not reach the copy.
            VERIFY_OK(savePosition(*opened.value(), book, 9999));
        }
        QVERIFY(QFileInfo::exists(snapshot));
        QVERIFY(!QFileInfo::exists(snapshot + u".partial"_s));

        OpenReport report;
        const auto copy = Database::open(configFor(snapshot), &report);
        VERIFY_OK(copy);
        QVERIFY(!report.createdNewFile);
        QCOMPARE(report.schemaVersionBefore, Database::latestSchemaVersion());
        QCOMPARE(storedPosition(*copy.value(), book), qint64(5000));
        VERIFY_OK(copy.value()->checkIntegrity(IntegrityCheck::Full));
    }

    void snapshotNeverOverwritesAndNeverRunsInsideATransaction()
    {
        const auto database = temporaryDatabase();
        const QString snapshot = m_directory.filePath(u"backups/second.sqlite"_s);
        VERIFY_OK(database->snapshotTo(snapshot));
        const QByteArray before = fileDigest(snapshot);

        const Result<void> again = database->snapshotTo(snapshot);
        QVERIFY(!again);
        QCOMPARE(again.error().code, ErrorCode::Conflict);
        QCOMPARE(fileDigest(snapshot), before);

        const Result<void> nested = database->transaction([&]() -> Result<void> {
            return database->snapshotTo(m_directory.filePath(u"backups/third.sqlite"_s));
        });
        QVERIFY(!nested);
        QCOMPARE(nested.error().code, ErrorCode::InvalidArgument);
    }

    void checkpointEmptiesTheWriteAheadLog()
    {
        const QString path = freshPath();
        const auto opened = Database::open(configFor(path));
        VERIFY_OK(opened);
        const BookId book = insertBareBook(*opened.value());
        VERIFY_OK(savePosition(*opened.value(), book, 1));
        QVERIFY(QFileInfo(path + u"-wal"_s).size() > 0);
        VERIFY_OK(opened.value()->checkpoint());
        QCOMPARE(QFileInfo(path + u"-wal"_s).size(), qint64(0));
        QCOMPARE(storedPosition(*opened.value(), book), qint64(1));
    }

    void fileThatIsNotADatabaseIsPreservedAndReported()
    {
        const QString path = freshPath();
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile garbage(path);
        QVERIFY(garbage.open(QIODevice::WriteOnly));
        garbage.write(QByteArray(8192, 'Z'));
        garbage.close();
        const QByteArray original = fileDigest(path);

        OpenReport report;
        const auto opened = Database::open(configFor(path), &report);
        QVERIFY(!opened);
        QCOMPARE(opened.error().code, ErrorCode::Corrupt);
        QVERIFY(!report.quarantinedPath.isEmpty());
        QVERIFY(!QFileInfo::exists(path));
        QCOMPARE(fileDigest(report.quarantinedPath), original);

        // The app can now start over; the damaged file stays where it was put.
        OpenReport second;
        const auto fresh = Database::open(configFor(path), &second);
        VERIFY_OK(fresh);
        QVERIFY(second.createdNewFile);
        QCOMPARE(fileDigest(report.quarantinedPath), original);
    }

    void damagedDatabaseIsPreservedAndReported()
    {
        const QString path = freshPath();
        createDatabaseWithOneBook(path);
        QVERIFY(!QFileInfo::exists(path + u"-wal"_s));

        // Overwrite a run of pages after the header page.
        constexpr qint64 PageSizeBytes = 4096;
        constexpr int DamagedPages = 12;
        QFile file(path);
        QVERIFY(file.size() > PageSizeBytes * (DamagedPages + 1));
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.seek(PageSizeBytes));
        file.write(QByteArray(PageSizeBytes * DamagedPages, '\xA5'));
        file.close();
        const QByteArray damaged = fileDigest(path);

        OpenReport report;
        const auto opened = Database::open(configFor(path), &report);
        QVERIFY(!opened);
        QCOMPARE(opened.error().code, ErrorCode::Corrupt);
        QVERIFY(QFileInfo::exists(report.quarantinedPath));
        QVERIFY(!QFileInfo::exists(path));
        QCOMPARE(fileDigest(report.quarantinedPath), damaged);
        // The message names the preserved file but not its directory.
        QVERIFY(opened.error().message.contains(QFileInfo(report.quarantinedPath).fileName()));
        QVERIFY(!opened.error().message.contains(m_directory.path()));
    }

    void foreignSqliteDatabaseIsNotAdopted()
    {
        const QString path = freshPath();
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        {
            QSqlDatabase other = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"foreign"_s);
            other.setDatabaseName(path);
            QVERIFY(other.open());
            QSqlQuery query(other);
            QVERIFY(query.exec(u"CREATE TABLE notes (body TEXT)"_s));
            QVERIFY(query.exec(u"INSERT INTO notes VALUES ('not ours')"_s));
        }
        QSqlDatabase::removeDatabase(u"foreign"_s);
        const QByteArray original = fileDigest(path);

        OpenReport report;
        const auto opened = Database::open(configFor(path), &report);
        QVERIFY(!opened);
        QCOMPARE(opened.error().code, ErrorCode::Corrupt);
        QCOMPARE(fileDigest(report.quarantinedPath), original);
    }

    void reportsTheSchemaVersionStoredInAFile()
    {
        const QString path = freshPath();
        createDatabaseWithOneBook(path);
        const Result<int> version = Database::schemaVersionOfFile(path);
        VERIFY_OK(version);
        QCOMPARE(version.value(), Database::latestSchemaVersion());

        const Result<int> missing = Database::schemaVersionOfFile(path + u".nope"_s);
        QVERIFY(!missing);
        QCOMPARE(missing.error().code, ErrorCode::NotFound);
    }
};

QTEST_GUILESS_MAIN(TestDatabase)
#include "tst_database.moc"
