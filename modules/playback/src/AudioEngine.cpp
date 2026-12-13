// SPDX-License-Identifier: MIT
#include <akroa/playback/AudioEngine.h>

namespace akroa::playback {

// Anchors the vtable in this translation unit.
AudioEngine::~AudioEngine() = default;

void AudioEngine::prepareNext(const MediaLocator &locator)
{
    Q_UNUSED(locator)
}

} // namespace akroa::playback
