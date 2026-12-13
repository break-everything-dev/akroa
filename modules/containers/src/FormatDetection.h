// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveFormat.h>

#include <QByteArrayView>

namespace dogear::containers {

class ByteSource;

/// detectFormat() for a source that is already wrapped; see ArchiveFormat.h.
[[nodiscard]] ArchiveFormat detectFormat(ByteSource &source, QStringView fileNameHint);

/// True when @p block, the first 512 bytes of a stream, is a tar header
/// (its checksum field matches).
[[nodiscard]] bool isTarHeader(QByteArrayView block);

/// Logs, once per format and process, that archives of @p format are being
/// skipped because this build cannot read them.
void warnUnsupportedFormatOnce(ArchiveFormat format);

} // namespace dogear::containers
