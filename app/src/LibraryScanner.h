// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>

namespace dogear::app {

/// What one scan did, for notices and tests.
struct ScanSummary {
    int rootsScanned = 0; ///< Reachable roots that were walked.
    int rootsOffline = 0; ///< Roots that could not be reached (ADR-019: not missing).
    int booksSeen = 0;    ///< Distinct books found on reachable roots.
    int added = 0;        ///< New records.
    int relocated = 0;    ///< Known books found at another place or revived.
    int updated = 0;      ///< Known places whose files changed.
    int duplicates = 0;   ///< Further copies of a book already seen in this scan.
    int newlyMissing = 0; ///< Books marked missing by this scan (OB-10).
    int unreadable = 0;   ///< Archives or files that could not be read.
    bool cancelled = false;
};

/// Finds books under the library roots stored in the database and
/// reconciles them with the stored records (ARCHITECTURE §5 "Scan").
///
/// The seam between the app and whoever scans: today SimpleLibraryScanner,
/// later the `library` module. Implementations work off the GUI thread and
/// emit every signal on the thread the scanner lives in.
class LibraryScanner : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~LibraryScanner() override = default;

    /// Scans every enabled root. A call while a scan runs is remembered and
    /// runs once the current scan has finished.
    virtual void start() = 0;
    /// Asks the running scan to stop soon; finished() still follows.
    virtual void cancel() = 0;
    [[nodiscard]] virtual bool isRunning() const = 0;

Q_SIGNALS:
    void started();
    /// @p fraction is 0..1, or −1 when unknown; @p statusText is localised.
    void progressed(double fraction, const QString &statusText);
    /// Book records were added or changed; may come often during a scan.
    void libraryChanged();
    void finished(const dogear::app::ScanSummary &summary);
};

} // namespace dogear::app

Q_DECLARE_METATYPE(dogear::app::ScanSummary)
