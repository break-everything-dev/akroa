// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "LibraryScanner.h"

#include <dogear/containers/Config.h>

#include <atomic>
#include <memory>

class QThread;

namespace dogear {
class Clock;
class FileAccess;
namespace storage {
class Database;
}
} // namespace dogear

namespace dogear::app {

/// INTERIM scanner, to be replaced by the `library` module (see
/// docs/handoff/app.md). Deliberately simple:
///
///  - every folder holding audio files is one Folder book of those files;
///    every archive holding audio entries is one Archive book;
///  - title = folder or archive name; tracks in natural order; durations 0
///    (the player learns them); no tags, covers, series or grouping rules;
///  - track fingerprint = SHA-1 over size + first and last 64 KiB; book
///    fingerprint = SHA-1 over the track fingerprints (prefix `app1:`);
///  - reconcile by fingerprint: known at the same place → nothing; known
///    elsewhere or missing → relocate (history follows, OB-11); same place
///    with other files → update; unknown → insert. Books of a reachable
///    root that were not seen become Missing; unreachable roots are only
///    marked unreachable (ADR-019).
///
/// Runs each scan on its own thread (one database connection per thread).
/// @p files, @p database and @p clock must outlive the scanner; the
/// destructor cancels and waits for a running scan.
class SimpleLibraryScanner final : public LibraryScanner
{
    Q_OBJECT

public:
    SimpleLibraryScanner(const FileAccess &files, storage::Database &database, const Clock &clock,
                         containers::Config archiveConfig, QObject *parent = nullptr);
    ~SimpleLibraryScanner() override;

    void start() override;
    void cancel() override;
    [[nodiscard]] bool isRunning() const override { return m_thread != nullptr; }

private:
    class Run;
    void onThreadFinished();

    const FileAccess &m_files;
    storage::Database &m_database;
    const Clock &m_clock;
    containers::Config m_archiveConfig;
    QThread *m_thread = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancel;
    ScanSummary m_lastSummary;
    bool m_again = false;
};

} // namespace dogear::app
