// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/playback/PlaybackConfig.h>

#include <QString>

namespace akroa::app {

class SettingsStore;

/// The one place where settings become module configuration
/// (ARCHITECTURE §3 "Configuration"). Everything not mapped here keeps the
/// module's default.
[[nodiscard]] playback::PlaybackConfig playbackConfigFrom(const SettingsStore &settings);

/// Whether a change of @p key can change playbackConfigFrom().
[[nodiscard]] bool affectsPlayback(const QString &key);

} // namespace akroa::app
