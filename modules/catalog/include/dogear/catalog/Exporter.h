// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QByteArray>
#include <QUrl>

#include <atomic>
#include <functional>

class QIODevice;

namespace dogear::catalog {

struct ExportOptions {
    /// Lower-case hex MD5 the copy must have. Empty: taken from the
    /// download's manifest (catalogue MD5, else the MD5 recorded at download).
    QByteArray expectedMd5;
    /// Replace an existing destination file (exportToFile only).
    bool overwrite = false;
    /// Polled between chunks; true stops with ErrorCode::Cancelled.
    const std::atomic_bool *cancel = nullptr;
    /// Called after each chunk with bytes copied so far and the total.
    std::function<void(qint64 doneBytes, qint64 totalBytes)> progress;
};

struct ExportOutcome {
    qint64 bytes = 0;
    QByteArray md5;                  ///< lower-case hex of the copied bytes
    bool matchedExpectedMd5 = false; ///< an expected MD5 was known and matched
    bool readBackVerified = false;   ///< the destination was re-read and matched
};

/// Copies a finished download, byte for byte, to a place the user picked
/// (OB-14, ADR-011). The source is only ever opened read-only.
///
/// Blocking and streaming (constant memory): call from a worker thread. On
/// Android the app passes a QIODevice for a SAF document.
class Exporter final
{
public:
    /// Copies @p source (a local file URL) into @p destination (opened
    /// WriteOnly if not open). When the device is readable and seekable the
    /// written bytes are read back and compared.
    [[nodiscard]] static Result<ExportOutcome>
    exportToDevice(const QUrl &source, QIODevice &destination, const ExportOptions &options = {});
    /// Copies to a local file through a temporary file and an atomic rename,
    /// then re-reads the result. Nothing is left at @p destination on
    /// failure. Fails with Conflict when it exists and overwrite is off.
    [[nodiscard]] static Result<ExportOutcome>
    exportToFile(const QUrl &source, const QUrl &destination, const ExportOptions &options = {});
};

} // namespace dogear::catalog
