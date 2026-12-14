// SPDX-License-Identifier: MIT
#include "SessionStatePolicy.h"

#include <cmath>

namespace dogear::platform {

namespace {

constexpr double SpeedEpsilon = 0.001;

} // namespace

bool SessionStatePolicy::shouldPublish(const PlaybackSnapshot &snapshot, qint64 nowMs)
{
    if (m_published && !differs(snapshot, nowMs))
        return false;
    m_published = snapshot;
    m_publishedAtMs = nowMs;
    return true;
}

bool SessionStatePolicy::differs(const PlaybackSnapshot &snapshot, qint64 nowMs) const
{
    const PlaybackSnapshot &last = *m_published;
    if (snapshot.playing != last.playing || snapshot.buffering != last.buffering
        || std::abs(snapshot.speed - last.speed) > SpeedEpsilon
        || snapshot.canGoNext != last.canGoNext || snapshot.canGoPrevious != last.canGoPrevious)
        return true;
    if (!snapshot.playing || snapshot.buffering)
        return snapshot.positionMs != last.positionMs;
    const qint64 elapsedMs = nowMs - m_publishedAtMs;
    if (elapsedMs >= RefreshIntervalMs)
        return true;
    const double predictedMs = double(last.positionMs) + double(elapsedMs) * last.speed;
    return std::abs(double(snapshot.positionMs) - predictedMs) > double(JumpToleranceMs);
}

} // namespace dogear::platform
