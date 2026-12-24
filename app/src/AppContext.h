// SPDX-License-Identifier: MIT
#pragma once

#include "BookRows.h"

#include <akroa/catalog/HttpClient.h>

#include <akroa/core/Result.h>
#include <akroa/core/ports/Clock.h>
#include <akroa/platform/SystemPreferences.h>

#include <QObject>
#include <QTimer>

#include <memory>

#include <QSettings>

namespace akroa {
class FileAccess;
class MediaSession;
namespace containers {
class CompositeFileAccess;
class ContainerMediaOpener;
} // namespace containers
namespace storage {
class AppStateRepository;
class BookRepository;
class BookmarkRepository;
class Database;
class LibraryRootRepository;
class ProgressRepository;
class ProvenanceRepository;
} // namespace storage
namespace library {
class CoverStore;
} // namespace library
namespace catalog {
class DownloadManager;
class LibriVoxProvider;
class LinkResolver;
class NetworkPolicy;
struct LibriVoxConfig;
} // namespace catalog
namespace platform {
class FolderPicker;
class NetworkMonitor;
} // namespace platform
namespace playback {
class PlayerController;
class ProgressTracker;
class QtMultimediaEngine;
} // namespace playback
} // namespace akroa

namespace akroa::app {

class AppBackend;
class BackupService;
class CatalogBackend;
class DownloadsBackend;
class LibraryBackend;
class LibraryScanner;
class PlayerBackend;
class RecommendationService;
class RecommendationsBackend;
class SettingsBackend;
class SettingsStore;
class StreamGate;

/// The composition root: owns every module object and the QML backend
/// singletons, wires them together (docs/handoff/app.md has the graph) and
/// maps settings onto module configs.
///
/// One instance per process, created before the QML engine and destroyed
/// after it; current() is how the QML singletons and instantiable types
/// find it. Thread-confined to the GUI thread (the scanner and storage do
/// their own threading).
class AppContext : public QObject
{
    Q_OBJECT

public:
    struct Options {
        /// Database, covers and backups. Empty: QStandardPaths::AppLocalDataLocation.
        QString dataDirectory;
        /// Settings storage. Null: a default-constructed QSettings.
        std::unique_ptr<QSettings> settings;
        /// Load the last played book, paused, as the app starts (LR-RES-4).
        bool restoreLastBook = true;
        /// All catalogue traffic. Null: the real network client. Tests pass a fake.
        std::unique_ptr<catalog::HttpClient> http;
        /// High contrast, motion and text size of the system. Null: the real
        /// ones. Tests pass their own.
        std::unique_ptr<platform::SystemPreferences> systemPreferences;
        /// LibriVox request spacing; tests set it to 0. Negative: module default.
        qint64 libriVoxRequestIntervalMs = -1;
    };

    /// `Io` when the data directory cannot be created; database errors as
    /// storage reports them (a corrupt file is quarantined and replaced).
    [[nodiscard]] static Result<std::unique_ptr<AppContext>> create(Options options);
    ~AppContext() override;

    /// The live context, or nullptr.
    [[nodiscard]] static AppContext *current();

    [[nodiscard]] SettingsStore &settings() { return *m_settings; }
    [[nodiscard]] storage::Database &database() { return *m_database; }
    [[nodiscard]] storage::BookRepository &books() { return *m_books; }
    [[nodiscard]] storage::ProgressRepository &progress() { return *m_progress; }
    [[nodiscard]] storage::BookmarkRepository &bookmarks() { return *m_bookmarks; }
    [[nodiscard]] storage::LibraryRootRepository &roots() { return *m_roots; }
    [[nodiscard]] storage::AppStateRepository &appState() { return *m_appState; }
    [[nodiscard]] storage::ProvenanceRepository &provenance() { return *m_provenance; }
    [[nodiscard]] const Clock &clock() const { return m_clock; }
    [[nodiscard]] const FileAccess &files() const;
    [[nodiscard]] playback::PlayerController &player() { return *m_player; }
    [[nodiscard]] playback::ProgressTracker &tracker() { return *m_tracker; }
    [[nodiscard]] LibraryScanner &scanner() { return *m_scanner; }
    [[nodiscard]] library::CoverStore &covers() { return *m_covers; }
    [[nodiscard]] catalog::LibriVoxProvider &libriVox() { return *m_libriVox; }
    [[nodiscard]] catalog::LinkResolver &links() { return *m_links; }
    [[nodiscard]] catalog::DownloadManager &downloadManager() { return *m_downloadManager; }
    /// Offline mode and the servers Akroa may contact; every request asks it.
    [[nodiscard]] const catalog::NetworkPolicy &networkPolicy() const { return *m_networkPolicy; }
    /// Metered or not (platform module; never metered on the desktop).
    [[nodiscard]] platform::NetworkMonitor &network() { return *m_network; }
    /// What "Match the device" follows besides light and dark.
    [[nodiscard]] platform::SystemPreferences &systemPreferences() { return *m_systemPreferences; }
    /// The system folder picker (Android SAF), or nullptr: use a dialog.
    [[nodiscard]] platform::FolderPicker *folderPicker() const { return m_folderPicker.get(); }
    /// The listener chose "Use mobile data now": downloads run on this
    /// metered connection until the network is unmetered again.
    void allowMeteredDownloads();
    /// The managed library root that holds finished downloads (ADR-011).
    [[nodiscard]] LibraryRootId downloadsRoot() const { return m_downloadsRoot; }
    [[nodiscard]] QString downloadsDirectory() const;

