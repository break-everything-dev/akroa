// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/MediaLocator.h>
#include <dogear/core/Result.h>

#include <QIODevice>
#include <QUrl>

#include <memory>
#include <optional>

namespace dogear {

/// Turns a MediaLocator into bytes, hiding whether they come from a plain
/// file, the inside of an archive, or the network.
class MediaOpener
{
public:
    virtual ~MediaOpener() = default;

    /// A URL the audio engine can open by itself (a local file or an
    /// HTTP(S) stream). Returns nullopt when the bytes are only reachable
    /// through open(), e.g. for an entry inside an archive.
    [[nodiscard]] virtual std::optional<QUrl> directUrl(const MediaLocator &locator) const = 0;

    /// A read-only, seekable device positioned at the start of the stream.
    [[nodiscard]] virtual Result<std::unique_ptr<QIODevice>>
    open(const MediaLocator &locator) const = 0;
};

} // namespace dogear
