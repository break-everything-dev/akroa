// SPDX-License-Identifier: MIT
#include "DownloadsBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "CatalogBackend.h"
#include "CatalogBooks.h"
#include "ConfigMapping.h"
#include "LibraryScanner.h"
#include "Logging.h"
#include "PlayerBackend.h"
#include "RecommendationService.h"

#include <akroa/recommend/Candidate.h>

#include <akroa/catalog/CatalogProvider.h>
#include <akroa/catalog/DownloadManager.h>
#include <akroa/catalog/Exporter.h>
#include <akroa/platform/DocumentExport.h>
#include <akroa/platform/NetworkMonitor.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/storage/BookRepository.h>

#include <QDir>
#include <QJSEngine>
#include <QMimeDatabase>
#include <QThread>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

namespace State = qmlenums::DownloadState;
namespace Notice = qmlenums::NoticeKind;

int contractState(catalog::DownloadState state)
{
    switch (state) {
    case catalog::DownloadState::Queued:
        return State::Queued;
    case catalog::DownloadState::Running:
        return State::Downloading;
    case catalog::DownloadState::Paused:
        return State::Paused;
    case catalog::DownloadState::Verifying:
        return State::Verifying;
    case catalog::DownloadState::Finished:
        return State::Completed;
    case catalog::DownloadState::Failed:
        return State::Failed;
    case catalog::DownloadState::Cancelled:
        break;
    }
    return State::None;
}

double fraction(const catalog::DownloadInfo &info)
{
    if (info.state == catalog::DownloadState::Finished)
        return 1.0;
    return info.totalBytes > 0 ? double(info.receivedBytes) / double(info.totalBytes) : 0.0;
}

QString failureText(const Error &error)
{
    switch (error.code) {
    case ErrorCode::PermissionDenied:
        return DownloadsBackend::tr("There is not enough room left in the download budget.");
    case ErrorCode::Corrupt:
        return DownloadsBackend::tr("The download arrived damaged. Try again.");
    default:
        return CatalogBackend::errorText(error);
    }
}

QString statusText(const catalog::DownloadInfo &info, bool inLibrary)
{
    switch (info.state) {
    case catalog::DownloadState::Queued:
        return DownloadsBackend::tr("Waiting");
    case catalog::DownloadState::Running:
        return DownloadsBackend::tr("Downloading");
    case catalog::DownloadState::Paused:
        return DownloadsBackend::tr("Paused");
    case catalog::DownloadState::Verifying:
        return DownloadsBackend::tr("Checking the download");
    case catalog::DownloadState::Finished:
        return inLibrary ? DownloadsBackend::tr("In your library")
                         : DownloadsBackend::tr("Downloaded");
    case catalog::DownloadState::Failed:
        return info.error ? failureText(*info.error) : DownloadsBackend::tr("Failed");
    case catalog::DownloadState::Cancelled:
        break;
    }
    return {};
}

} // namespace

DownloadsBackend::DownloadsBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_items(new RoleListModel({"downloadId", "providerId", "bookKey", "bookId", "title",
                                 "authors", "coverUrl", "state", "receivedBytes", "totalBytes",
                                 "progress", "bytesPerSecond", "errorText", "statusText"},
                                this))
{
    connect(&context.network(), &platform::NetworkMonitor::meteredChanged, this,
            &DownloadsBackend::changed);
    catalog::DownloadManager &manager = context.downloadManager();
    connect(&manager, &catalog::DownloadManager::stateChanged, this, &DownloadsBackend::refresh);
    connect(&manager, &catalog::DownloadManager::progress, this, &DownloadsBackend::refresh);
    connect(&manager, &catalog::DownloadManager::failed, this, &DownloadsBackend::refresh);
    connect(&manager, &catalog::DownloadManager::finished, this, &DownloadsBackend::onFinished);
    connect(&context.scanner(), &LibraryScanner::finished, this, &DownloadsBackend::reconcile);
    connect(&context, &AppContext::libraryChanged, this, &DownloadsBackend::refresh);
    refresh();
}

