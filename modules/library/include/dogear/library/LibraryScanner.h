// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/library/LibraryConfig.h>
#include <dogear/library/ScanRequest.h>
#include <dogear/library/ScanSummary.h>

#include <QObject>

#include <memory>

namespace dogear {
class Clock;
class FileAccess;
namespace storage {
class Database;
}
} // namespace dogear

namespace dogear::library {

class CoverStore;

/// Turns the library roots stored in the database into books and keeps them
/// right over time (ARCHITECTURE §5 "Scan"; OB-1, OB-10, OB-11, OB-13, OB-16).
///
/// Per root: walk with FileAccess → group files and archive entries into
/// candidate books (metadata::BookGrouping) → skip candidates whose sizes and
/// mtimes are unchanged → fingerprint the rest (Fingerprinter) → reconcile by
/// fingerprint: refresh in place, relocate, revive, duplicate or new → for
/// new and changed books gather evidence, merge it with the stored record
/// (user-locked fields win), pick a cover, save. After a completed scan,
/// books absent from a reachable root are marked missing and reported once,
/// in ScanSummary::missingBooks and missingBooksFound(). An unreachable root
/// is marked offline and nothing under it changes (ADR-019).
///
/// Nothing is ever written to user storage (OB-14): reads go through
/// FileAccess and read-only archive devices; covers go to the CoverStore.
///
/// Threading: the object is thread-confined to the thread it lives in (the
/// GUI thread in the app); start() runs the scan on a worker thread and every
/// signal is emitted on the object's own thread. FileAccess, Database and
/// CoverStore are used from worker threads and must outlive this object.
class LibraryScanner : public QObject
{
    Q_OBJECT

public:
    /// @p clock may be null (system clock).
    LibraryScanner(const FileAccess &files, storage::Database &database, CoverStore &covers,
                   LibraryConfig config, const Clock *clock = nullptr, QObject *parent = nullptr);
    /// Cancels a running scan and waits for it.
    ~LibraryScanner() override;
    Q_DISABLE_COPY_MOVE(LibraryScanner)

    /// Used from the next scan on.
    void setConfig(const LibraryConfig &config);
    [[nodiscard]] LibraryConfig config() const;

    /// Starts a scan on a worker thread. While one runs, the request is
    /// remembered (merged with earlier pending ones) and runs afterwards.
    void start(const ScanRequest &request = {});

    /// Asks the running scan to stop soon; finished() still follows, with
    /// ScanSummary::cancelled set. Pending requests are dropped.
    void cancel();

    [[nodiscard]] bool isRunning() const;

    /// Blocks until the worker thread of the running scan has ended. Processes
    /// no events: finished() and a pending request follow through the event
    /// loop. For tests and shutdown.
    bool waitForFinished(int timeoutMs = -1);

    /// Runs one scan on the calling thread and returns its summary. Blocks for
    /// as long as the scan takes: never call it on the app's GUI thread, nor
    /// while start() is running a scan. Emits no signals. For tests, tools
    /// and callers with their own thread.
    [[nodiscard]] ScanSummary scanBlocking(const ScanRequest &request = {});

Q_SIGNALS:
    void started();
    void progressChanged(const dogear::library::ScanProgress &progress);
    /// Book records were added or changed (at most once per root).
    void libraryChanged();
    /// The OB-10 batch: once per completed scan, only when it is not empty.
    void missingBooksFound(const QList<dogear::library::MissingBook> &books);
    void finished(const dogear::library::ScanSummary &summary);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace dogear::library
