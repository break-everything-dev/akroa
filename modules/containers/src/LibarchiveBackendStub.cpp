// SPDX-License-Identifier: GPL-3.0-or-later
// Built instead of LibarchiveBackend.cpp when libarchive is not available:
// only ZIP archives (stored and deflated entries) can be read.
#include "LibarchiveBackend.h"

namespace dogear::containers::libarchivebackend {

namespace {

Error notBuiltIn()
{
    return makeError(ErrorCode::Unsupported,
                     QStringLiteral("This build has no libarchive support"));
}

} // namespace

Capabilities capabilities()
{
    return {};
}

bool startsWithTarHeader(ByteSource &, ArchiveFormat)
{
    return false;
}

Result<ArchiveDirectory> readDirectory(ByteSource &, ArchiveFormat, const Config &)
{
    return notBuiltIn();
}

Result<std::unique_ptr<QIODevice>> openEntry(const std::shared_ptr<ByteSource> &,
                                             const ArchiveDirectory &, int, const Config &)
{
    return notBuiltIn();
}

} // namespace dogear::containers::libarchivebackend
