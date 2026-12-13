// SPDX-License-Identifier: GPL-3.0-or-later
#include "ModuleLibraryScanner.h"

#include <dogear/library/LibraryScanner.h>

namespace dogear::app {

ModuleLibraryScanner::ModuleLibraryScanner(const FileAccess &files, storage::Database &database,
                                           library::CoverStore &covers,
                                           library::LibraryConfig config, const Clock &clock,
                                           QObject *parent)
    : LibraryScanner(parent)
    , m_scanner(std::make_unique<library::LibraryScanner>(files, database, covers,
                                                          std::move(config), &clock))
{
    qRegisterMetaType<dogear::app::ScanSummary>();
    using library::LibraryScanner;
    LibraryScanner *s = m_scanner.get();
    connect(s, &LibraryScanner::started, this, &ModuleLibraryScanner::started);
    connect(s, &LibraryScanner::libraryChanged, this, &ModuleLibraryScanner::libraryChanged);
    connect(s, &LibraryScanner::progressChanged, this, [this](const library::ScanProgress &p) {
        const QString text =
            p.rootName.isEmpty() ? tr("Looking for books…") : tr("Scanning %1…").arg(p.rootName);
        Q_EMIT progressed(p.fraction(), text);
    });
    connect(s, &LibraryScanner::missingBooksFound, this,
            [this](const QList<library::MissingBook> &books) {
                QList<BookId> ids;
                for (const library::MissingBook &b : books)
                    ids.append(b.id);
                Q_EMIT missingBooksFound(ids);
            });
    connect(s, &LibraryScanner::finished, this, [this](const library::ScanSummary &done) {
        ScanSummary summary;
        summary.rootsScanned = static_cast<int>(done.scannedRoots.size());
        summary.rootsOffline = static_cast<int>(done.offlineRoots.size());
        summary.booksSeen = done.unchanged + done.changedBooks();
        summary.added = done.newBooks;
        summary.relocated = done.relocated + done.revived;
        summary.updated = done.updated;
        summary.duplicates = done.duplicates;
        summary.newlyMissing = done.missing;
        summary.unreadable = done.failed;
        summary.cancelled = done.cancelled;
        Q_EMIT finished(summary);
    });
}

ModuleLibraryScanner::~ModuleLibraryScanner() = default;

void ModuleLibraryScanner::start(const QList<LibraryRootId> &roots, bool force)
{
    m_scanner->start(library::ScanRequest{roots, force});
}

void ModuleLibraryScanner::cancel()
{
    m_scanner->cancel();
}

bool ModuleLibraryScanner::isRunning() const
{
    return m_scanner->isRunning();
}

} // namespace dogear::app
