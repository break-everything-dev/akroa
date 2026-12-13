// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/core/Result.h>
#include <dogear/storage/Database.h>

#include <QLatin1StringView>
#include <QMutex>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_map>

namespace dogear::storage::detail {

struct ConnectionSettings {
    QString filePath;
    SynchronousMode synchronous = SynchronousMode::Normal;
    int busyTimeoutMs = 5000;
    int slowQueryThresholdMs = 50;
    /// Shared by every session of one Database: write transactions (and
    /// statements run outside any transaction) in this process take it before
    /// they write, so they queue for each other
    /// instead of racing SQLite's busy timeout (which is not fair: on slow
    /// storage one writer could wait behind the others until it gave up and
    /// a progress save was refused). The busy timeout still covers other
    /// processes.
    std::shared_ptr<QMutex> writerLock = std::make_shared<QMutex>();
};

/// Translates a driver error. The message names the failed operation and
/// SQLite's own text (table and column names), never bound values.
[[nodiscard]] Error mapSqlError(const QSqlError &error, QLatin1StringView operation);

/// Read access to the current row of a running query.
class Row
{
public:
    explicit Row(const QSqlQuery &query)
        : m_query(query)
    {
    }

    [[nodiscard]] bool isNull(int column) const { return m_query.isNull(column); }
    [[nodiscard]] QVariant value(int column) const { return m_query.value(column); }
    [[nodiscard]] qint64 int64(int column) const { return m_query.value(column).toLongLong(); }
    [[nodiscard]] int integer(int column) const { return m_query.value(column).toInt(); }
    [[nodiscard]] double real(int column) const { return m_query.value(column).toDouble(); }
    [[nodiscard]] bool boolean(int column) const { return m_query.value(column).toInt() != 0; }
    [[nodiscard]] QString text(int column) const { return m_query.value(column).toString(); }

private:
    const QSqlQuery &m_query;
};

struct WriteOutcome {
    qint64 lastInsertId = 0;
    int rowsAffected = 0;
};

/// Whether a statement's compiled form is kept for the next call. Use
/// Transient for SQL assembled at run time (filters, IN lists).
enum class StatementCache {
    Reuse,
    Transient,
};

/// One thread's connection to the database: statement cache, error mapping,
/// slow-query logging and (nested) transactions. Every SQL statement in the
/// module goes through execute() or query().
///
/// Thread-confined: used only on the thread it was opened for.
class Session
{
public:
    /// This thread's session for @p database, opened on first use.
    [[nodiscard]] static Result<Session *> current(const Database &database);

    [[nodiscard]] static Result<std::unique_ptr<Session>> open(const ConnectionSettings &settings,
                                                               const QString &connectionName);
    ~Session();
    Q_DISABLE_COPY_MOVE(Session)

    /// Runs a statement that returns no rows. @p bindings fill the `?`
    /// placeholders in order.
    [[nodiscard]] Result<WriteOutcome> execute(const QString &sql, const QVariantList &bindings,
                                               QLatin1StringView operation,
                                               StatementCache cache = StatementCache::Reuse);

    /// Runs a query and calls @p onRow(const Row &) for every row.
    template <typename RowFn>
    [[nodiscard]] Result<void> query(const QString &sql, const QVariantList &bindings,
                                     QLatin1StringView operation, RowFn &&onRow,
                                     StatementCache cache = StatementCache::Reuse)
    {
        using Callable = std::remove_reference_t<RowFn>;
        const auto thunk = [](void *context, const Row &row) {
            (*static_cast<Callable *>(context))(row);
        };
        return queryRows(sql, bindings, operation, cache, thunk,
                         const_cast<void *>(static_cast<const void *>(std::addressof(onRow))));
    }

    /// First column of the first row; a null QVariant when there is no row.
    [[nodiscard]] Result<QVariant> scalar(const QString &sql, const QVariantList &bindings,
                                          QLatin1StringView operation,
                                          StatementCache cache = StatementCache::Reuse);

