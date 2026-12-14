// SPDX-License-Identifier: MIT
#include "MediaCommand.h"

#include "Logging.h"

#include <dogear/core/ports/MediaSession.h>

namespace dogear::platform {

bool dispatchMediaCommand(MediaSession &session, int command, qint64 value, double number)
{
    switch (static_cast<MediaCommand>(command)) {
    case MediaCommand::Play:
        Q_EMIT session.playRequested();
        return true;
    case MediaCommand::Pause:
        Q_EMIT session.pauseRequested();
        return true;
    case MediaCommand::TogglePlayPause:
        Q_EMIT session.togglePlayPauseRequested();
        return true;
    case MediaCommand::Stop:
        Q_EMIT session.stopRequested();
        return true;
    case MediaCommand::Next:
        Q_EMIT session.nextRequested();
        return true;
    case MediaCommand::Previous:
        Q_EMIT session.previousRequested();
        return true;
    case MediaCommand::SkipForward:
        Q_EMIT session.skipForwardRequested();
        return true;
    case MediaCommand::SkipBackward:
        Q_EMIT session.skipBackwardRequested();
        return true;
    case MediaCommand::SeekTo:
        Q_EMIT session.seekRequested(value);
        return true;
    case MediaCommand::SetSpeed:
        Q_EMIT session.speedRequested(number);
        return true;
    case MediaCommand::BecomingNoisy:
        Q_EMIT session.becomingNoisy();
        return true;
    case MediaCommand::InterruptionBegan:
        Q_EMIT session.interruptionBegan(value != 0);
        return true;
    case MediaCommand::InterruptionEnded:
        Q_EMIT session.interruptionEnded(value != 0);
        return true;
    }
    qCWarning(lcPlatform) << "Unknown media command" << command;
    return false;
}

} // namespace dogear::platform
