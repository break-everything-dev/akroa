// SPDX-License-Identifier: MIT
#pragma once

#include <memory>

class QObject;

namespace dogear {
class FileAccess;
class MediaSession;
} // namespace dogear

/// Operating-system integration (docs/handoff/platform.md). The factories
/// return the Android implementation on Android and the desktop behaviour
/// elsewhere, so the composition root never needs a platform #if.
///
/// Create everything on the GUI thread, after the QGuiApplication.
namespace dogear::platform {

class FolderPicker;
class NetworkMonitor;

/// Media controls and background playback: on Android a MediaSession, a
/// mediaPlayback foreground service, audio focus, the becoming-noisy
/// receiver and wake locks (ADR-026, ADR-029). Elsewhere a NullMediaSession
/// (MPRIS and SMTC are later work).
[[nodiscard]] std::unique_ptr<MediaSession> createMediaSession(QObject *parent = nullptr);

/// True when createMediaSession() gives the system's media controls.
[[nodiscard]] bool hasSystemMediaControls();

/// Read-only access to the platform's document providers: on Android
/// content:// Storage Access Framework trees (ADR-027). nullptr where there
/// is none (desktop local files are the containers module's LocalFileAccess).
[[nodiscard]] std::unique_ptr<FileAccess> createDocumentFileAccess();

/// The system folder picker, or nullptr where the app shows its own dialog.
[[nodiscard]] std::unique_ptr<FolderPicker> createFolderPicker(QObject *parent = nullptr);

/// Reports metered connections (Android). Elsewhere it always says unmetered.
[[nodiscard]] std::unique_ptr<NetworkMonitor> createNetworkMonitor(QObject *parent = nullptr);

} // namespace dogear::platform
