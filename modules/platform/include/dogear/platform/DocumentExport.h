// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/core/Result.h>

#include <QIODevice>
#include <QString>
#include <QUrl>

#include <memory>

namespace dogear::platform {

/// Writing a new file into a folder the user picked for an export (OB-14:
/// export is the only write outside Dogear's own storage). Deliberately not
/// part of FileAccess, which stays read-only.
///
/// On Android the folder is a Storage Access Framework tree picked with
/// FolderPicker::Access::ReadWrite. Elsewhere exports go to local folders
/// and this class supports nothing. Blocking: call from a worker thread.
class DocumentExport final
{
public:
    struct Created {
        QUrl url;                          ///< The new document.
        std::unique_ptr<QIODevice> device; ///< Open WriteOnly, empty.
    };

    /// True when create() can write into @p folder (Android content:// trees).
    [[nodiscard]] static bool canExportTo(const QUrl &folder);

    /// Creates a new document called @p displayName in @p folder and opens it
    /// for writing. The provider may change the name to avoid an existing
    /// one ("Book (1).zip"); nothing that exists is ever overwritten.
    [[nodiscard]] static Result<Created> create(const QUrl &folder, const QString &displayName,
                                                const QString &mimeType);

    /// Deletes a document that create() made (a failed export). Use it for
    /// nothing else.
    [[nodiscard]] static Result<void> removeCreated(const QUrl &document);
};

} // namespace dogear::platform
