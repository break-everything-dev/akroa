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

/// Native, read-only ZIP support (PKWARE APPNOTE 6.3.x), written to be
/// audited: every multi-byte field goes through one bounds-checked reader,
/// every offset and size from the file is validated before it is used, and
/// nothing is allocated on the say-so of a header beyond
/// Config::maxDirectoryBytes.
///
/// Supported: ZIP64, the UTF-8 name flag with a code page 437 fallback,
/// Info-ZIP Unicode path and extended timestamp fields, data prepended to
/// the archive (self-extractors). Entries are *stored* (read in place) or
/// *deflated* (inflated with a seek index). Other compression methods are
/// listed but cannot be opened (Unsupported).
///
/// Not supported, and reported as errors: split/multi-disk archives
/// (Unsupported), encrypted entries (PermissionDenied).
namespace dogear::containers::zip {

/// True when the end of @p source holds an end-of-central-directory record,
/// i.e. it is a ZIP archive even if it does not start like one.
[[nodiscard]] bool hasEndOfCentralDirectory(ByteSource &source);

/// Reads the central directory, and only that: a few small reads at the end
/// of @p source plus the directory itself.
[[nodiscard]] Result<ArchiveDirectory> readDirectory(ByteSource &source, const Config &config);

/// Opens entry @p index of @p directory. Reads the entry's 30-byte local
/// header to find its data and checks it against the directory.
[[nodiscard]] Result<std::unique_ptr<QIODevice>>
openEntry(const std::shared_ptr<ByteSource> &source, const ArchiveDirectory &directory, int index,
          const Config &config);

} // namespace dogear::containers::zip
