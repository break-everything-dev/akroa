// SPDX-License-Identifier: MIT
#include "AppContext.h"

#include "AppBackend.h"
#include "BackupService.h"
#include "CatalogBackend.h"
#include "ConfigMapping.h"
#include "DownloadsBackend.h"
#include "LibraryBackend.h"
#include "Logging.h"
#include "ModuleLibraryScanner.h"
#include "PlayerBackend.h"
#include "RecommendationModels.h"
#include "RecommendationService.h"
#include "SettingsBackend.h"
#include "SettingsStore.h"
#include "StreamGate.h"

#include <akroa/catalog/DownloadManager.h>
#include <akroa/catalog/GuardedHttpClient.h>
#include <akroa/catalog/GuardedNetworkAccessManager.h>
#include <akroa/catalog/LibriVoxProvider.h>
#include <akroa/catalog/LinkResolver.h>
#include <akroa/catalog/NetworkHttpClient.h>
#include <akroa/catalog/NetworkPolicy.h>
#include <akroa/containers/CompositeFileAccess.h>
#include <akroa/containers/ContainerMediaOpener.h>
#include <akroa/containers/LocalFileAccess.h>
#include <akroa/core/ports/MediaSession.h>
#include <akroa/library/CoverStore.h>
#include <akroa/platform/FolderAccess.h>
#include <akroa/platform/FolderPicker.h>
#include <akroa/platform/NetworkMonitor.h>
#include <akroa/platform/Platform.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/playback/ProgressTracker.h>
#include <akroa/playback/QtMultimediaEngine.h>
#include <akroa/storage/AppStateRepository.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>
#include <akroa/storage/Database.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>
#include <akroa/storage/ProvenanceRepository.h>

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

AppContext *s_current = nullptr;
/// Library changes are coalesced for this long before views refresh.
constexpr int ChangeCoalesceMs = 100;
const QString OfflineModeKey = QStringLiteral("privacy/offlineMode");

/// The real network client on a manager that asks the policy, redirects included.
class PolicyHttpClient final : public catalog::HttpClient
{
public:
    explicit PolicyHttpClient(const catalog::NetworkPolicy &policy)
        : m_manager(policy)
        , m_client({}, &m_manager)
    {
    }
    std::unique_ptr<catalog::HttpReply> get(const catalog::HttpRequest &request) override
    {
        return m_client.get(request);
    }

private:
    catalog::GuardedNetworkAccessManager m_manager;
    catalog::NetworkHttpClient m_client;
};

} // namespace

AppContext::AppContext() = default;

AppContext::~AppContext()
{
    if (m_player)
        (void)flush();
    if (s_current == this)
        s_current = nullptr;
    // Explicit order: views first, then the scanner thread, then playback,
    // then what playback and the scanner use.
    m_backups.reset();
    m_downloads.reset();
    m_catalog.reset();
    m_recommendationService.reset();
    m_downloadManager.reset();
    m_links.reset();
    m_libriVox.reset();
    m_http.reset();
    m_recommendations.reset();
    m_playerBackend.reset();
    m_libraryBackend.reset();
    m_settingsBackend.reset();
    m_appBackend.reset();
    m_scanner.reset();
    m_player.reset();
    m_tracker.reset();
    m_engine.reset();
}

AppContext *AppContext::current()
{
    return s_current;
}

Result<std::unique_ptr<AppContext>> AppContext::create(Options options)
{
    std::unique_ptr<AppContext> context(new AppContext());
    if (auto result = context->init(options); !result)
        return result.error();
    return context;
}

Result<void> AppContext::init(Options &options)
{
    m_dataDirectory = options.dataDirectory.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        : options.dataDirectory;
    if (!QDir().mkpath(m_dataDirectory))
        return makeError(ErrorCode::Io, u"cannot create the data directory"_s);

    auto settings = SettingsStore::create(SettingsStore::bundledSchema(),
                                          options.settings ? std::move(options.settings)
                                                           : std::make_unique<QSettings>());
    if (!settings)
        return settings.error();
    m_settings = std::move(settings).value();
    m_networkPolicy = std::make_unique<catalog::NetworkPolicy>();

    if (auto restored = BackupService::applyStagedRestore(m_dataDirectory, m_clock); !restored) {
        qCWarning(lcApp) << "The backup was not restored:" << restored.error();
        m_startupNotice = tr("The backup could not be restored. Your library is as it was.");
    } else {
        m_restored = restored.value();
    }
    if (auto opened = openDatabase(); !opened)
        return opened;
    if (m_restored)
        BackupService::applyRestoredSettings(*m_appState, *m_settings);
    m_networkPolicy->setOnline(!m_settings->value(OfflineModeKey).toBool());
    m_systemPreferences = options.systemPreferences
        ? std::move(options.systemPreferences)
        : std::make_unique<platform::SystemPreferences>();
    createModules();
    createCatalog(options);
    ensureDownloadsRoot();
    if (m_restored)
        forgetOtherDownloadsRoots();
    s_current = this;
    createBackends();
    wire();
    if (!m_startupNotice.isEmpty())
        m_appBackend->post(qmlenums::NoticeKind::Warning, m_startupNotice);
    if (options.restoreLastBook)
        m_playerBackend->restoreLastBook();
    // LR-MIS-5: removed books can be restored for 30 days, then they go.
    constexpr int BinDays = 30;
    if (auto purged = m_books->purgeBinned(m_clock.nowUtc().addDays(-BinDays)); !purged)
        qCWarning(lcApp) << "Purging removed books failed:" << purged.error();
    m_recommendationService->refresh();
    if (m_restored) {
        m_appBackend->post(qmlenums::NoticeKind::Success, tr("Your backup is restored."));
        // Covers are not part of a backup, and folders may have changed since.
        m_scanner->start({}, true);
    }
    releaseUnusedAccess();
    return ok();
}

