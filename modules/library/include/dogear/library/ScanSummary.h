// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QMetaType>
#include <QString>
#include <QUrl>

namespace dogear::library {

/// Something the scan could not read. Never fatal: the scan goes on.
struct ScanFailure {
    QUrl url;          ///< File, folder or archive.
    QString entryPath; ///< Inside an archive, when the failure is about one entry.
    ErrorCode code = ErrorCode::Unknown;
    QString reason; ///< For logs and the scan report; not translated.

    friend bool operator==(const ScanFailure &, const ScanFailure &) = default;
};

/// A book this scan found absent from a reachable root (OB-10). The app
/// shows all of them in one combined, non-blocking prompt; keeping is the
/// default and needs no call.
struct MissingBook {
    BookId id;
    QString title;
    QUrl lastLocation;

    friend bool operator==(const MissingBook &, const MissingBook &) = default;
};

/// What one scan did.
struct ScanSummary {
    int newBooks = 0;   ///< New records (duplicates included).
    int duplicates = 0; ///< New records identical to a book that is still elsewhere.
    int updated = 0;    ///< Known place, files changed (or a forced re-read).
    int relocated = 0;  ///< Known book found at a new place: id and history kept.
    int revived = 0;    ///< Missing record whose files reappeared (LR-MIS-4).
    int missing = 0;    ///< Books newly marked missing by this scan.
    int unchanged = 0;  ///< Skipped: same place, sizes and mtimes.
    int failed = 0;     ///< Items (books, archives, folders) that could not be read.

    QList<ScanFailure> failures;
    QList<MissingBook> missingBooks; ///< The batch for the combined prompt.
    QList<LibraryRootId> scannedRoots;
    QList<LibraryRootId> offlineRoots; ///< Unreachable: nothing under them changed (ADR-019).

    int fingerprintedFiles = 0; ///< Audio files whose fingerprint was computed.
    int tagReads = 0;           ///< Audio files whose tags were read.
    qint64 durationMs = 0;
    bool cancelled = false; ///< Cancelled scans mark nothing missing.

    [[nodiscard]] int changedBooks() const { return newBooks + updated + relocated + revived; }

    friend bool operator==(const ScanSummary &, const ScanSummary &) = default;
};

} // namespace dogear::library

Q_DECLARE_METATYPE(dogear::library::ScanSummary)
Q_DECLARE_METATYPE(dogear::library::MissingBook)
