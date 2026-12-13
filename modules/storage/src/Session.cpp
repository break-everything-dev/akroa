// SPDX-License-Identifier: MIT
#include "Session.h"

#include "DatabaseAccess.h"
#include "Try.h"

#include <dogear/storage/Logging.h>

#include <QElapsedTimer>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <vector>

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

namespace {

// SQLite result codes. They are part of SQLite's stable interface; sqlite3.h
// is not included because Qt may bundle its own copy of the library. The
// driver reports extended codes: the primary code is the low byte.
constexpr int PrimaryCodeMask = 0xff;
constexpr int SqlitePermission = 3;
constexpr int SqliteReadOnly = 8;
constexpr int SqliteIoError = 10;
constexpr int SqliteCorrupt = 11;
constexpr int SqliteFull = 13;
constexpr int SqliteCantOpen = 14;
constexpr int SqliteConstraint = 19;
constexpr int SqliteNotADatabase = 26;
constexpr int SqliteConstraintForeignKey = 787;

constexpr qint64 JournalSizeLimitBytes = 8 * 1024 * 1024;
constexpr int PageCacheKibibytes = 8 * 1024;
constexpr int LoggedSqlLength = 240;

ErrorCode codeFor(int extendedCode)
{
    if (extendedCode == SqliteConstraintForeignKey)
        return ErrorCode::NotFound; // the row this one refers to does not exist
    switch (extendedCode & PrimaryCodeMask) {
    case SqliteCorrupt:
    case SqliteNotADatabase:
        return ErrorCode::Corrupt;
    case SqliteConstraint:
        return ErrorCode::Conflict;
    case SqliteIoError:
    case SqliteFull:
    case SqliteCantOpen:
        return ErrorCode::Io;
    case SqlitePermission:
    case SqliteReadOnly:
        return ErrorCode::PermissionDenied;
    default:
        return ErrorCode::Database;
    }
}

/// Closes this thread's connections when the thread ends, whatever kind of
/// thread it is (QThread, pool thread, std::thread).
class ThreadExitHook
{
public:
    void watch(const std::shared_ptr<SessionPool> &pool)
    {
        m_thread = QThread::currentThreadId();
        std::erase_if(m_pools,
                      [](const std::weak_ptr<SessionPool> &seen) { return seen.expired(); });
        m_pools.push_back(pool);
    }

    ~ThreadExitHook()
    {
        for (const std::weak_ptr<SessionPool> &seen : m_pools) {
            if (const std::shared_ptr<SessionPool> pool = seen.lock())
                pool->releaseThread(m_thread);
        }
    }

private:
    std::vector<std::weak_ptr<SessionPool>> m_pools;
    Qt::HANDLE m_thread = nullptr;
};

thread_local ThreadExitHook threadExitHook;

std::atomic<quint64> nextPoolId{1};
std::atomic<quint64> nextScratchId{1};

} // namespace

Error mapSqlError(const QSqlError &error, QLatin1StringView operation)
{
    bool isNumber = false;
    const int extendedCode = error.nativeErrorCode().toInt(&isNumber);
    const ErrorCode code = isNumber ? codeFor(extendedCode) : ErrorCode::Database;
    const QString detail =
        error.databaseText().isEmpty() ? error.driverText() : error.databaseText();
    return makeError(code, u"%1 failed: %2"_s.arg(operation, detail));
}

// ---------------------------------------------------------------------------
// Statement cache
// ---------------------------------------------------------------------------

struct Session::CachedQuery {
    explicit CachedQuery(const QSqlDatabase &connection)
        : query(connection)
    {
    }

    QSqlQuery query;
    bool prepared = false;
    bool busy = false;
};

