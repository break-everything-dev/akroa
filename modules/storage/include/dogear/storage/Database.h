// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/core/Result.h>
#include <dogear/storage/Transaction.h>

#include <QString>
#include <QtGlobal>

#include <memory>
#include <type_traits>
#include <utility>

namespace dogear::storage {

namespace detail {
struct DatabaseAccess;
}

/// How hard a commit pushes data to the storage device.
enum class SynchronousMode {
    /// The write-ahead log is synced only at checkpoints. A process kill loses
    /// nothing; an OS crash or power cut may lose the most recent commits but
    /// never corrupts the file. The default (ADR-028): cheap enough to save the
    /// position every few seconds even on slow storage.
    Normal,
    /// Every commit syncs the write-ahead log: an acknowledged write survives
    /// power loss. One fsync per write transaction (about 50 ms on some disks).
    Full,
};

enum class IntegrityCheck {
    None,
    Quick, ///< Page and record structure (PRAGMA quick_check). Cheap enough for start-up.
    Full,  ///< Quick + index consistency + foreign keys. For diagnostics and tests.
};

struct DatabaseConfig {
    /// Absolute path of the SQLite file (ARCHITECTURE §4: `AppDataLocation/dogear.sqlite`).
    /// Missing parent directories are created.
    QString filePath;
    SynchronousMode synchronous = SynchronousMode::Normal;
    /// Run when an existing file is opened.
    IntegrityCheck startupCheck = IntegrityCheck::Quick;
    /// How long a writer waits for another writer before giving up.
    int busyTimeoutMs = 5000;
    /// Statements slower than this are logged at debug level in `dogear.storage`.
    int slowQueryThresholdMs = 50;
    /// When not empty and an existing database needs a schema migration, a
    /// verified snapshot is written here first; if that fails the database is
    /// not migrated. The app owns the directory and prunes old snapshots.
    QString preMigrationSnapshotDirectory;
};

/// What open() found and did. Filled even when open() fails.
struct OpenReport {
    bool createdNewFile = false;
    int schemaVersionBefore = 0; ///< 0 for a new file.
    int schemaVersionAfter = 0;
    QString preMigrationSnapshotPath; ///< Empty when no snapshot was taken.
    /// Where an unreadable database was moved. Set when open() failed with
    /// ErrorCode::Corrupt; the next open() then starts a fresh database.
    QString quarantinedPath;
};

/// The one SQLite database behind every repository (ADR-005).
///
/// **Thread-safe.** Each thread that touches the database gets its own
/// connection, opened on first use and closed when the thread ends.
/// Repositories take a `Database &`, keep no state of their own and may be
/// called from any thread. The Database must outlive every repository, and
/// no thread may be inside a call when it is destroyed.
///
/// Durability: write-ahead logging with `synchronous=NORMAL` by default (ADR-028). A
/// process kill at any instant leaves a consistent database containing every
/// write that had returned; see docs/handoff/storage.md for the reasoning.
class Database
{
public:
    /// Opens or creates the database and brings its schema up to date.
    ///
    /// Errors:
    ///  - `Corrupt`: the file is not a healthy Dogear database. It has been
    ///    renamed aside (never deleted); OpenReport::quarantinedPath says where.
    ///  - `Unsupported`: the file was written by a newer Dogear. Left untouched.
    ///  - `Io` / `PermissionDenied`: the location cannot be used.
    ///  - `Database`: a migration failed; the file stays at its last good version.
    [[nodiscard]] static Result<std::unique_ptr<Database>> open(const DatabaseConfig &config,
                                                                OpenReport *report = nullptr);

    /// A database in a private temporary directory that is removed with the
    /// object. Same engine settings and code path as open(); meant for tests.
    [[nodiscard]] static Result<std::unique_ptr<Database>>
    openTemporary(SynchronousMode synchronous = SynchronousMode::Normal);

    /// The schema version this build reads and writes.
    [[nodiscard]] static int latestSchemaVersion();

    /// The schema version stored in @p filePath without opening it for use or
    /// changing it; 0 for an empty file. Lets the app see that a migration is
    /// pending. `NotFound` when there is no such file.
    [[nodiscard]] static Result<int> schemaVersionOfFile(const QString &filePath);

    ~Database();
    Q_DISABLE_COPY_MOVE(Database)

    [[nodiscard]] QString filePath() const;
    [[nodiscard]] int schemaVersion() const;

    /// Number of open per-thread connections. For diagnostics and tests.
    [[nodiscard]] int connectionCount() const;

    /// `Corrupt` when the check finds damage. The message counts the problems.
    [[nodiscard]] Result<void> checkIntegrity(IntegrityCheck level = IntegrityCheck::Full) const;

    /// Writes a compact, consistent copy of the whole database to
    /// @p targetFilePath while other threads keep reading and writing. The copy
    /// is verified before it appears under its final name. `Conflict` when the
    /// target exists; `InvalidArgument` inside a transaction. Mechanism only:
    /// when to call it and how many copies to keep is the app's policy.
    [[nodiscard]] Result<void> snapshotTo(const QString &targetFilePath) const;

    /// Moves everything from the write-ahead log into the main file and syncs
    /// it. Optional; worth calling when the app is suspended.
    [[nodiscard]] Result<void> checkpoint() const;

    /// Runs @p work — a callable returning some `Result<T>` — inside a
    /// transaction on the calling thread: commit when it succeeds, roll back
    /// when it returns an error. See Transaction for nesting and for how long
    /// a write transaction may be held.
    template <typename Work>
    [[nodiscard]] auto transaction(Work &&work, TransactionMode mode = TransactionMode::Write)
        -> std::invoke_result_t<Work>
    {
        Transaction scope(*this, mode);
        if (!scope.isActive())
            return scope.error();
        auto result = std::forward<Work>(work)();
        if (!result)
            return result; // scope rolls back
        if (Result<void> committed = scope.commit(); !committed)
            return committed.error();
        return result;
    }

private:
    class Impl;
    friend struct detail::DatabaseAccess;

    explicit Database(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};

} // namespace dogear::storage
