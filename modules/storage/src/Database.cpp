// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/Database.h>

#include "DatabaseAccess.h"
#include "Session.h"
#include "Try.h"

#include <dogear/storage/Logging.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QVersionNumber>

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;
using detail::SessionPool;
using detail::StatementCache;

class Database::Impl
{
public:
    // Declared first so it is destroyed last, after every connection is closed.
    std::unique_ptr<QTemporaryDir> temporaryDirectory;
    std::shared_ptr<SessionPool> pool;
    QString filePath;
    int schemaVersion = 0;
};

namespace {

// Upsert (3.24) and VACUUM INTO (3.27) are the newest features relied on.
const QVersionNumber MinimumSqliteVersion(3, 27, 0);
constexpr int ReportedProblemLimit = 20;

struct FileState {
    int userVersion = 0;
    int applicationId = 0;
    bool hasSchema = false;
};

Result<FileState> inspect(Session &session)
{
    // The first statements that read the file: garbage surfaces here as Corrupt.
    const Result<QVariant> version = session.scalar(
        u"PRAGMA user_version"_s, {}, "read schema version"_L1, StatementCache::Transient);
    if (!version)
        return version.error();
    const Result<QVariant> applicationId = session.scalar(
        u"PRAGMA application_id"_s, {}, "read application id"_L1, StatementCache::Transient);
    if (!applicationId)
        return applicationId.error();
    const Result<QVariant> objects = session.scalar(u"SELECT COUNT(*) FROM sqlite_master"_s, {},
                                                    "read schema"_L1, StatementCache::Transient);
    if (!objects)
        return objects.error();
    return FileState{version.value().toInt(), applicationId.value().toInt(),
                     objects.value().toInt() > 0};
}

Result<void> requireSupportedEngine(Session &session)
{
    const Result<QVariant> reported = session.scalar(
        u"SELECT sqlite_version()"_s, {}, "read SQLite version"_L1, StatementCache::Transient);
    if (!reported)
        return reported.error();
    const QVersionNumber version = QVersionNumber::fromString(reported.value().toString());
    if (version < MinimumSqliteVersion) {
        return makeError(ErrorCode::Unsupported,
                         u"SQLite %1 is too old; %2 or newer is required"_s.arg(
                             version.toString(), MinimumSqliteVersion.toString()));
    }
    return ok();
}

void enableWriteAheadLog(Session &session)
{
    const Result<QVariant> mode = session.scalar(
        u"PRAGMA journal_mode = WAL"_s, {}, "enable write-ahead log"_L1, StatementCache::Transient);
    // Some file systems cannot host the shared-memory file. The rollback
    // journal is just as safe, only slower and with readers blocking writers.
    if (!mode || mode.value().toString().compare("wal"_L1, Qt::CaseInsensitive) != 0)
        qCWarning(lcStorage) << "write-ahead logging is unavailable; using the rollback journal";
}

Result<void> runIntegrityCheck(Session &session, IntegrityCheck level)
{
    if (level == IntegrityCheck::None)
        return ok();

    const QString pragma = level == IntegrityCheck::Quick ? u"PRAGMA quick_check(%1)"_s
                                                          : u"PRAGMA integrity_check(%1)"_s;
    int problems = 0;
    bool healthy = false;
    DOGEAR_TRY(session.query(
        pragma.arg(ReportedProblemLimit), {}, "check database integrity"_L1,
        [&](const Row &row) {
            if (row.text(0) == "ok"_L1)
                healthy = true;
            else
                ++problems;
        },
        StatementCache::Transient));
    if (!healthy || problems > 0) {
        return makeError(ErrorCode::Corrupt,
                         u"database integrity check found %1 problem(s)"_s.arg(problems));
    }

    if (level == IntegrityCheck::Full) {
        int dangling = 0;
        DOGEAR_TRY(session.query(
            u"PRAGMA foreign_key_check"_s, {}, "check foreign keys"_L1,
            [&](const Row &) { ++dangling; }, StatementCache::Transient));
        if (dangling > 0) {
            return makeError(ErrorCode::Corrupt,
                             u"database has %1 dangling reference(s)"_s.arg(dangling));
        }
    }
    return ok();
}

QString utcStamp()
{
    return QDateTime::currentDateTimeUtc().toString(u"yyyyMMdd'T'HHmmss'Z'"_s);
}

/// First of @p base, @p base-2, @p base-3 ... that does not exist yet.
QString unusedPath(const QString &base)
{
    QString candidate = base;
    for (int attempt = 2; QFileInfo::exists(candidate); ++attempt)
        candidate = u"%1-%2"_s.arg(base).arg(attempt);
    return candidate;
}

/// Moves an unreadable database out of the way, together with its
/// write-ahead log, so that nothing of the user's history is destroyed and
/// the next open() can start afresh. All connections must be closed.
Error quarantine(const QString &filePath, const Error &cause, OpenReport &report)
{
    const QString target = unusedPath(u"%1.corrupt-%2"_s.arg(filePath, utcStamp()));
    if (!QFile::rename(filePath, target)) {
        return makeError(
            ErrorCode::Corrupt,
            u"%1; the damaged file could not be moved aside and was left in place"_s.arg(
                cause.message));
    }
    for (const QLatin1StringView suffix : {"-wal"_L1, "-shm"_L1}) {
        if (QFileInfo::exists(filePath + suffix))
            QFile::rename(filePath + suffix, target + suffix);
    }
    report.quarantinedPath = target;
    qCWarning(lcStorage) << "database was unreadable and has been preserved as"
                         << QFileInfo(target).fileName();
    return makeError(ErrorCode::Corrupt,
                     u"%1; the damaged file was preserved as %2"_s.arg(
                         cause.message, QFileInfo(target).fileName()));
}

Result<void> verifySnapshot(const QString &filePath, int expectedVersion)
{
    return detail::withScratchConnection(
        filePath, "verify snapshot"_L1, [&](QSqlDatabase &connection) -> Result<void> {
            QSqlQuery query(connection);
            query.setForwardOnly(true);
            if (!query.exec(u"PRAGMA quick_check(1)"_s) || !query.next())
                return detail::mapSqlError(query.lastError(), "verify snapshot"_L1);
            if (query.value(0).toString() != "ok"_L1)
                return makeError(ErrorCode::Corrupt, u"the snapshot failed verification"_s);
            if (!query.exec(u"PRAGMA user_version"_s) || !query.next())
                return detail::mapSqlError(query.lastError(), "verify snapshot"_L1);
            if (query.value(0).toInt() != expectedVersion)
                return makeError(ErrorCode::Corrupt, u"the snapshot failed verification"_s);
            return ok();
        });
}

Result<void> writeSnapshot(Session &session, const QString &targetFilePath)
{
    if (targetFilePath.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"no snapshot target given"_s);
    if (session.transactionDepth() > 0) {
        return makeError(ErrorCode::InvalidArgument,
                         u"a snapshot cannot be taken inside a transaction"_s);
    }
    if (QFileInfo::exists(targetFilePath))
        return makeError(ErrorCode::Conflict, u"the snapshot target already exists"_s);
    if (!QDir().mkpath(QFileInfo(targetFilePath).absolutePath()))
        return makeError(ErrorCode::Io, u"the snapshot directory could not be created"_s);

    const Result<QVariant> version = session.scalar(
        u"PRAGMA user_version"_s, {}, "read schema version"_L1, StatementCache::Transient);
    if (!version)
        return version.error();

    // Written under a temporary name so a half-written or unverified copy is
    // never mistaken for a backup.
    const QString partial = targetFilePath + u".partial"_s;
    QFile::remove(partial);
    Result<void> written = ok();
    if (const auto copied = session.execute(u"VACUUM INTO ?"_s, {partial}, "write snapshot"_L1,
                                            StatementCache::Transient);
        !copied) {
        written = copied.error();
    }
    if (written)
        written = verifySnapshot(partial, version.value().toInt());
    if (written && !QFile::rename(partial, targetFilePath))
        written = makeError(ErrorCode::Io, u"the snapshot could not be moved into place"_s);
    if (!written)
        QFile::remove(partial);
    return written;
}

Result<void> snapshotBeforeMigrating(Session &session, const DatabaseConfig &config,
                                     int currentVersion, OpenReport &report)
{
    const QFileInfo database(config.filePath);
    const QString target = unusedPath(u"%1/%2.v%3.%4.sqlite"_s.arg(
        config.preMigrationSnapshotDirectory, database.completeBaseName(),
        QString::number(currentVersion), utcStamp()));
    DOGEAR_TRY(writeSnapshot(session, target));
    report.preMigrationSnapshotPath = target;
    return ok();
}

/// Everything open() does to the file once a connection exists. Returns the
/// schema version the database ends up at.
Result<int> bringUpToDate(Session &session, const DatabaseConfig &config,
                          std::span<const detail::Migration> plan, bool existed, OpenReport &report)
{
    const Result<FileState> inspected = inspect(session);
    if (!inspected)
        return inspected.error();
    const FileState state = inspected.value();
    report.schemaVersionBefore = state.userVersion;
    report.schemaVersionAfter = state.userVersion;

    const int latest = detail::latestVersion(plan);
    if (state.userVersion > latest) {
        // Checked before anything is written: a newer Dogear's data stays
        // exactly as it is.
        return makeError(ErrorCode::Unsupported,
                         u"the database has schema version %1 but this version of the app "
                         u"only understands up to %2"_s.arg(state.userVersion)
                             .arg(latest));
    }
    const bool foreign =
        state.userVersion == 0 ? state.hasSchema : state.applicationId != detail::ApplicationId;
    if (foreign)
        return makeError(ErrorCode::Corrupt, u"the file is not a Dogear database"_s);

    DOGEAR_TRY(requireSupportedEngine(session));
    enableWriteAheadLog(session);
    if (existed)
        DOGEAR_TRY(runIntegrityCheck(session, config.startupCheck));

    const bool migrationPending = state.userVersion < latest;
    if (migrationPending && state.userVersion > 0
        && !config.preMigrationSnapshotDirectory.isEmpty()) {
        DOGEAR_TRY(snapshotBeforeMigrating(session, config, state.userVersion, report));
    }

    const Result<int> migrated = detail::applyMigrations(session, plan, state.userVersion);
    if (!migrated)
        return migrated.error();
    report.schemaVersionAfter = migrated.value();
    return migrated;
}

} // namespace

