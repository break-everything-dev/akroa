// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "EvidenceGatherer.h"

#include <dogear/core/ports/Clock.h>
#include <dogear/library/Fingerprinter.h>
#include <dogear/library/LibraryConfig.h>
#include <dogear/library/ScanRequest.h>
#include <dogear/library/ScanSummary.h>
#include <dogear/storage/AppStateRepository.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/LibraryRootRepository.h>
#include <dogear/storage/ProvenanceRepository.h>

#include <QHash>
#include <QMultiHash>
#include <QMutex>
#include <QSet>

#include <atomic>
#include <functional>

namespace dogear::library {
class CoverStore;
}

namespace dogear::library::detail {

/// One scan, start to end (see LibraryScanner for the rules). Runs on the
/// calling thread plus LibraryConfig::concurrency − 1 helper threads.
/// Reconciliation decisions are serialised by one mutex, so two copies of a
/// book found at the same time can never both claim the same stored record.
class ScanJob
{
public:
    using ProgressFn = std::function<void(const ScanProgress &)>;
    using ChangedFn = std::function<void()>;

    ScanJob(const FileAccess &files, storage::Database &database, const CoverStore &covers,
            LibraryConfig config, const Clock &clock, const std::atomic_bool &cancel,
            ProgressFn progress = {}, ChangedFn changed = {});

    [[nodiscard]] ScanSummary run(const ScanRequest &request);

private:
    struct Decision;
    struct Item {
        std::optional<Candidate> candidate;
        std::optional<ArchiveItem> archive;
    };

    void buildIndex();
    void scanRoot(const LibraryRoot &root);
    void processItems(const LibraryRoot &root, const QList<Item> &items);
    void processArchive(const LibraryRoot &root, const ArchiveItem &item);
    void processCandidate(const LibraryRoot &root, const Candidate &candidate,
                          const BookSource &source, const std::optional<Book> &atPlace);
    Decision decideLocked(const Candidate &candidate, const std::optional<Book> &atPlace,
                          const QString &bookFingerprint, const QStringList &trackFingerprints);
    [[nodiscard]] QList<Book> exactMatches(const QString &bookFingerprint,
                                           const QStringList &trackFingerprints) const;
    [[nodiscard]] bool locationGone(const Book &book) const;
    bool relocateExact(const LibraryRoot &root, const Candidate &candidate,
                       const Decision &decision, const QStringList &trackFingerprints);
    void saveAnalysed(const LibraryRoot &root, const Candidate &candidate, const BookSource &source,
                      const Decision &decision, const QString &bookFingerprint,
                      const QStringList &trackFingerprints);
    [[nodiscard]] CoverRef chooseCover(const CoverRef &current, bool locked,
                                       const QList<CoverImage> &images) const;
    void markUnchanged(const Book &book);
    void markMissing();
    void claim(BookId id);
    void count(const Decision &decision);
    void addFailure(const ScanFailure &failure);
    [[nodiscard]] QString storedSignature(BookId id) const;
    void storeSignature(BookId id, const QString &signature);
    void reportItemDone();

    const FileAccess &m_files;
    const CoverStore &m_covers;
    LibraryConfig m_config;
    const Clock &m_clock;
    const std::atomic_bool &m_cancel;
    ProgressFn m_progressFn;
    ChangedFn m_changedFn;
    Fingerprinter m_fingerprinter;

    storage::BookRepository m_books;
    storage::AppStateRepository m_appState;
    storage::LibraryRootRepository m_roots;
    storage::ProvenanceRepository m_provenance;

    bool m_force = false;
    QList<LibraryRoot> m_allRoots;
    QHash<QString, Book> m_byKey;          ///< Folder and single-file books by location.
    QMultiHash<QString, Book> m_byArchive; ///< Archive books by archive URL.
    QSet<LibraryRootId> m_offlineRoots;
    QList<LibraryRoot> m_scannedRoots;
    QHash<LibraryRootId, QList<QUrl>> m_notMissingBelow; ///< Unlistable dirs, nested roots.

    QMutex m_mutex; ///< Guards everything below.
    QSet<BookId> m_seen;
    QSet<QString> m_newFingerprints;
    ScanSummary m_summary;
    ScanProgress m_progress;
    bool m_rootChanged = false;
};

} // namespace dogear::library::detail
