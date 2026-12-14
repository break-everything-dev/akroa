// SPDX-License-Identifier: MIT
#pragma once

#include <QtGlobal>

namespace dogear {
class MediaSession;
} // namespace dogear

namespace dogear::platform {

/// What the operating system asks the player to do. The numbers cross JNI:
/// keep them in step with MediaBridge.java (CMD_*).
enum class MediaCommand : int {
    Play = 1,
    Pause = 2,
    TogglePlayPause = 3,
    Stop = 4,
    Next = 5,     ///< "Next" key: the app maps it to a skip or a chapter (LR-INT-6).
    Previous = 6, ///< "Previous" key, likewise.
    SkipForward = 7,
    SkipBackward = 8,
    SeekTo = 9,             ///< value = position in ms on the book's timeline.
    SetSpeed = 10,          ///< number = speed factor.
    BecomingNoisy = 11,     ///< Headphones unplugged / Bluetooth audio lost.
    InterruptionBegan = 12, ///< value = 1 when the other app only asked us to duck.
    InterruptionEnded = 13, ///< value = 1 when playback may resume.
};

/// Emits the MediaSession signal for @p command. Returns false (and emits
/// nothing) for an unknown code. Call on the session's thread.
bool dispatchMediaCommand(MediaSession &session, int command, qint64 value, double number);

} // namespace dogear::platform