// ---------------------------------------------------------------------------
// Opening
// ---------------------------------------------------------------------------

namespace detail {

const std::shared_ptr<SessionPool> &DatabaseAccess::pool(const Database &database)
{
    return database.m_impl->pool;
}

Result<std::unique_ptr<Database>> DatabaseAccess::open(const DatabaseConfig &config,
                                                       std::span<const Migration> plan,
                                                       OpenReport *report)
{
    OpenReport unused;
    OpenReport &out = report != nullptr ? *report : unused;
    out = OpenReport{};

    if (config.filePath.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"no database file given"_s);
    const QFileInfo file(config.filePath);
    if (!QDir().mkpath(file.absolutePath()))
        return makeError(ErrorCode::Io, u"the database directory could not be created"_s);
    const bool existed = file.exists() && file.size() > 0;
    out.createdNewFile = !existed;

    auto pool = std::make_shared<SessionPool>(ConnectionSettings{
        config.filePath, config.synchronous, config.busyTimeoutMs, config.slowQueryThresholdMs});
    const Result<Session *> session = SessionPool::sessionForCurrentThread(pool);
    const Result<int> version = session
        ? bringUpToDate(*session.value(), config, plan, existed, out)
        : Result<int>(session.error());
    if (!version) {
        const Error error = version.error();
        pool->closeAll();
        if (error.code == ErrorCode::Corrupt && existed)
            return quarantine(config.filePath, error, out);
        return error;
    }

    auto impl = std::make_unique<Database::Impl>();
    impl->pool = std::move(pool);
    impl->filePath = config.filePath;
    impl->schemaVersion = version.value();
    return Result<std::unique_ptr<Database>>(
        std::unique_ptr<Database>(new Database(std::move(impl))));
}

Result<std::unique_ptr<Database>> DatabaseAccess::openTemporary(SynchronousMode synchronous,
                                                                std::span<const Migration> plan)
{
    auto directory = std::make_unique<QTemporaryDir>();
    if (!directory->isValid())
        return makeError(ErrorCode::Io, u"no temporary directory available"_s);

    DatabaseConfig config;
    config.filePath = directory->filePath(u"dogear.sqlite"_s);
    config.synchronous = synchronous;
    Result<std::unique_ptr<Database>> opened = open(config, plan, nullptr);
    if (opened)
        opened.value()->m_impl->temporaryDirectory = std::move(directory);
    return opened;
}

} // namespace detail

