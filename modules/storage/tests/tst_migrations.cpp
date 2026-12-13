// SPDX-License-Identifier: GPL-3.0-or-later
//
// Migration bookkeeping, and the harness for testing future migrations.
//
// When you add migration N:
//  1. add a row to upgradingFromAnOlderVersionGivesTheLatestSchema_data()
//     (the loop already does this) and make sure it still passes: it proves
//     that old database + migrations == fresh database;
//  2. copy dataSurvivesAFutureMigration(), open at version N-1 with
//     openAtVersion(), write rows through the repositories or rawExec(),
//     reopen normally and assert on what the migration should have produced.
#include "TestSupport.h"

#include "Codes.h"
#include "DatabaseAccess.h"

#include <dogear/storage/ProgressRepository.h>

#include <QDir>
#include <QTemporaryDir>

#include <vector>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;
using detail::DatabaseAccess;
using detail::Migration;

namespace {

Result<void> addShelfTable(detail::Session &session)
{
    const auto done = session.execute(u"CREATE TABLE shelves (id INTEGER PRIMARY KEY, name TEXT)"_s,
                                      {}, "test migration"_L1, detail::StatementCache::Transient);
    return done ? ok() : Result<void>(done.error());
}

Result<void> addColumnThenFail(detail::Session &session)
{
    const auto done = session.execute(u"ALTER TABLE books ADD COLUMN rating INTEGER"_s, {},
                                      "test migration"_L1, detail::StatementCache::Transient);
    if (!done)
        return done.error();
    return makeError(ErrorCode::Database, u"deliberate failure"_s);
}

Result<void> orphanAProgressRow(detail::Session &session)
{
    const auto done = session.execute(u"INSERT INTO progress (book_id) VALUES (424242)"_s, {},
                                      "test migration"_L1, detail::StatementCache::Transient);
    return done ? ok() : Result<void>(done.error());
}

/// The built-in migrations up to and including @p version.
std::vector<Migration> planUpTo(int version)
{
    std::vector<Migration> plan;
    for (const Migration &migration : detail::builtInMigrations()) {
        if (migration.version <= version)
            plan.push_back(migration);
    }
    return plan;
}

/// The built-in migrations followed by @p extra, numbered consecutively.
std::vector<Migration> planWith(std::vector<Migration> extra)
{
    std::vector<Migration> plan = planUpTo(Database::latestSchemaVersion());
    for (Migration &migration : extra) {
        migration.version = plan.back().version + 1;
        plan.push_back(migration);
    }
    return plan;
}

DatabaseConfig configFor(const QString &path)
{
    DatabaseConfig config;
    config.filePath = path;
    return config;
}

/// Every schema object with its SQL, in a stable order.
QStringList schemaOf(const Database &database)
{
    QStringList objects;
    const Result<void> read = detail::withSession(database, [&](detail::Session &session) {
        return session.query(
            u"SELECT type, name, sql FROM sqlite_master WHERE name NOT LIKE 'sqlite_%' "
            u"ORDER BY type, name"_s,
            {}, "read schema"_L1,
            [&](const detail::Row &row) {
                objects.append(row.text(0) + u' ' + row.text(1) + u": "_s
                               + row.text(2).simplified());
            },
            detail::StatementCache::Transient);
    });
    if (!read)
        qFatal("could not read schema: %s", qPrintable(read.error().message));
    return objects;
}

bool hasTable(const Database &database, const QString &name)
{
    return rawScalar(database,
                     u"SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = ?"_s,
                     {name})
               .toInt()
        == 1;
}

} // namespace

class TestMigrations : public QObject
{
    Q_OBJECT

private:
    QString freshPath() { return m_directory.filePath(u"db-%1/dogear.sqlite"_s.arg(++m_counter)); }

