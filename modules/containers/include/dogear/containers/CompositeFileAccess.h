// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/ports/FileAccess.h>

#include <memory>
#include <vector>

namespace dogear::containers {

/// Forwards each call to the first registered FileAccess whose canHandle()
/// accepts the URL, so `file://` (LocalFileAccess) and Android `content://`
/// (provided by the platform module) sit behind one object.
///
/// URLs nobody handles fail with ErrorCode::Unsupported.
///
/// Register everything before sharing the object between threads; after
/// that it is thread-safe as long as the registered backends are.
class CompositeFileAccess final : public FileAccess
{
public:
    CompositeFileAccess() = default;

    /// Registers a backend owned by somebody else; it must outlive this object.
    void add(const FileAccess &backend);

    /// Registers a backend and takes ownership of it.
    void add(std::unique_ptr<FileAccess> backend);

    [[nodiscard]] bool canHandle(const QUrl &url) const override;
    [[nodiscard]] Result<QList<FileEntry>> list(const QUrl &directory) const override;
    [[nodiscard]] Result<FileEntry> stat(const QUrl &url) const override;
    [[nodiscard]] Result<std::unique_ptr<QIODevice>> openRead(const QUrl &file) const override;

private:
    [[nodiscard]] const FileAccess *backendFor(const QUrl &url) const;

    std::vector<const FileAccess *> m_backends;
    std::vector<std::unique_ptr<FileAccess>> m_owned;
};

} // namespace dogear::containers