/// A prepared statement on loan for one execution. Returning it resets the
/// statement, which is what releases SQLite's read snapshot.
class Session::Lease
{
public:
    Lease(Session &session, const QString &sql, StatementCache cache)
        : m_session(session)
        , m_sql(sql)
    {
        if (cache == StatementCache::Reuse) {
            std::unique_ptr<CachedQuery> &slot = session.m_cache[sql];
            if (!slot)
                slot = std::make_unique<CachedQuery>(session.m_connection);
            // A statement that is still being read (a row callback running the
            // same SQL again) must not be reset under its reader.
            if (!slot->busy)
                m_entry = slot.get();
        }
        if (!m_entry) {
            m_transient = std::make_unique<CachedQuery>(session.m_connection);
            m_entry = m_transient.get();
        }
        m_entry->busy = true;
        if (!m_entry->prepared) {
            m_entry->query.setForwardOnly(true);
            m_entry->prepared = m_entry->query.prepare(sql);
        }
    }

    ~Lease()
    {
        m_entry->query.finish();
        m_entry->busy = false;
        if (m_timer.isValid() && m_timer.elapsed() >= m_session.m_settings.slowQueryThresholdMs) {
            qCDebug(lcStorage).noquote() << "slow statement:" << m_timer.elapsed()
                                         << "ms:" << m_sql.simplified().left(LoggedSqlLength);
        }
    }

    Q_DISABLE_COPY_MOVE(Lease)

    [[nodiscard]] Result<void> run(const QVariantList &bindings, QLatin1StringView operation)
    {
        QSqlQuery &query = m_entry->query;
        if (!m_entry->prepared)
            return mapSqlError(query.lastError(), operation);
        for (int index = 0; index < bindings.size(); ++index)
            query.bindValue(index, bindings.at(index));
        m_timer.start();
        if (!query.exec())
            return mapSqlError(query.lastError(), operation);
        return ok();
    }

    [[nodiscard]] QSqlQuery &query() { return m_entry->query; }

private:
    Session &m_session;
    const QString &m_sql;
    CachedQuery *m_entry = nullptr;
    std::unique_ptr<CachedQuery> m_transient;
    QElapsedTimer m_timer;
};

// ---------------------------------------------------------------------------
// Session
// ---------------------------------------------------------------------------

Session::Session(const ConnectionSettings &settings, QString connectionName)
    : m_settings(settings)
    , m_connectionName(std::move(connectionName))
{
}

Session::~Session()
{
    // A thread that ends inside a write transaction must not leave the other
    // writers waiting; SQLite rolls the transaction back when the handle closes.
    releaseWriterLock();
    // Order matters: statements first, then our handle, then the registry
    // entry; otherwise Qt reports the connection as still in use.
    m_cache.clear();
    m_connection = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
}

Result<Session *> Session::current(const Database &database)
{
    return SessionPool::sessionForCurrentThread(DatabaseAccess::pool(database));
}

Result<std::unique_ptr<Session>> Session::open(const ConnectionSettings &settings,
                                               const QString &connectionName)
{
    // A leftover with this name can only come from a thread whose id was
    // recycled without its exit hook having run.
    if (QSqlDatabase::contains(connectionName))
        QSqlDatabase::removeDatabase(connectionName);

    std::unique_ptr<Session> session(new Session(settings, connectionName));
    QSqlDatabase &connection = session->m_connection;
    connection = QSqlDatabase::addDatabase(u"QSQLITE"_s, connectionName);
    if (!connection.isValid()) {
        return makeError(ErrorCode::Unsupported,
                         u"the Qt SQLite driver (QSQLITE) is not available"_s);
    }
    connection.setDatabaseName(settings.filePath);
    connection.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=%1"_s.arg(settings.busyTimeoutMs));
    if (!connection.open())
        return mapSqlError(connection.lastError(), "open database"_L1);

    DOGEAR_TRY(session->applyConnectionPragmas());
    return Result<std::unique_ptr<Session>>(std::move(session));
}

