// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/core/ports/FileAccess.h>

namespace dogear::platform::android {

/// FileAccess for content:// Storage Access Framework trees (ADR-027),
/// registered next to LocalFileAccess in the app's CompositeFileAccess, so
/// the scanner, metadata and archive code read SAF folders unchanged.
/// Read-only like every FileAccess (OB-14). Thread-safe.
class ContentFileAccess final : public FileAccess
{
public:
    [[nodiscard]] bool canHandle(const QUrl &url) const override;
    [[nodiscard]] Result<QList<FileEntry>> list(const QUrl &directory) const override;
    [[nodiscard]] Result<FileEntry> stat(const QUrl &url) const override;
    [[nodiscard]] Result<std::unique_ptr<QIODevice>> openRead(const QUrl &file) const override;
};

} // namespace dogear::platform::android