    [[nodiscard]] BackupService &backups() { return *m_backups; }
    /// A picked folder or file that is in use (an export, a backup): its
    /// access is kept until finishedWith(), and then given back unless the
    /// library reads the same folder.
    void startUsing(const QUrl &location);
    void finishedWith(const QUrl &location);
    /// Gives back access to picked folders that nothing uses (Android).
    void releaseUnusedAccess();

    [[nodiscard]] RecommendationService &recommendations() { return *m_recommendationService; }
    [[nodiscard]] AppBackend *appBackend() const { return m_appBackend.get(); }
    [[nodiscard]] SettingsBackend *settingsBackend() const { return m_settingsBackend.get(); }
    [[nodiscard]] LibraryBackend *libraryBackend() const { return m_libraryBackend.get(); }
    [[nodiscard]] PlayerBackend *playerBackend() const { return m_playerBackend.get(); }
    [[nodiscard]] RecommendationsBackend *recommendationsBackend() const
    {
        return m_recommendations.get();
    }
    [[nodiscard]] CatalogBackend *catalogBackend() const { return m_catalog.get(); }
    [[nodiscard]] DownloadsBackend *downloadsBackend() const { return m_downloads.get(); }

    [[nodiscard]] QString dataDirectory() const { return m_dataDirectory; }
    [[nodiscard]] QString coversDirectory() const;
    [[nodiscard]] RowContext rowContext() const;

    /// Book records, progress or roots changed: libraryChanged() follows
    /// once, shortly (changes are coalesced).
    void notifyLibraryChanged();
    /// Saves the position and settings now (suspend, quit).
    Result<void> flush();

Q_SIGNALS:
    void libraryChanged();

private:
    AppContext();
    Result<void> init(Options &options);
    Result<void> openDatabase();
    void createModules();
    void applyOfflineMode();
    void applyExclusions();
    void createBackends();
    void wire();
    void applySettings(const QString &key);
    void createCatalog(Options &options);
    void ensureDownloadsRoot();
    void forgetOtherDownloadsRoots();

    QString m_dataDirectory;
    QString m_startupNotice;
    bool m_restored = false;
    QList<QUrl> m_locationsInUse;
    SystemClock m_clock;
    QTimer m_changeTimer;

    // Declaration order is construction order; destruction runs backwards,
    // so users are always destroyed before what they use.
    std::unique_ptr<SettingsStore> m_settings;
    std::unique_ptr<catalog::NetworkPolicy> m_networkPolicy;
    std::unique_ptr<storage::Database> m_database;
    std::unique_ptr<storage::BookRepository> m_books;
    std::unique_ptr<storage::ProgressRepository> m_progress;
    std::unique_ptr<storage::BookmarkRepository> m_bookmarks;
    std::unique_ptr<storage::LibraryRootRepository> m_roots;
    std::unique_ptr<storage::AppStateRepository> m_appState;
    std::unique_ptr<storage::ProvenanceRepository> m_provenance;
    std::unique_ptr<containers::CompositeFileAccess> m_files;
    std::unique_ptr<containers::ContainerMediaOpener> m_opener;
    std::unique_ptr<StreamGate> m_streamGate;
    std::unique_ptr<MediaSession> m_session;
    std::unique_ptr<platform::NetworkMonitor> m_network;
    std::unique_ptr<platform::SystemPreferences> m_systemPreferences;
    std::unique_ptr<platform::FolderPicker> m_folderPicker;
    bool m_meteredDownloadsAllowed = false;
    std::unique_ptr<playback::QtMultimediaEngine> m_engine;
    std::unique_ptr<playback::ProgressTracker> m_tracker;
    std::unique_ptr<playback::PlayerController> m_player;
    LibraryRootId m_downloadsRoot;
    std::unique_ptr<library::CoverStore> m_covers;
    std::unique_ptr<LibraryScanner> m_scanner;
    std::unique_ptr<catalog::HttpClient> m_http;
    std::unique_ptr<catalog::LibriVoxProvider> m_libriVox;
    std::unique_ptr<catalog::LinkResolver> m_links;
    std::unique_ptr<catalog::DownloadManager> m_downloadManager;
    std::unique_ptr<RecommendationService> m_recommendationService;
    std::unique_ptr<BackupService> m_backups;
    std::unique_ptr<AppBackend> m_appBackend;
    std::unique_ptr<SettingsBackend> m_settingsBackend;
    std::unique_ptr<LibraryBackend> m_libraryBackend;
    std::unique_ptr<PlayerBackend> m_playerBackend;
    std::unique_ptr<RecommendationsBackend> m_recommendations;
    std::unique_ptr<CatalogBackend> m_catalog;
    std::unique_ptr<DownloadsBackend> m_downloads;
};

} // namespace akroa::app