DownloadsBackend::~DownloadsBackend()
{
    for (QThread *thread : std::as_const(m_exports)) {
        thread->wait();
        delete thread;
    }
}

DownloadsBackend *DownloadsBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    DownloadsBackend *self = context ? context->downloadsBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

int DownloadsBackend::activeCount() const
{
    int active = 0;
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        active += d.state == catalog::DownloadState::Queued
            || d.state == catalog::DownloadState::Running
            || d.state == catalog::DownloadState::Verifying;
    }
    return active;
}

double DownloadsBackend::usedBytes() const
{
    return double(m_context.downloadManager().usedBytes());
}

double DownloadsBackend::budgetBytes() const
{
    return double(downloadBudgetBytes(m_context.settings()));
}

void DownloadsBackend::refresh()
{
    QList<QVariantMap> rows;
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        if (d.state == catalog::DownloadState::Cancelled)
            continue;
        const catalog::CatalogBook &book = d.request.book;
        const auto record = catalogBookRecord(m_context, d.request.provider, d.request.bookId);
        QStringList authors;
        for (const catalog::CatalogAuthor &a : book.authors)
            authors.append(a.displayName());
        rows.append({{u"downloadId"_s, d.id},
                     {u"providerId"_s, d.request.provider},
                     {u"bookKey"_s, d.request.bookId},
                     {u"bookId"_s, record ? static_cast<int>(record->value()) : 0},
                     {u"title"_s, book.title},
                     {u"authors"_s, authors.join(u", "_s)},
                     {u"coverUrl"_s, book.coverThumbnailUrl},
                     {u"state"_s, contractState(d.state)},
                     {u"receivedBytes"_s, double(d.receivedBytes)},
                     {u"totalBytes"_s, double(std::max<qint64>(0, d.totalBytes))},
                     {u"progress"_s, fraction(d)},
                     {u"bytesPerSecond"_s, double(d.bytesPerSecond)},
                     {u"errorText"_s, d.error ? failureText(*d.error) : QString()},
                     {u"statusText"_s, statusText(d, record.has_value())}});
    }
    m_items->setRows(rows);
    Q_EMIT changed();
}

bool DownloadsBackend::metered() const
{
    return m_context.network().isMetered();
}

void DownloadsBackend::download(const catalog::CatalogBook &book, bool allowMetered, bool automatic)
{
    if (allowMetered)
        m_context.allowMeteredDownloads();
    AppBackend *app = m_context.appBackend();
    catalog::CatalogProvider *provider = m_context.catalogBackend()->provider(book.provider);
    if (!provider || !m_context.catalogBackend()->online()) {
        if (automatic)
            return;
        app->post(Notice::Info, tr("Downloads need the catalogue; Akroa is offline."));
        return;
    }
    provider->downloadArtefacts(
        book, this,
        [this, book, automatic](const Result<QList<catalog::CatalogArtefact>> &artefacts) {
            AppBackend *notices = m_context.appBackend();
            if (!artefacts || artefacts.value().isEmpty()) {
                if (automatic)
                    return;
                notices->post(Notice::Error, tr("This book cannot be downloaded right now."));
                return;
            }
            catalog::DownloadRequest request;
            request.provider = book.provider;
            request.bookId = book.id;
            request.artefact = artefacts.value().first();
            request.book = book;
            if (auto queued = m_context.downloadManager().enqueue(request); !queued) {
                if (automatic)
                    return;
                notices->post(Notice::Error, failureText(queued.error()));
                return;
            }
            if (automatic)
                notices->post(Notice::Info, tr("Downloading the suggestion “%1”.").arg(book.title),
                              tr("Cancel"), [this, book]() { cancelFor(book.provider, book.id); });
            else
                notices->post(Notice::Info, tr("Downloading “%1”.").arg(book.title));
            refresh();
        });
}

std::pair<int, double> DownloadsBackend::stateFor(const QString &provider,
                                                  const QString &bookId) const
{
    std::pair<int, double> result{State::None, 0.0};
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        if (d.request.provider == provider && d.request.bookId == bookId
            && d.state != catalog::DownloadState::Cancelled)
            result = {contractState(d.state), fraction(d)};
    }
    return result;
}

