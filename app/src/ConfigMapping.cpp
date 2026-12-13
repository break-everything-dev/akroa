// SPDX-License-Identifier: GPL-3.0-or-later
#include "ConfigMapping.h"

#include "SettingsStore.h"

#include <limits>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

constexpr qint64 MsPerSecond = 1000;
constexpr qint64 Never = std::numeric_limits<qint64>::max() / 4;

qint64 secondsMs(const SettingsStore &s, const QString &key)
{
    return s.value(key).toLongLong() * MsPerSecond;
}

} // namespace

playback::PlaybackConfig playbackConfigFrom(const SettingsStore &s)
{
    playback::PlaybackConfig c;
    c.skipForwardMs = secondsMs(s, u"playback/skipForwardSeconds"_s);
    c.skipBackMs = secondsMs(s, u"playback/skipBackSeconds"_s);
    if (!s.value(u"playback/previousChapterRestarts"_s).toBool())
        c.previousChapterRestartThresholdMs = Never;

    c.defaultSpeed = s.value(u"playback/defaultSpeed"_s).toDouble();
    c.perBookSpeed = s.value(u"playback/speedScope"_s).toString() == "book"_L1;

    const QString rewind = s.value(u"playback/autoRewind"_s).toString();
    c.rewindMode = rewind == "off"_L1 ? playback::RewindMode::Off
        : rewind == "fixed"_L1        ? playback::RewindMode::Fixed
                                      : playback::RewindMode::Smart;
    c.fixedRewindMs = secondsMs(s, u"playback/fixedRewindSeconds"_s);
    c.minInterruptionRewindMs = secondsMs(s, u"playback/rewindAfterInterruptionSeconds"_s);
    c.finishedThresholdMs = secondsMs(s, u"playback/finishedThresholdSeconds"_s);

    c.sleepFadeMs = secondsMs(s, u"sleep/fadeSeconds"_s);
    if (!s.value(u"sleep/playButtonExtends"_s).toBool())
        c.sleepRestartWindowMs = 0;

    c.resumeAfterInterruption = s.value(u"controls/resumeAfterCalls"_s).toBool();
    c.duckPolicy = s.value(u"controls/onNavigationPrompt"_s).toString() == "duck"_L1
        ? playback::DuckPolicy::LowerVolume
        : playback::DuckPolicy::Pause;

    if (s.value(u"accessibility/keepUndoUntilDismissed"_s).toBool()) {
        c.undoOfferWallMs = Never;
        c.undoOfferPlayedMs = Never;
    }
    return c;
}

bool affectsPlayback(const QString &key)
{
    return key.startsWith("playback/"_L1) || key.startsWith("sleep/"_L1)
        || key.startsWith("controls/"_L1) || key == "accessibility/keepUndoUntilDismissed"_L1;
}

} // namespace dogear::app