    /// A closed database file at exactly @p version, as an older app left it.
    void createAtVersion(const QString &path, int version)
    {
        const std::vector<Migration> plan = planUpTo(version);
        const auto opened = DatabaseAccess::open(configFor(path), plan, nullptr);
        if (!opened || opened.value()->schemaVersion() != version)
            qFatal("could not create a version %d database", version);
    }

    QTemporaryDir m_directory;
    int m_counter = 0;

private Q_SLOTS:
    void migrationsAreNumberedConsecutivelyFromOne()
    {
        int expected = 1;
        for (const Migration &migration : detail::builtInMigrations()) {
            QCOMPARE(migration.version, expected++);
            QVERIFY(migration.apply != nullptr);
            QVERIFY(!migration.description.isEmpty());
        }
        QCOMPARE(Database::latestSchemaVersion(), expected - 1);
    }

    void freshDatabaseHasEveryTableAndIsStampedAsOurs()
    {
        const auto database = temporaryDatabase();
        const QStringList tables = {
            u"library_roots"_s,
            u"books"_s,
            u"tracks"_s,
            u"chapters"_s,
            u"people"_s,
            u"person_aliases"_s,
            u"book_contributors"_s,
            u"series"_s,
            u"book_series"_s,
            u"tags"_s,
            u"book_tags"_s,
            u"book_external_ids"_s,
            u"person_external_ids"_s,
            u"series_external_ids"_s,
            u"book_links"_s,
            u"person_links"_s,
            u"series_links"_s,
            u"book_field_provenance"_s,
            u"progress"_s,
            u"bookmarks"_s,
            u"listening_events"_s,
            u"app_state"_s,
        };
        for (const QString &table : tables)
            QVERIFY2(hasTable(*database, table), qPrintable(table));
        QCOMPARE(rawScalar(*database, u"PRAGMA user_version"_s).toInt(),
                 Database::latestSchemaVersion());
        QCOMPARE(rawScalar(*database, u"PRAGMA application_id"_s).toInt(), detail::ApplicationId);
        VERIFY_OK(database->checkIntegrity(IntegrityCheck::Full));
    }

    void upgradingFromAnOlderVersionGivesTheLatestSchema_data()
    {
        QTest::addColumn<int>("startVersion");
        for (int version = 0; version < Database::latestSchemaVersion(); ++version)
            QTest::addRow("from version %d", version) << version;
    }

    void upgradingFromAnOlderVersionGivesTheLatestSchema()
    {
        QFETCH(int, startVersion);
        const QString path = freshPath();
        if (startVersion > 0)
            createAtVersion(path, startVersion);

        OpenReport report;
        const auto upgraded = Database::open(configFor(path), &report);
        VERIFY_OK(upgraded);
        QCOMPARE(report.schemaVersionBefore, startVersion);
        QCOMPARE(report.schemaVersionAfter, Database::latestSchemaVersion());
        QCOMPARE(schemaOf(*upgraded.value()), schemaOf(*temporaryDatabase()));
        VERIFY_OK(upgraded.value()->checkIntegrity(IntegrityCheck::Full));
    }

    void dataSurvivesAFutureMigration()
    {
        const QString path = freshPath();
        BookId book;
        {
            const auto opened = Database::open(configFor(path));
            VERIFY_OK(opened);
            book = insertBareBook(*opened.value());
            Progress progress;
            progress.bookId = book;
            progress.positionMs = 777;
            VERIFY_OK(ProgressRepository(*opened.value()).save(progress));
        }

        const std::vector<Migration> plan =
            planWith({Migration{0, "add shelves"_L1, &addShelfTable, false}});
        OpenReport report;
        const auto upgraded = DatabaseAccess::open(configFor(path), plan, &report);
        VERIFY_OK(upgraded);
        QCOMPARE(report.schemaVersionBefore, Database::latestSchemaVersion());
        QCOMPARE(report.schemaVersionAfter, Database::latestSchemaVersion() + 1);
        QCOMPARE(upgraded.value()->schemaVersion(), Database::latestSchemaVersion() + 1);
        QVERIFY(hasTable(*upgraded.value(), u"shelves"_s));

        const auto loaded = ProgressRepository(*upgraded.value()).load(book);
        VERIFY_OK(loaded);
        QVERIFY(loaded.value().has_value());
        QCOMPARE(loaded.value()->positionMs, qint64(777));
    }

