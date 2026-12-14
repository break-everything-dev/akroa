// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/core/ports/MediaSession.h>

#include <optional>

namespace dogear::platform {

/// Decides which PlaybackSnapshot updates are worth sending to the system's
/// media session. The player reports its position several times a second;
/// the system extrapolates a playing position by itself, so only changes it
/// cannot predict are sent: play/pause/buffering, speed, a position that
/// moved by more than JumpToleranceMs from the prediction (seek, skip,
/// stall), any move while paused, and a refresh every RefreshIntervalMs
/// while playing so the lock screen and logs stay close to the truth.
class SessionStatePolicy final
{
public:
    static constexpr qint64 RefreshIntervalMs = 10'000;
    static constexpr qint64 JumpToleranceMs = 2'000;

    /// @p nowMs is a monotonic clock in ms. Returns true when @p snapshot
    /// should be published, and then remembers it as the published state.
    [[nodiscard]] bool shouldPublish(const PlaybackSnapshot &snapshot, qint64 nowMs);

    /// Forget what was published (the session was cleared).
    void reset() { m_published.reset(); }

private:
    [[nodiscard]] bool differs(const PlaybackSnapshot &snapshot, qint64 nowMs) const;

    std::optional<PlaybackSnapshot> m_published;
    qint64 m_publishedAtMs = 0;
};

} // namespace dogear::platform