Result<void> AppContext::openDatabase()
{
    storage::DatabaseConfig config;
    config.filePath = QDir(m_dataDirectory).filePath(u"akroa.sqlite"_s);
    config.synchronous = storage::SynchronousMode::Normal; // ADR-028
    config.preMigrationSnapshotDirectory = QDir(m_dataDirectory).filePath(u"snapshots"_s);
    storage::OpenReport report;
    auto database = storage::Database::open(config, &report);
    if (!database && database.error().code == ErrorCode::Corrupt) {
        qCWarning(lcApp) << "The database was unreadable and has been set aside; starting afresh";
        m_startupNotice = tr("Your library database could not be read. It was kept as a copy "
                             "and a new one was started; your audiobook files are untouched.");
        database = storage::Database::open(config, &report);
    }
    if (!database)
        return database.error();
    m_database = std::move(database).value();
    m_books = std::make_unique<storage::BookRepository>(*m_database);
    m_progress = std::make_unique<storage::ProgressRepository>(*m_database);
    m_bookmarks = std::make_unique<storage::BookmarkRepository>(*m_database);
    m_roots = std::make_unique<storage::LibraryRootRepository>(*m_database);
    m_appState = std::make_unique<storage::AppStateRepository>(*m_database);
    m_provenance = std::make_unique<storage::ProvenanceRepository>(*m_database);
    return ok();
}

void AppContext::createModules()
{
    m_files = std::make_unique<containers::CompositeFileAccess>();
    m_files->add(std::make_unique<containers::LocalFileAccess>());
    if (auto documents = platform::createDocumentFileAccess()) // Android: content:// (ADR-027)
        m_files->add(std::move(documents));
    m_opener = std::make_unique<containers::ContainerMediaOpener>(*m_files);
    m_session = platform::createMediaSession(); // Android: ADR-026/029; else NullMediaSession
    m_network = platform::createNetworkMonitor();
    m_folderPicker = platform::createFolderPicker();
    m_streamGate = std::make_unique<StreamGate>(*m_opener, *m_networkPolicy);
    m_engine = std::make_unique<playback::QtMultimediaEngine>(*m_streamGate);
    m_tracker = std::make_unique<playback::ProgressTracker>(*m_progress, m_clock);
    m_player = std::make_unique<playback::PlayerController>(*m_engine, *m_tracker, m_clock);
    applySettings(u"playback/"_s);
    library::LibraryConfig libraryConfig;
    libraryConfig.coverDirectory = coversDirectory();
    m_covers = std::make_unique<library::CoverStore>(*m_files, *m_database, libraryConfig);
    m_scanner = std::make_unique<ModuleLibraryScanner>(*m_files, *m_database, *m_covers,
                                                       libraryConfig, m_clock);
    applyExclusions();
}

void AppContext::createBackends()
{
    m_recommendationService = std::make_unique<RecommendationService>(*this);
    m_appBackend = std::make_unique<AppBackend>(*this);
    m_settingsBackend = std::make_unique<SettingsBackend>(*this);
    m_playerBackend = std::make_unique<PlayerBackend>(*this);
    m_libraryBackend = std::make_unique<LibraryBackend>(*this);
    m_recommendations = std::make_unique<RecommendationsBackend>(*this);
    m_catalog = std::make_unique<CatalogBackend>(*this);
    m_downloads = std::make_unique<DownloadsBackend>(*this);
    m_backups = std::make_unique<BackupService>(*this);
}