    void failedMigrationLeavesTheDatabaseAtThePreviousVersion()
    {
        const QString path = freshPath();
        createAtVersion(path, Database::latestSchemaVersion());

        const std::vector<Migration> plan =
            planWith({Migration{0, "add shelves"_L1, &addShelfTable, false},
                      Migration{0, "half done"_L1, &addColumnThenFail, false}});
        OpenReport report;
        const auto failed = DatabaseAccess::open(configFor(path), plan, &report);
        QVERIFY(!failed);
        QCOMPARE(failed.error().code, ErrorCode::Database);
        QVERIFY(report.quarantinedPath.isEmpty());

        // The first new migration stuck, the failing one left no trace, and
        // the file is still a healthy database at the version in between.
        const std::vector<Migration> upToShelves =
            planWith({Migration{0, "add shelves"_L1, &addShelfTable, false}});
        const auto reopened = DatabaseAccess::open(configFor(path), upToShelves, &report);
        VERIFY_OK(reopened);
        QCOMPARE(report.schemaVersionBefore, Database::latestSchemaVersion() + 1);
        QVERIFY(hasTable(*reopened.value(), u"shelves"_s));
        QCOMPARE(
            rawScalar(*reopened.value(),
                      u"SELECT COUNT(*) FROM pragma_table_info('books') WHERE name = 'rating'"_s)
                .toInt(),
            0);
        VERIFY_OK(reopened.value()->checkIntegrity(IntegrityCheck::Full));
    }

    void migrationThatLeavesDanglingReferencesIsRolledBack()
    {
        const QString path = freshPath();
        createAtVersion(path, Database::latestSchemaVersion());

        const std::vector<Migration> plan =
            planWith({Migration{0, "orphan a row"_L1, &orphanAProgressRow, true}});
        const auto failed = DatabaseAccess::open(configFor(path), plan, nullptr);
        QVERIFY(!failed);

        const auto reopened = Database::open(configFor(path));
        VERIFY_OK(reopened);
        QCOMPARE(rawScalar(*reopened.value(), u"SELECT COUNT(*) FROM progress"_s).toInt(), 0);
        // Enforcement is back on after the bracketed migration.
        QCOMPARE(rawScalar(*reopened.value(), u"PRAGMA foreign_keys"_s).toInt(), 1);
    }