Result<void> Session::applyConnectionPragmas()
{
    // Per-connection settings only: nothing here changes the file, so it is
    // safe to run before we know whether the file is ours to touch.
    const QString synchronous = m_settings.synchronous == SynchronousMode::Full
        ? u"PRAGMA synchronous = FULL"_s
        : u"PRAGMA synchronous = NORMAL"_s;
    const QStringList pragmas = {
        u"PRAGMA foreign_keys = ON"_s,
        synchronous,
        // Temporary b-trees in memory: Android has no dependable temp directory.
        u"PRAGMA temp_store = MEMORY"_s,
        // Keeps the write-ahead log from staying large after a burst of writes.
        u"PRAGMA journal_size_limit = %1"_s.arg(JournalSizeLimitBytes),
        u"PRAGMA cache_size = -%1"_s.arg(PageCacheKibibytes),
    };
    for (const QString &pragma : pragmas)
        DOGEAR_TRY(execute(pragma, {}, "configure connection"_L1, StatementCache::Transient));
    return ok();
}

Result<WriteOutcome> Session::execute(const QString &sql, const QVariantList &bindings,
                                      QLatin1StringView operation, StatementCache cache)
{
    // A statement outside any transaction commits on its own (the progress
    // save is one such statement), so it must queue on the writer lock too;
    // otherwise a stream of them can keep a waiting transaction behind
    // SQLite's busy handler until it gives up.
    const bool autocommit = m_depth == 0 && !m_holdsWriterLock;
    QMutexLocker<QMutex> writer(autocommit ? m_settings.writerLock.get() : nullptr);
    Lease lease(*this, sql, cache);
    DOGEAR_TRY(lease.run(bindings, operation));
    WriteOutcome outcome;
    outcome.rowsAffected = lease.query().numRowsAffected();
    outcome.lastInsertId = lease.query().lastInsertId().toLongLong();
    return outcome;
}

Result<void> Session::queryRows(const QString &sql, const QVariantList &bindings,
                                QLatin1StringView operation, StatementCache cache, RowThunk onRow,
                                void *context)
{
    Lease lease(*this, sql, cache);
    DOGEAR_TRY(lease.run(bindings, operation));
    QSqlQuery &query = lease.query();
    const Row row(query);
    while (query.next())
        onRow(context, row);
    // next() also returns false when stepping failed (I/O error, corruption).
    if (query.lastError().isValid())
        return mapSqlError(query.lastError(), operation);
    return ok();
}

Result<QVariant> Session::scalar(const QString &sql, const QVariantList &bindings,
                                 QLatin1StringView operation, StatementCache cache)
{
    QVariant first;
    bool seen = false;
    DOGEAR_TRY(query(
        sql, bindings, operation,
        [&](const Row &row) {
            if (!seen)
                first = row.value(0);
            seen = true;
        },
        cache));
    return first;
}

Result<void> Session::runControl(const QString &sql, QLatin1StringView operation)
{
    DOGEAR_TRY(execute(sql, {}, operation));
    return ok();
}

Result<void> Session::begin(TransactionMode mode)
{
    if (m_depth == 0) {
        // Writers of this process queue on the shared lock first (see
        // ConnectionSettings::writerLock), then IMMEDIATE takes SQLite's
        // write lock, where the busy timeout applies to other processes. A
        // deferred transaction that later tries to write would fail at once
        // when another writer got in between.
        if (mode == TransactionMode::Write && m_settings.writerLock) {
            m_settings.writerLock->lock();
            m_holdsWriterLock = true;
        }
        if (const Result<void> begun =
                runControl(mode == TransactionMode::Write ? u"BEGIN IMMEDIATE"_s : u"BEGIN"_s,
                           "begin transaction"_L1);
            !begun) {
            releaseWriterLock();
            return begun.error();
        }
        m_outerMode = mode;
    } else {
        if (mode == TransactionMode::Write && m_outerMode == TransactionMode::Read) {
            return makeError(ErrorCode::InvalidArgument,
                             u"a write transaction cannot start inside a read transaction"_s);
        }
        DOGEAR_TRY(
            runControl(u"SAVEPOINT dogear_%1"_s.arg(m_depth), "begin nested transaction"_L1));
    }
    ++m_depth;
    return ok();
}

