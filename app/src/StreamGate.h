// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/catalog/NetworkPolicy.h>
#include <akroa/core/ports/MediaOpener.h>

namespace akroa::app {

/// The MediaOpener the audio engine gets: local media goes straight to the
/// wrapped opener, a stream has to pass the NetworkPolicy first. In offline
/// mode, or for a server Akroa does not use, the engine never sees the
/// address. Thread-safe like its parts; both must outlive this object.
class StreamGate final : public MediaOpener
{
public:
    StreamGate(const MediaOpener &opener, const catalog::NetworkPolicy &policy);

    [[nodiscard]] std::optional<QUrl> directUrl(const MediaLocator &locator) const override;
    [[nodiscard]] Result<std::unique_ptr<QIODevice>>
    open(const MediaLocator &locator) const override;

private:
    const MediaOpener &m_opener;
    const catalog::NetworkPolicy &m_policy;
};

} // namespace akroa::app
