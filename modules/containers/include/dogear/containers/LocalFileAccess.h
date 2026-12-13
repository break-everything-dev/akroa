// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/ports/FileAccess.h>

namespace dogear::containers {

/// FileAccess for `file://` URLs. Read-only by construction: files are
/// opened with QIODevice::ReadOnly and nothing here can write, rename or
/// delete (OB-14).
///
/// Listing rules:
///  - Hidden entries (dot-files; the hidden attribute on Windows) are left
///    out unless Options::includeHidden is set.
///  - Symbolic links are followed and reported under the link's own URL
///    with the target's type, size and time. Broken links are left out.
///  - A linked directory that leads back to the listed directory or to one
///    of its ancestors is left out, so a recursive walk always terminates.
///
/// Thread-safe: the object is immutable and every call is independent.
class LocalFileAccess final : public FileAccess
{
public:
    struct Options {
        bool includeHidden = false;
    };

    LocalFileAccess() = default;
    explicit LocalFileAccess(Options options);

    [[nodiscard]] bool canHandle(const QUrl &url) const override;
    [[nodiscard]] Result<QList<FileEntry>> list(const QUrl &directory) const override;
    [[nodiscard]] Result<FileEntry> stat(const QUrl &url) const override;

    /// The returned device is an open, read-only QFile.
    [[nodiscard]] Result<std::unique_ptr<QIODevice>> openRead(const QUrl &file) const override;

private:
    Options m_options;
};

} // namespace dogear::containers
