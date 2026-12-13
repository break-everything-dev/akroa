// SPDX-License-Identifier: GPL-3.0-or-later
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
/// Whether downloads may run now. Desktop connections count as unmetered,
/// so `downloads/wifiOnly` does not stop them there; offline mode does.
[[nodiscard]] bool downloadsAllowedNow(const SettingsStore &settings);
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
