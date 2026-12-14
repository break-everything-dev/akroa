// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/catalog/LinkResolver.h>
#include <dogear/playback/PlaybackConfig.h>
#include <dogear/recommend/AutoDownloadPlanner.h>
#include <dogear/recommend/SeriesNavigator.h>

#include <QString>

namespace dogear::app {

class SettingsStore;

/// The one place where settings become module configuration
/// (ARCHITECTURE §3 "Configuration"). Everything not mapped here keeps the
/// module's default.
[[nodiscard]] playback::PlaybackConfig playbackConfigFrom(const SettingsStore &settings);

/// Whether a change of @p key can change playbackConfigFrom().
[[nodiscard]] bool affectsPlayback(const QString &key);

/// Download budget in bytes (`downloads/storageBudgetGb`).
[[nodiscard]] qint64 downloadBudgetBytes(const SettingsStore &settings);
[[nodiscard]] int downloadConcurrency(const SettingsStore &settings);
/// Whether downloads may run now: not in offline mode, and not on a metered
/// network while `downloads/wifiOnly` is on (ADR-018). Desktop networks are
/// never metered (platform::NetworkMonitor).
[[nodiscard]] bool downloadsAllowedNow(const SettingsStore &settings,
                                       bool onMeteredNetwork = false);
/// Third-party link lookups only with the listener's consent (ADR-018).
[[nodiscard]] catalog::LinkResolverConfig linkResolverConfigFrom(const SettingsStore &settings);
/// Automatic downloads (off by default, ADR-018) and series navigation (ADR-021).
[[nodiscard]] recommend::AutoDownloadSettings
autoDownloadSettingsFrom(const SettingsStore &settings);
[[nodiscard]] recommend::SeriesNavigatorConfig
seriesNavigatorConfigFrom(const SettingsStore &settings);
/// Whether a change of @p key can change any of the catalogue settings above.
[[nodiscard]] bool affectsCatalog(const QString &key);

} // namespace dogear::app