    [[nodiscard]] Result<void> begin(TransactionMode mode);
    [[nodiscard]] Result<void> commit();
    void rollback();
    [[nodiscard]] int transactionDepth() const { return m_depth; }

private:
    struct CachedQuery;
    class Lease;
    using RowThunk = void (*)(void *context, const Row &row);

    Session(const ConnectionSettings &settings, QString connectionName);

    [[nodiscard]] Result<void> applyConnectionPragmas();
    [[nodiscard]] Result<void> queryRows(const QString &sql, const QVariantList &bindings,
                                         QLatin1StringView operation, StatementCache cache,
                                         RowThunk onRow, void *context);
    [[nodiscard]] Result<void> runControl(const QString &sql, QLatin1StringView operation);

    ConnectionSettings m_settings;
    QString m_connectionName;
    QSqlDatabase m_connection;
    std::unordered_map<QString, std::unique_ptr<CachedQuery>> m_cache;
    int m_depth = 0;
    TransactionMode m_outerMode = TransactionMode::Read;
    bool m_holdsWriterLock = false;

    void releaseWriterLock();
};

/// Owns the per-thread sessions of one Database. Thread-safe.
class SessionPool
{
public:
    explicit SessionPool(ConnectionSettings settings);
    ~SessionPool();
    Q_DISABLE_COPY_MOVE(SessionPool)

    /// @p self must be the shared_ptr that owns this pool; the calling thread
    /// remembers it weakly so it can close its connection when it ends.
    [[nodiscard]] static Result<Session *>
    sessionForCurrentThread(const std::shared_ptr<SessionPool> &self);

    /// Closes the connection that belongs to @p thread, if any.
    void releaseThread(Qt::HANDLE thread);
    /// Closes every connection. Further use of the pool fails cleanly.
    void closeAll();

    [[nodiscard]] int sessionCount() const;
    [[nodiscard]] const ConnectionSettings &settings() const { return m_settings; }

private:
    const ConnectionSettings m_settings;
    const quint64 m_id;
    mutable QMutex m_mutex;
    std::unordered_map<Qt::HANDLE, std::unique_ptr<Session>> m_sessions;
    bool m_closed = false;
};

/// Runs @p work on a short-lived extra connection to @p filePath, for files
/// that are not the open database: snapshot verification, version peeks.
[[nodiscard]] Result<void>
withScratchConnection(const QString &filePath, QLatin1StringView operation,
                      const std::function<Result<void>(QSqlDatabase &)> &work);

/// Runs @p work(Session &) on the calling thread's session.
template <typename Work>
[[nodiscard]] auto withSession(const Database &database,
                               Work &&work) -> std::invoke_result_t<Work, Session &>
{
    Result<Session *> session = Session::current(database);
    if (!session)
        return session.error();
    return work(*session.value());
}

/// Runs @p work(Session &) inside a (possibly nested) transaction: commit on
/// success, rollback when it returns an error.
template <typename Work>
[[nodiscard]] auto inTransaction(const Database &database, TransactionMode mode,
                                 Work &&work) -> std::invoke_result_t<Work, Session &>
{
    Result<Session *> found = Session::current(database);
    if (!found)
        return found.error();
    Session &session = *found.value();
    if (Result<void> begun = session.begin(mode); !begun)
        return begun.error();
    auto result = work(session);
    if (!result) {
        session.rollback();
        return result;
    }
    if (Result<void> committed = session.commit(); !committed)
        return committed.error();
    return result;
}

template <typename Work>
[[nodiscard]] auto inWriteTransaction(const Database &database, Work &&work)
{
    return inTransaction(database, TransactionMode::Write, std::forward<Work>(work));
}

template <typename Work>
[[nodiscard]] auto inReadTransaction(const Database &database, Work &&work)
{
    return inTransaction(database, TransactionMode::Read, std::forward<Work>(work));
}

} // namespace dogear::storage::detail
