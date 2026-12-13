// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ArchiveDirectory.h"

#include <dogear/containers/Config.h>
#include <dogear/core/Result.h>

#include <QIODevice>

#include <memory>

namespace dogear::containers {
class ByteSource;
}

/// Everything that needs libarchive: 7z, RAR and tar in all its wrappings.
///
/// libarchive is optional at build time. Without it the same functions
/// exist (LibarchiveBackendStub.cpp) and report that nothing is supported,
/// so no other file needs to know.
namespace dogear::containers::libarchivebackend {

struct Capabilities {
    bool available = false; ///< Built with libarchive at all.
    bool gzip = false;
    bool bzip2 = false;
    bool xz = false; ///< liblzma: .xz streams and the LZMA coders of 7z.
    bool zstd = false;
};

[[nodiscard]] Capabilities capabilities();

/// True when @p source decodes as the compressed tar @p format and its
/// first header reads cleanly. Used to tell "book.tar.xz" from a single
/// compressed file.
[[nodiscard]] bool startsWithTarHeader(ByteSource &source, ArchiveFormat format);

/// Lists @p source, which detection found to be @p format.
[[nodiscard]] Result<ArchiveDirectory> readDirectory(ByteSource &source, ArchiveFormat format,
                                                     const Config &config);

/// Opens entry @p index of @p directory for sequential decoding behind a
/// seekable device.
[[nodiscard]] Result<std::unique_ptr<QIODevice>>
openEntry(const std::shared_ptr<ByteSource> &source, const ArchiveDirectory &directory, int index,
          const Config &config);

} // namespace dogear::containers::libarchivebackend