Result<std::unique_ptr<Database>> Database::open(const DatabaseConfig &config, OpenReport *report)
{
    return detail::DatabaseAccess::open(config, detail::builtInMigrations(), report);
}

Result<std::unique_ptr<Database>> Database::openTemporary(SynchronousMode synchronous)
{
    return detail::DatabaseAccess::openTemporary(synchronous, detail::builtInMigrations());
}

int Database::latestSchemaVersion()
{
    return detail::latestVersion(detail::builtInMigrations());
}

Result<int> Database::schemaVersionOfFile(const QString &filePath)
{
    if (!QFileInfo::exists(filePath))
        return makeError(ErrorCode::NotFound, u"there is no database file"_s);

    int version = 0;
    DOGEAR_TRY(detail::withScratchConnection(
        filePath, "read schema version"_L1, [&](QSqlDatabase &connection) -> Result<void> {
            QSqlQuery query(connection);
            query.setForwardOnly(true);
            if (!query.exec(u"PRAGMA user_version"_s) || !query.next())
                return detail::mapSqlError(query.lastError(), "read schema version"_L1);
            version = query.value(0).toInt();
            return ok();
        }));
    return version;
}

Database::Database(std::unique_ptr<Impl> impl)
    : m_impl(std::move(impl))
{
}

