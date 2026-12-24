// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Result.h>
#include <akroa/core/ports/FileAccess.h>
#include <akroa/platform/FolderAccess.h>

#include <QIODevice>
#include <QList>
#include <QUrl>

#include <memory>

namespace akroa::platform::android {

/// The C++ side of Saf.java: Storage Access Framework documents over JNI.
///
/// Listing a directory is one ContentResolver query (name, MIME type, size,
/// mtime for every child at once), not one Binder call per attribute as with
/// QDir on content:// (tech notes §11). Files are read through a detached
/// file descriptor, so reads and seeks never cross JNI. Blocking; safe on
/// any thread (QJniEnvironment attaches worker threads).
class SafDocuments final
{
public:
    [[nodiscard]] static Result<QList<FileEntry>> list(const QUrl &directory);
    [[nodiscard]] static Result<FileEntry> stat(const QUrl &url);
    /// ReadOnly; fails with Unsupported when the provider cannot seek
    /// (some cloud providers hand out pipes).
    [[nodiscard]] static Result<std::unique_ptr<QIODevice>> openRead(const QUrl &file);

    // Export only (DocumentExport): a new document in a picked folder.
    [[nodiscard]] static Result<QUrl> create(const QUrl &folder, const QString &displayName,
                                             const QString &mimeType);
    [[nodiscard]] static Result<std::unique_ptr<QIODevice>> openWrite(const QUrl &document);
    [[nodiscard]] static Result<void> remove(const QUrl &document);

    /// Every grant the system keeps for this app; empty when it cannot say.
    [[nodiscard]] static QList<FolderGrant> persistedGrants();
    /// Gives back the parts named in @p grant.
    static void releaseGrant(const FolderGrant &grant);
};

} // namespace akroa::platform::android
