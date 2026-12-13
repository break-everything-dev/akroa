// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/playback/PlaybackConfig.h>

#include <QString>

namespace dogear::app {

class SettingsStore;

/// The one place where settings become module configuration
/// (ARCHITECTURE §3 "Configuration"). Everything not mapped here keeps the
/// module's default.
[[nodiscard]] playback::PlaybackConfig playbackConfigFrom(const SettingsStore &settings);

/// Whether a change of @p key can change playbackConfigFrom().
[[nodiscard]] bool affectsPlayback(const QString &key);

} // namespace dogear::app