    void refusesADatabaseFromANewerAppAndLeavesItUntouched()
    {
        const QString path = freshPath();
        {
            const std::vector<Migration> newerApp =
                planWith({Migration{0, "from the future"_L1, &addShelfTable, false}});
            const auto opened = DatabaseAccess::open(configFor(path), newerApp, nullptr);
            VERIFY_OK(opened);
        }
        const QByteArray before = fileDigest(path);
        const QStringList filesBefore = QFileInfo(path).dir().entryList(QDir::Files);

        OpenReport report;
        const auto refused = Database::open(configFor(path), &report);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code, ErrorCode::Unsupported);
        QCOMPARE(report.schemaVersionBefore, Database::latestSchemaVersion() + 1);
        QVERIFY(report.quarantinedPath.isEmpty());
        QCOMPARE(fileDigest(path), before);
        QCOMPARE(QFileInfo(path).dir().entryList(QDir::Files), filesBefore);
    }

    void snapshotsTheOldDatabaseBeforeMigratingWhenAsked()
    {
        const QString path = freshPath();
        createAtVersion(path, Database::latestSchemaVersion());

        DatabaseConfig config = configFor(path);
        config.preMigrationSnapshotDirectory = m_directory.filePath(u"pre-migration"_s);
        const std::vector<Migration> plan =
            planWith({Migration{0, "add shelves"_L1, &addShelfTable, false}});
        OpenReport report;
        auto upgraded = DatabaseAccess::open(config, plan, &report);
        VERIFY_OK(upgraded);
        QVERIFY(QFileInfo::exists(report.preMigrationSnapshotPath));
        QVERIFY(report.preMigrationSnapshotPath.startsWith(config.preMigrationSnapshotDirectory));

        // The snapshot is the database as it was: old version, no new table.
        const Result<int> snapshotVersion =
            Database::schemaVersionOfFile(report.preMigrationSnapshotPath);
        VERIFY_OK(snapshotVersion);
        QCOMPARE(snapshotVersion.value(), Database::latestSchemaVersion());

        // Nothing to migrate, nothing to snapshot.
        OpenReport second;
        upgraded.value().reset();
        VERIFY_OK(DatabaseAccess::open(config, plan, &second));
        QVERIFY(second.preMigrationSnapshotPath.isEmpty());
    }

    void storedEnumCodesAreStableAndRoundTrip()
    {
        using namespace dogear::storage::detail;
        // Pinned: these numbers are in users' databases.
        QCOMPARE(toCode(ReadingStatus::NotStarted), 0);
        QCOMPARE(toCode(ReadingStatus::InProgress), 1);
        QCOMPARE(toCode(ReadingStatus::Finished), 2);
        QCOMPARE(toCode(Availability::Present), 0);
        QCOMPARE(toCode(Availability::Missing), 1);
        QCOMPARE(toCode(BookSourceKind::Stream), 3);
        QCOMPARE(toCode(MetadataSource::User), 0);
        QCOMPARE(toCode(MetadataSource::Inferred), 6);
        QCOMPARE(toCode(ListeningEventKind::Played), 0);
        QCOMPARE(toCode(ListeningEventKind::MarkedUnfinished), 5);
        QCOMPARE(toCode(ContributorRole::Narrator), 1);
        QCOMPARE(toCode(TagKind::Custom), 4);
        QCOMPARE(toCode(LinkKind::Other), 14);

        for (const LinkKind kind : AllLinkKinds)
            QCOMPARE(linkKindFromCode(toCode(kind)), kind);
        for (const TagKind kind : AllTagKinds)
            QCOMPARE(tagKindFromCode(toCode(kind)), kind);
        for (const ContributorRole role : AllContributorRoles)
            QCOMPARE(contributorRoleFromCode(toCode(role)), role);
        for (const CoverSource source : AllCoverSources)
            QCOMPARE(coverSourceFromCode(toCode(source)), source);
        for (const BookSourceKind kind : AllBookSourceKinds)
            QCOMPARE(bookSourceKindFromCode(toCode(kind)), kind);
        for (const Availability availability : AllAvailabilities)
            QCOMPARE(availabilityFromCode(toCode(availability)), availability);
        for (const ChapterSource source : AllChapterSources)
            QCOMPARE(chapterSourceFromCode(toCode(source)), source);
        for (const MetadataSource source : AllMetadataSources)
            QCOMPARE(metadataSourceFromCode(toCode(source)), source);
        for (const ReadingStatus status : AllReadingStatuses)
            QCOMPARE(readingStatusFromCode(toCode(status)), status);
        for (const BookmarkKind kind : AllBookmarkKinds)
            QCOMPARE(bookmarkKindFromCode(toCode(kind)), kind);
        for (const ListeningEventKind kind : AllListeningEventKinds)
            QCOMPARE(listeningEventKindFromCode(toCode(kind)), kind);

        // Codes from a newer app degrade to a safe value instead of failing.
        QCOMPARE(readingStatusFromCode(99), ReadingStatus::InProgress);
        QCOMPARE(availabilityFromCode(99), Availability::Missing);
        QCOMPARE(linkKindFromCode(99), LinkKind::Other);
    }
};

QTEST_GUILESS_MAIN(TestMigrations)
#include "tst_migrations.moc"