Result<void> Session::commit()
{
    if (m_depth == 0)
        return makeError(ErrorCode::InvalidArgument, u"no transaction to commit"_s);

    const Result<void> committed = m_depth == 1
        ? runControl(u"COMMIT"_s, "commit transaction"_L1)
        : runControl(u"RELEASE dogear_%1"_s.arg(m_depth - 1), "commit nested transaction"_L1);
    if (!committed) {
        rollback();
        return committed;
    }
    --m_depth;
    if (m_depth == 0)
        releaseWriterLock();
    return ok();
}

void Session::releaseWriterLock()
{
    if (m_holdsWriterLock) {
        m_holdsWriterLock = false;
        m_settings.writerLock->unlock();
    }
}

void Session::rollback()
{
    if (m_depth == 0)
        return;

    // Failures are expected here when SQLite already rolled back by itself
    // (disk full, I/O error); there is nothing further to undo.
    Result<void> undone = ok();
    if (m_depth == 1) {
        undone = runControl(u"ROLLBACK"_s, "roll back transaction"_L1);
    } else {
        const int savepoint = m_depth - 1;
        undone = runControl(u"ROLLBACK TO dogear_%1"_s.arg(savepoint),
                            "roll back nested transaction"_L1);
        if (undone)
            undone = runControl(u"RELEASE dogear_%1"_s.arg(savepoint),
                                "roll back nested transaction"_L1);
    }
    if (!undone)
        qCDebug(lcStorage) << "rollback reported:" << undone.error().message;
    --m_depth;
    if (m_depth == 0)
        releaseWriterLock();
}

// ---------------------------------------------------------------------------
// SessionPool
// ---------------------------------------------------------------------------

SessionPool::SessionPool(ConnectionSettings settings)
    : m_settings(std::move(settings))
    , m_id(nextPoolId.fetch_add(1))
{
}

SessionPool::~SessionPool()
{
    closeAll();
}

Result<Session *> SessionPool::sessionForCurrentThread(const std::shared_ptr<SessionPool> &self)
{
    const Qt::HANDLE thread = QThread::currentThreadId();
    const QMutexLocker locker(&self->m_mutex);
    if (self->m_closed)
        return makeError(ErrorCode::Database, u"the database is closed"_s);

    if (const auto found = self->m_sessions.find(thread); found != self->m_sessions.end())
        return found->second.get();

    // Deterministic: <database instance>-<thread>.
    const QString name = u"dogear-%1-%2"_s.arg(self->m_id).arg(quintptr(thread), 0, 16);
    Result<std::unique_ptr<Session>> opened = Session::open(self->m_settings, name);
    if (!opened)
        return opened.error();
    Session *session = opened.value().get();
    self->m_sessions.emplace(thread, std::move(opened).value());
    threadExitHook.watch(self);
    return session;
}

void SessionPool::releaseThread(Qt::HANDLE thread)
{
    std::unique_ptr<Session> released;
    {
        const QMutexLocker locker(&m_mutex);
        if (const auto found = m_sessions.find(thread); found != m_sessions.end()) {
            released = std::move(found->second);
            m_sessions.erase(found);
        }
    }
    // Closed outside the lock: the last connection checkpoints the log.
}

void SessionPool::closeAll()
{
    std::unordered_map<Qt::HANDLE, std::unique_ptr<Session>> released;
    {
        const QMutexLocker locker(&m_mutex);
        m_closed = true;
        released.swap(m_sessions);
    }
}

int SessionPool::sessionCount() const
{
    const QMutexLocker locker(&m_mutex);
    return static_cast<int>(m_sessions.size());
}

Result<void> withScratchConnection(const QString &filePath, QLatin1StringView operation,
                                   const std::function<Result<void>(QSqlDatabase &)> &work)
{
    const QString name = u"dogear-scratch-%1"_s.arg(nextScratchId.fetch_add(1));
    Result<void> result = ok();
    {
        QSqlDatabase connection = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
        connection.setDatabaseName(filePath);
        if (!connection.isValid() || !connection.open())
            result = mapSqlError(connection.lastError(), operation);
        else
            result = work(connection);
    }
    QSqlDatabase::removeDatabase(name);
    return result;
}

} // namespace dogear::storage::detail