void AppContext::wire()
{
    using playback::PlayerController;
    MediaSession *session = m_session.get();
    PlayerController *player = m_player.get();
    connect(player, &PlayerController::nowPlayingChanged, session, &MediaSession::setNowPlaying);
    connect(player, &PlayerController::snapshotChanged, session, &MediaSession::setPlaybackState);
    // Ticks too: a platform session forwards only drift, jumps and a periodic
    // refresh (the OS extrapolates a playing position by itself).
    connect(player, &PlayerController::positionChanged, session,
            [player, session]() { session->setPlaybackState(player->snapshot()); });
    connect(session, &MediaSession::togglePlayPauseRequested, player, &PlayerController::toggle);
    connect(session, &MediaSession::playRequested, player, &PlayerController::play);
    connect(session, &MediaSession::pauseRequested, player, &PlayerController::pause);
    connect(session, &MediaSession::stopRequested, player, &PlayerController::stop);
    connect(session, &MediaSession::skipForwardRequested, player, &PlayerController::skipForward);
    connect(session, &MediaSession::skipBackwardRequested, player, &PlayerController::skipBack);
    connect(session, &MediaSession::nextRequested, this, [this]() {
        if (m_settings->value(u"controls/nextPrevious"_s).toString() == "chapter"_L1)
            m_player->nextChapter();
        else
            m_player->skipForward();
    });
    connect(session, &MediaSession::previousRequested, this, [this]() {
        if (m_settings->value(u"controls/nextPrevious"_s).toString() == "chapter"_L1)
            m_player->previousChapter();
        else
            m_player->skipBack();
    });
    connect(session, &MediaSession::seekRequested, player, &PlayerController::seek);
    connect(session, &MediaSession::speedRequested, player, &PlayerController::setSpeed);
    connect(session, &MediaSession::interruptionBegan, player,
            &PlayerController::beginInterruption);
    connect(session, &MediaSession::interruptionEnded, player, &PlayerController::endInterruption);
    connect(session, &MediaSession::becomingNoisy, player, &PlayerController::audioBecomingNoisy);

    connect(m_network.get(), &platform::NetworkMonitor::meteredChanged, this, [this](bool metered) {
        if (!metered)
            m_meteredDownloadsAllowed = false; // "use mobile data now" ends with Wi-Fi
        m_downloadManager->reschedule();
        m_recommendationService->planAutoDownloads();
    });

    connect(m_settings.get(), &SettingsStore::changed, this, &AppContext::applySettings);
    connect(m_tracker.get(), &playback::ProgressTracker::progressSaved, this,
            &AppContext::notifyLibraryChanged);
    connect(m_scanner.get(), &LibraryScanner::libraryChanged, this,
            &AppContext::notifyLibraryChanged);
    connect(m_scanner.get(), &LibraryScanner::finished, this, [this](const ScanSummary &s) {
        if (s.cancelled)
            return;
        // Idle moment: drop cover files no book uses any more.
        if (auto collected = m_covers->collectGarbage(m_clock.nowUtc()); !collected)
            qCWarning(lcApp) << "Cover clean-up failed:" << collected.error();
    });
    RecommendationService *recommendations = m_recommendationService.get();
    connect(m_scanner.get(), &LibraryScanner::finished, recommendations,
            &RecommendationService::refresh);
    connect(this, &AppContext::libraryChanged, recommendations, &RecommendationService::refresh);
    connect(m_tracker.get(), &playback::ProgressTracker::progressSaved, recommendations,
            &RecommendationService::planAutoDownloads);
    m_changeTimer.setSingleShot(true);
    m_changeTimer.setInterval(ChangeCoalesceMs);
    connect(&m_changeTimer, &QTimer::timeout, this, &AppContext::libraryChanged);
}

void AppContext::createCatalog(Options &options)
{
    std::unique_ptr<catalog::HttpClient> client = std::move(options.http);
    if (!client)
        client = std::make_unique<PolicyHttpClient>(*m_networkPolicy);
    m_http = std::make_unique<catalog::GuardedHttpClient>(std::move(client), *m_networkPolicy);
    catalog::LibriVoxConfig libriVoxConfig;
    if (options.libriVoxRequestIntervalMs >= 0)
        libriVoxConfig.minRequestIntervalMs = options.libriVoxRequestIntervalMs;
    m_libriVox = std::make_unique<catalog::LibriVoxProvider>(*m_http, libriVoxConfig);
    m_links = std::make_unique<catalog::LinkResolver>(*m_http, linkResolverConfigFrom(*m_settings));
    catalog::DownloadConfig config;
    config.directory = QUrl::fromLocalFile(downloadsDirectory()); // ADR-017: persistent
    config.maxConcurrent = downloadConcurrency(*m_settings);
    config.budgetBytes = downloadBudgetBytes(*m_settings);
    config.allowedNow = [this]() {
        return downloadsAllowedNow(*m_settings,
                                   m_network->isMetered() && !m_meteredDownloadsAllowed);
    };
    QDir().mkpath(downloadsDirectory());
    m_downloadManager =
        std::make_unique<catalog::DownloadManager>(*m_http, m_clock, std::move(config));
    if (auto restored = m_downloadManager->restore(); !restored)
        qCWarning(lcApp) << "The download queue could not be restored:" << restored.error();
}