QString DownloadsBackend::downloadOf(const Book &book) const
{
    const QString file = book.rootUrl.adjusted(QUrl::RemoveFragment).toLocalFile();
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        if (!file.isEmpty() && d.state == catalog::DownloadState::Finished
            && d.fileUrl.toLocalFile() == file)
            return d.id;
    }
    return {};
}

void DownloadsBackend::cancelFor(const QString &provider, const QString &bookId)
{
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        if (d.request.provider == provider && d.request.bookId == bookId)
            cancel(d.id);
    }
}

void DownloadsBackend::onFinished(const QString &, const QUrl &)
{
    refresh();
    // The scan makes it a book; reconcile() then attaches it (scanner finished).
    m_context.scanner().start({m_context.downloadsRoot()});
}

void DownloadsBackend::reconcile()
{
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        if (d.state == catalog::DownloadState::Finished && d.fileUrl.isValid())
            attach(d.request.provider, d.request.bookId, d.fileUrl);
    }
}

void DownloadsBackend::attach(const QString &provider, const QString &bookId, const QUrl &fileUrl)
{
    storage::BookRepository &books = m_context.books();
    std::optional<Book> archive;
    for (const Book &b : books.listByLibraryRoot(m_context.downloadsRoot()).valueOr({})) {
        if (b.rootUrl.adjusted(QUrl::RemoveFragment).toLocalFile() == fileUrl.toLocalFile())
            archive = b;
    }
    if (!archive)
        return; // not scanned yet
    const auto known = catalogBookRecord(m_context, provider, bookId);
    if (!known) {
        rememberCatalogBookRecord(m_context, provider, bookId, archive->id);
        return;
    }
    const auto streamed = books.find(*known);
    if (*known == archive->id || !streamed || streamed.value().sourceKind != BookSourceKind::Stream)
        return;
    auto downloaded = books.load(archive->id);
    if (!downloaded)
        return;

    // The streamed record keeps its id, position and history; it takes over
    // the downloaded files, and the scan's new record goes.
    playback::PlayerController &player = m_context.player();
    const bool loaded = player.hasBook() && player.book().id == *known;
    if (loaded)
        player.unload();
    QList<Track> tracks = downloaded.value().tracks;
    for (Track &t : tracks) {
        t.id = TrackId{};
        t.bookId = BookId{};
    }
    const CoverRef cover = downloaded.value().book.cover;
    if (auto removed = books.removeWithHistory(archive->id); !removed) {
        qCWarning(lcApp) << "Merging a download failed:" << removed.error();
        return;
    }
    storage::BookLocation location;
    location.sourceKind = archive->sourceKind;
    location.rootUrl = archive->rootUrl;
    location.libraryRootId = m_context.downloadsRoot();
    location.tracks = tracks;
    if (auto moved = books.relocate(*known, location); !moved) {
        qCWarning(lcApp) << "Attaching a download failed:" << moved.error();
        return;
    }
    if (auto record = books.load(*known);
        record && record.value().book.cover.isNull() && !cover.isNull()) {
        record.value().book.cover = cover;
        record.value().provenance.clear();
        (void)books.save(record.value());
    }
    if (loaded)
        (void)m_context.playerBackend()->loadBook(*known);
    m_context.notifyLibraryChanged();
    m_context.appBackend()->post(
        Notice::Success,
        tr("“%1” is downloaded and now plays from this device.").arg(streamed.value().title));
}

void DownloadsBackend::pause(const QString &downloadId)
{
    m_context.downloadManager().pause(downloadId);
}

void DownloadsBackend::resume(const QString &downloadId)
{
    m_context.downloadManager().resume(downloadId);
}

void DownloadsBackend::cancel(const QString &downloadId)
{
    if (const auto info = m_context.downloadManager().download(downloadId))
        m_context.recommendations().declineAutoDownload(
            recommend::externalKey(info->request.provider, info->request.bookId));
    m_context.downloadManager().cancel(downloadId);
}

void DownloadsBackend::retry(const QString &downloadId)
{
    m_context.downloadManager().retry(downloadId);
}

