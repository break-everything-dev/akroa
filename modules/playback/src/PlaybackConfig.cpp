// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/PlaybackConfig.h>

#include <algorithm>

namespace dogear::playback {

namespace {

/// Short books keep at least three quarters of their length seekable.
constexpr qint64 SeekEndGuardMaxDivisor = 4;

} // namespace

qint64 PlaybackConfig::rewindForPauseMs(qint64 pausedMs) const
{
    switch (rewindMode) {
    case RewindMode::Off:
        return 0;
    case RewindMode::Fixed:
        return std::max<qint64>(0, fixedRewindMs);
    case RewindMode::Smart:
        break;
    }

    // The table does not have to be sorted: the longest matching pause wins.
    qint64 bestPause = -1;
    qint64 rewind = 0;
    for (const SmartRewindStep &step : smartRewindSteps) {
        if (pausedMs >= step.pausedAtLeastMs && step.pausedAtLeastMs > bestPause) {
            bestPause = step.pausedAtLeastMs;
            rewind = step.rewindMs;
        }
    }
    return std::max<qint64>(0, rewind);
}

qint64 PlaybackConfig::finishedThresholdForMs(qint64 bookDurationMs) const
{
    const double fraction = std::clamp(finishedThresholdMaxFraction, 0.0, 1.0);
    const auto cap = static_cast<qint64>(static_cast<double>(bookDurationMs) * fraction);
    return std::clamp<qint64>(finishedThresholdMs, 0, std::max<qint64>(0, cap));
}

qint64 PlaybackConfig::seekEndGuardForMs(qint64 bookDurationMs) const
{
    const qint64 cap = std::max<qint64>(0, bookDurationMs / SeekEndGuardMaxDivisor);
    return std::clamp<qint64>(seekEndGuardMs, 0, cap);
}

} // namespace dogear::playback
