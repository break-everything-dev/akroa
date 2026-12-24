// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Ids.h>

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

namespace akroa::app {

/// What one scan did, for notices and tests.
struct ScanSummary {
    int rootsScanned = 0; ///< Reachable roots that were walked.
    int rootsOffline = 0; ///< Roots that could not be reached (ADR-019: not missing).
    int booksSeen = 0;    ///< Books found on reachable roots.
    int added = 0;        ///< New records (duplicates included).
    int relocated = 0;    ///< Known books found at another place or revived.
    int updated = 0;      ///< Known places whose files changed.
    int duplicates = 0;   ///< New records identical to a book that is still elsewhere.
    int newlyMissing = 0; ///< Books marked missing by this scan (OB-10).
    int unreadable = 0;   ///< Archives, folders or files that could not be read.
    /// What could not be read: (file or folder name, localised reason).
    QList<std::pair<QString, QString>> failures;
    bool cancelled = false;
};

/// The app's seam to whoever scans the library roots stored in the
/// database (ARCHITECTURE §5 "Scan"): ModuleLibraryScanner adapts the
/// `library` module. Implementations work off the GUI thread and emit every
/// signal on the thread the scanner lives in.
class LibraryScanner : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~LibraryScanner() override = default;

    /// Scans @p roots (empty: every enabled root); @p force re-reads books
    /// whose files look unchanged. A call while a scan runs is merged into
    /// one more scan after it.
    virtual void start(const QList<LibraryRootId> &roots = {}, bool force = false) = 0;
    /// Asks the running scan to stop soon; finished() still follows.
    virtual void cancel() = 0;
    [[nodiscard]] virtual bool isRunning() const = 0;
    /// What the listener does not want read, from the next scan on.
    /// @p skipFolders are folder names (`*` allowed); without @p openArchives
    /// new archives are passed over. Known books stay either way.
    virtual void setExclusions(const QStringList &skipFolders, bool openArchives) = 0;

Q_SIGNALS:
    void started();
    /// @p fraction is 0..1, or −1 when unknown; @p statusText is localised.
    void progressed(double fraction, const QString &statusText);
    /// Book records were added or changed; may come often during a scan.
    void libraryChanged();
    /// The books this scan found gone, as one batch for the OB-10 prompt.
    void missingBooksFound(const QList<akroa::BookId> &books);
    void finished(const akroa::app::ScanSummary &summary);
};

} // namespace akroa::app

Q_DECLARE_METATYPE(akroa::app::ScanSummary)