void DownloadsBackend::pauseAll()
{
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads())
        m_context.downloadManager().pause(d.id);
}

void DownloadsBackend::resumeAll()
{
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads())
        m_context.downloadManager().resume(d.id);
}

void DownloadsBackend::remove(const QString &downloadId)
{
    const auto info = m_context.downloadManager().download(downloadId);
    if (!info)
        return;
    if (info->state != catalog::DownloadState::Finished) {
        cancel(downloadId);
        return;
    }
    if (auto removed = m_context.downloadManager().remove(downloadId); !removed) {
        qCWarning(lcApp) << "Removing a download failed:" << removed.error();
        m_context.appBackend()->post(Notice::Error, tr("The download could not be removed."));
        return;
    }
    m_context.recommendations().declineAutoDownload(
        recommend::externalKey(info->request.provider, info->request.bookId));
    refresh();
    // The book stays with its history; the scan marks its files missing.
    m_context.scanner().start({m_context.downloadsRoot()});
    m_context.appBackend()->post(Notice::Info,
                                 tr("Removed the download. Your place and history are kept."));
}

namespace {

/// Export into a document folder the listener picked (Android SAF tree):
/// a new document, never an existing one; removed again if the copy fails.
Result<catalog::ExportOutcome> exportToDocument(const QUrl &source, const QUrl &folder,
                                                const QString &name,
                                                const catalog::ExportOptions &options)
{
    const QString mime =
        QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name();
    auto created = platform::DocumentExport::create(folder, name, mime);
    if (!created)
        return created.error();
    platform::DocumentExport::Created &document = created.value();
    auto outcome = catalog::Exporter::exportToDevice(source, *document.device, options);
    document.device->close();
    if (!outcome) {
        if (auto removed = platform::DocumentExport::removeCreated(document.url); !removed)
            qCWarning(lcApp) << "A failed export could not be removed:" << removed.error();
    }
    return outcome;
}

} // namespace

void DownloadsBackend::reportExport(const QString &downloadId, bool ok, const QString &message)
{
    m_context.appBackend()->post(ok ? Notice::Success : Notice::Error, message);
    Q_EMIT exportFinished(downloadId, ok, message);
}

void DownloadsBackend::exportTo(const QString &downloadId, const QUrl &folderUrl)
{
    const auto info = m_context.downloadManager().download(downloadId);
    const bool toDocuments = platform::DocumentExport::canExportTo(folderUrl);
    if (!info || info->state != catalog::DownloadState::Finished
        || (!folderUrl.isLocalFile() && !toDocuments)) {
        m_context.releaseUnusedAccess();
        reportExport(downloadId, false, tr("Only finished downloads can be exported."));
        return;
    }
    const QUrl source = info->fileUrl;
    const QString name = source.fileName();
    const QUrl target =
        toDocuments ? folderUrl : QUrl::fromLocalFile(QDir(folderUrl.toLocalFile()).filePath(name));
    catalog::ExportOptions options;
    if (const auto manifest = catalog::DownloadManager::readManifest(source))
        options.expectedMd5 = manifest.value().value(u"md5"_s).toString().toLatin1();
    auto outcome = std::make_shared<std::optional<Result<catalog::ExportOutcome>>>();
    QThread *thread = QThread::create([source, target, name, toDocuments, options, outcome]() {
        *outcome = toDocuments ? exportToDocument(source, target, name, options)
                               : catalog::Exporter::exportToFile(source, target, options);
    });
    m_exports.append(thread);
    m_context.startUsing(folderUrl);
    connect(thread, &QThread::finished, this,
            [this, thread, outcome, downloadId, folderUrl, target, name, toDocuments]() {
                m_context.finishedWith(folderUrl);
                m_exports.removeOne(thread);
                thread->deleteLater();
                const bool ok = outcome->has_value() && outcome->value().ok();
                const QString where =
                    toDocuments ? name : QDir::toNativeSeparators(target.toLocalFile());
                reportExport(downloadId, ok,
                             ok ? tr("Exported to %1.").arg(where)
                                : tr("The export failed; nothing was changed at the destination."));
            });
    thread->start();
}

} // namespace akroa::app
