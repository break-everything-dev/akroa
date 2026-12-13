// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QByteArray>
#include <QCryptographicHash>
#include <QString>

#include <atomic>

namespace dogear::catalog {

inline constexpr qint64 FileChunkBytes = 1024 * 1024;

/// Lower-case hex digest of a whole file, read in chunks. Blocking: call off
/// the GUI thread. Stops with ErrorCode::Cancelled when *stop becomes true.
[[nodiscard]] Result<QByteArray> hashFileHex(const QString &path,
                                             QCryptographicHash::Algorithm algorithm,
                                             const std::atomic_bool *stop = nullptr);

} // namespace dogear::catalog
