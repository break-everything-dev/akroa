// SPDX-License-Identifier: MIT
#include "ModuleLibraryScanner.h"

#include <akroa/library/LibraryScanner.h>

namespace akroa::app {

namespace {

QString failureReason(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Corrupt:
        return ModuleLibraryScanner::tr("The file is damaged.");
    case ErrorCode::Unsupported:
        return ModuleLibraryScanner::tr("This format cannot be read.");
    case ErrorCode::PermissionDenied:
        return ModuleLibraryScanner::tr("Akroa is not allowed to read it.");
    case ErrorCode::NotFound:
        return ModuleLibraryScanner::tr("It disappeared during the scan.");
    default:
        return ModuleLibraryScanner::tr("It could not be read.");
    }
}

} // namespace

ModuleLibraryScanner::ModuleLibraryScanner(const FileAccess &files, storage::Database &database,
                                           library::CoverStore &covers,
                                           library::LibraryConfig config, const Clock &clock,
                                           QObject *parent)
    : LibraryScanner(parent)
    , m_scanner(std::make_unique<library::LibraryScanner>(files, database, covers,
                                                          std::move(config), &clock))
{
    qRegisterMetaType<akroa::app::ScanSummary>();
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
        for (const library::ScanFailure &f : done.failures) {
            QString name = f.url.adjusted(QUrl::StripTrailingSlash).fileName();
            if (!f.entryPath.isEmpty())
                name += u'/' + f.entryPath;
            summary.failures.append({name, failureReason(f.code)});
        }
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

void ModuleLibraryScanner::setExclusions(const QStringList &skipFolders, bool openArchives)
{
    library::LibraryConfig config = m_scanner->config();
    config.excludedFolderNames = skipFolders;
    config.openArchives = openArchives;
    m_scanner->setConfig(config);
}

} // namespace akroa::app
