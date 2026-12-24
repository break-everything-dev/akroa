// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Result.h>

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <functional>

class QThread;

namespace akroa {
class Clock;
namespace storage {
class AppStateRepository;
}
} // namespace akroa

namespace akroa::app {

class AppContext;
class SettingsStore;

/// Backups: one SQLite file with the library list, positions, bookmarks,
/// history and settings (never audio). The file is a snapshot of the
/// database with the settings added to its app state.
///
/// Restoring replaces the database of a running app, so it happens in two
/// steps: stageRestore() checks the file and puts a copy of it aside, and the
/// next start swaps it in before the database is opened (applyStagedRestore).
/// What was there before is kept as `backups/before-restore-….sqlite`.
///
/// Thread-confined to the GUI thread; copying and checking run on a worker.
class BackupService : public QObject
{
    Q_OBJECT

public:
    using Done = std::function<void(const Result<QString> &)>;

    explicit BackupService(AppContext &context, QObject *parent = nullptr);
    ~BackupService() override;

    /// "akroa-backup-<date>.sqlite"
    [[nodiscard]] QString suggestedName() const;

    /// Writes a backup to @p target: a file (an existing one is replaced), or
    /// on Android a picked folder that gets a new document. @p done gets the
    /// name of what was written.
    void writeTo(const QUrl &target, Done done);

    /// Checks @p source and prepares it for the next start. The file itself is
    /// only read. `Corrupt`: not an Akroa backup; `Unsupported`: written by a
    /// newer Akroa. @p done gets an empty text.
    void stageRestore(const QUrl &source, Done done);

    /// Swaps a staged backup in; true when there was one. Call before the
    /// database is opened. On an error the old database is still in place.
    [[nodiscard]] static Result<bool> applyStagedRestore(const QString &dataDirectory,
                                                         const Clock &clock);
    /// After opening a restored database: takes the settings out of it.
    static void applyRestoredSettings(storage::AppStateRepository &state, SettingsStore &settings);

    /// `data/scheduledBackup`: writes `backups/akroa-weekly-….sqlite` when the
    /// newest one is a week old, and keeps the last WeeklyCopies.
    void runWeekly();
    static constexpr int WeeklyCopies = 4;

    [[nodiscard]] bool isBusy() const { return m_worker != nullptr; }

private:
    /// Runs @p work off the GUI thread, one job at a time.
    void start(std::function<Result<QString>()> work, Done done);
    [[nodiscard]] QByteArray settingsJson() const;

    AppContext &m_context;
    QThread *m_worker = nullptr;
    QTimer m_weekly;
};

} // namespace akroa::app
