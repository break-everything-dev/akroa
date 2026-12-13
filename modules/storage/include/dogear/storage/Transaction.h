// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QtGlobal>

namespace dogear::storage {

class Database;

enum class TransactionMode {
    Read,  ///< A consistent snapshot for several reads. Never blocks, or is blocked by, a writer.
    Write, ///< Takes the write lock up front, waiting up to the busy timeout for other writers.
};

/// Scope guard for a transaction on the calling thread's connection.
///
///     Transaction transaction(database);
///     if (!transaction.isActive())
///         return transaction.error();
///     ... repository calls ...
///     return transaction.commit();
///
/// Leaving the scope without commit() rolls back. Transactions nest: an inner
/// transaction is a savepoint, so rolling it back undoes only the inner work,
/// and nothing is durable until the outermost one commits. A Write transaction
/// cannot start inside a Read transaction.
///
/// Keep write transactions short (aim for well under 100 ms): the player's
/// progress save waits behind every other writer.
///
/// Thread-confined: create, commit and destroy on one thread.
class Transaction
{
public:
    explicit Transaction(Database &database, TransactionMode mode = TransactionMode::Write);
    ~Transaction();
    Q_DISABLE_COPY_MOVE(Transaction)

    /// False when the transaction could not be started; see error().
    [[nodiscard]] bool isActive() const { return m_active; }
    /// Why the transaction could not start. Only valid when it never became active.
    [[nodiscard]] const Error &error() const { return m_error; }

    /// Makes the work durable (outermost) or keeps it (nested). On failure the
    /// work is rolled back.
    [[nodiscard]] Result<void> commit();
    void rollback();

private:
    Database &m_database;
    Error m_error;
    bool m_active = false;
};

} // namespace dogear::storage