Database::~Database()
{
    // Closes the connections of every thread, including ones that are still
    // alive but idle; the temporary directory (if any) goes afterwards.
    m_impl->pool->closeAll();
}

QString Database::filePath() const
{
    return m_impl->filePath;
}

int Database::schemaVersion() const
{
    return m_impl->schemaVersion;
}

int Database::connectionCount() const
{
    return m_impl->pool->sessionCount();
}

Result<void> Database::checkIntegrity(IntegrityCheck level) const
{
    return detail::withSession(*this,
                               [&](Session &session) { return runIntegrityCheck(session, level); });
}

Result<void> Database::snapshotTo(const QString &targetFilePath) const
{
    return detail::withSession(
        *this, [&](Session &session) { return writeSnapshot(session, targetFilePath); });
}

Result<void> Database::checkpoint() const
{
    return detail::withSession(*this, [](Session &session) -> Result<void> {
        bool blocked = false;
        DOGEAR_TRY(session.query(
            u"PRAGMA wal_checkpoint(TRUNCATE)"_s, {}, "checkpoint"_L1,
            [&](const Row &row) { blocked = row.integer(0) != 0; }, StatementCache::Transient));
        if (blocked) {
            return makeError(ErrorCode::Database,
                             u"the checkpoint could not finish while the database was in use"_s);
        }
        return ok();
    });
}

} // namespace dogear::storage
