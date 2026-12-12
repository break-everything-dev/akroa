// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QDateTime>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QUrl>

#include <memory>

namespace dogear {

struct FileEntry {
    QUrl url;
    QString name; ///< Display name including extension.
    bool isDirectory = false;
    qint64 sizeBytes = -1; ///< -1 when unknown.
    QDateTime modified;    ///< UTC; null when unknown.

    friend bool operator==(const FileEntry &, const FileEntry &) = default;
};

/// Read-only access to the user's storage.
///
/// This interface deliberately has **no way to write, rename or delete**.
/// Every read of user media goes through it, which is how the "Dogear never
/// modifies your files" guarantee (OB-14) is enforced structurally rather
/// than by convention. Devices returned by openRead() are opened ReadOnly.
///
/// Implementations exist for local files and, on Android, for Storage Access
/// Framework trees (content:// URLs). All methods are blocking and must be
/// safe to call from worker threads.
class FileAccess
{
public:
    virtual ~FileAccess() = default;

    /// True when this implementation understands @p url 's scheme.
    [[nodiscard]] virtual bool canHandle(const QUrl &url) const = 0;

    /// Entries directly inside @p directory, in no particular order.
    [[nodiscard]] virtual Result<QList<FileEntry>> list(const QUrl &directory) const = 0;

    [[nodiscard]] virtual Result<FileEntry> stat(const QUrl &url) const = 0;

    /// Opens @p file for reading. The device supports random access.
    [[nodiscard]] virtual Result<std::unique_ptr<QIODevice>> openRead(const QUrl &file) const = 0;
};

} // namespace dogear
