// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

namespace akroa::platform {

/// The system's folder picker (Android: ACTION_OPEN_DOCUMENT_TREE, ADR-027).
///
/// The access the user grants is persisted, so the returned URL stays
/// readable (or writable, for Access::ReadWrite) after a restart until the
/// folder is moved or the user revokes it. Thread-confined to the GUI thread.
class FolderPicker : public QObject
{
    Q_OBJECT

public:
    enum class Access {
        Read,      ///< Library folders: Akroa only ever reads them (OB-14).
        ReadWrite, ///< Export destinations: Akroa adds new files only.
    };

    using QObject::QObject;
    ~FolderPicker() override;

    /// Shows the picker. Exactly one of picked() or cancelled() follows,
    /// asynchronously, with the same @p purpose.
    virtual void pick(const QString &purpose, Access access) = 0;

Q_SIGNALS:
    void picked(const QString &purpose, const QUrl &folder);
    void cancelled(const QString &purpose);
};

} // namespace akroa::platform
