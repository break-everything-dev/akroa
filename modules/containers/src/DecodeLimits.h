// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/Config.h>
#include <dogear/core/Result.h>

namespace dogear::containers {

/// The guard against decompression bombs, applied to sizes an archive
/// declares before anything is decoded: ErrorCode::Unsupported when
/// producing @p decodedBytes from @p encodedBytes would break
/// Config::maxDecodedEntryBytes or, above the floor, Config::maxCompressionRatio.
[[nodiscard]] inline Result<void> checkDecodeLimits(qint64 decodedBytes, qint64 encodedBytes,
                                                    const Config &config)
{
    if (decodedBytes > config.maxDecodedEntryBytes) {
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("Entry of %1 bytes exceeds the limit of %2 bytes")
                             .arg(decodedBytes)
                             .arg(config.maxDecodedEntryBytes));
    }
    if (decodedBytes > config.compressionRatioFloorBytes
        && decodedBytes / qMax<qint64>(encodedBytes, 1) > config.maxCompressionRatio) {
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("Refusing to decode %1 bytes out of %2: the ratio exceeds "
                                        "the safety limit (decompression bomb?)")
                             .arg(decodedBytes)
                             .arg(encodedBytes));
    }
    return ok();
}

} // namespace dogear::containers
