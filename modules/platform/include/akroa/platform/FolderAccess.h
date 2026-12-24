// SPDX-License-Identifier: MIT
#pragma once

#include <QList>
#include <QString>
#include <QUrl>

namespace akroa::platform {

/// Access to a folder or file that the system keeps for the app across
/// restarts (Android: a persisted Storage Access Framework grant).
struct FolderGrant {
    QString uri; ///< Exactly as the system writes it.
    bool read = false;
    bool write = false;

    friend bool operator==(const FolderGrant &, const FolderGrant &) = default;
};

/// What of @p held nobody needs any more: reading anything that is neither in
/// @p readable nor in @p writable, and writing anything not in @p writable.
/// An entry names the part to give back. Pure.
[[nodiscard]] QList<FolderGrant> surplusGrants(const QList<FolderGrant> &held,
                                               const QList<QUrl> &readable,
                                               const QList<QUrl> &writable);

/// Gives back all access the system keeps for the app, except reading the
/// @p readable folders (the library) and reading and writing the @p writable
/// ones (an export that is running). Does nothing where access is not kept
/// per folder (desktop).
void retainFolderAccess(const QList<QUrl> &readable, const QList<QUrl> &writable = {});

} // namespace akroa::platform