void AppContext::startUsing(const QUrl &location)
{
    m_locationsInUse.append(location);
}

void AppContext::finishedWith(const QUrl &location)
{
    m_locationsInUse.removeOne(location);
    releaseUnusedAccess();
}

void AppContext::releaseUnusedAccess()
{
    const auto roots = m_roots->list();
    // While a picker is open its result may already be granted, but is not
    // known here yet; the next occasion takes care of the rest.
    if (!roots || (m_folderPicker && m_folderPicker->isBusy()))
        return;
    QList<QUrl> library;
    for (const LibraryRoot &root : roots.value())
        library.append(root.url);
    platform::retainFolderAccess(library, m_locationsInUse);
}

void AppContext::forgetOtherDownloadsRoots()
{
    // A backup from another computer or account names that one's folder.
    for (const LibraryRoot &root : m_roots->list().valueOr({})) {
        if (!root.managedDownloads || root.id == m_downloadsRoot)
            continue;
        QList<BookId> gone;
        for (const Book &book : m_books->listByLibraryRoot(root.id).valueOr({}))
            gone.append(book.id);
        (void)m_books->setAvailability(gone, Availability::Missing);
        if (auto removed = m_roots->remove(root.id); !removed)
            qCWarning(lcApp) << "An old downloads folder stays listed:" << removed.error();
    }
}

void AppContext::ensureDownloadsRoot()
{
    const QUrl url = QUrl::fromLocalFile(downloadsDirectory());
    if (const auto known = m_roots->findByUrl(url); known && known.value()) {
        m_downloadsRoot = known.value()->id;
        return;
    }
    LibraryRoot root;
    root.url = url;
    root.displayName = tr("Downloads");
    root.managedDownloads = true;
    if (auto added = m_roots->add(root))
        m_downloadsRoot = added.value().id;
    else
        qCWarning(lcApp) << "The downloads folder could not be registered:" << added.error();
}

QString AppContext::downloadsDirectory() const
{
    return QDir(m_dataDirectory).filePath(u"downloads"_s);
}

void AppContext::applyOfflineMode()
{
    const bool online = !m_settings->value(OfflineModeKey).toBool();
    m_networkPolicy->setOnline(online);
    if (online || !m_player->hasBook() || m_player->book().sourceKind != BookSourceKind::Stream)
        return;
    // A stream that is open would go on using the network.
    const bool wasPlaying = m_player->isPlaying();
    m_player->stop();
    if (wasPlaying)
        m_appBackend->post(qmlenums::NoticeKind::Info,
                           tr("Offline mode stopped the stream. Your place is saved."));
}

void AppContext::applyExclusions()
{
    m_scanner->setExclusions(excludedFolderNames(*m_settings),
                             m_settings->value(u"library/lookInsideArchives"_s).toBool());
}

void AppContext::applySettings(const QString &key)
{
    if (key == OfflineModeKey)
        applyOfflineMode();
    if (affectsScanning(key)) {
        applyExclusions();
        m_scanner->start(); // what was left out so far shows up at once
    }
    if (affectsCatalog(key) && m_downloadManager) {
        m_downloadManager->setBudgetBytes(downloadBudgetBytes(*m_settings));
        m_downloadManager->setMaxConcurrent(downloadConcurrency(*m_settings));
        m_downloadManager->reschedule();
        m_links->setConfig(linkResolverConfigFrom(*m_settings));
    }
    if (!affectsPlayback(key))
        return;
    const playback::PlaybackConfig config = playbackConfigFrom(*m_settings);
    m_player->setConfig(config);
    m_tracker->setConfig(config);
}

const FileAccess &AppContext::files() const
{
    return *m_files;
}

QString AppContext::coversDirectory() const
{
    return QDir(m_dataDirectory).filePath(u"covers"_s);
}

RowContext AppContext::rowContext() const
{
    RowContext context;
    context.coversDirectory = coversDirectory();
    context.books = m_books.get();
    context.defaultSpeed = m_settings->value(u"playback/defaultSpeed"_s).toDouble();
    context.timeLeftAtSpeed = m_settings->value(u"playback/timeLeftReflectsSpeed"_s).toBool();
    return context;
}

void AppContext::allowMeteredDownloads()
{
    if (m_meteredDownloadsAllowed || !m_network->isMetered())
        return;
    m_meteredDownloadsAllowed = true;
    m_downloadManager->reschedule();
}

void AppContext::notifyLibraryChanged()
{
    if (!m_changeTimer.isActive())
        m_changeTimer.start();
}

Result<void> AppContext::flush()
{
    m_settings->sync();
    return m_player->flush();
}

} // namespace akroa::app
