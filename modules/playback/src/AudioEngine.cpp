// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/AudioEngine.h>

namespace dogear::playback {

// Anchors the vtable in this translation unit.
AudioEngine::~AudioEngine() = default;

void AudioEngine::prepareNext(const MediaLocator &locator)
{
    Q_UNUSED(locator)
}

} // namespace dogear::playback
