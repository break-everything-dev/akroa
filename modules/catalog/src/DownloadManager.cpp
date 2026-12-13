// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/DownloadManager.h>

#include <dogear/catalog/HttpClient.h>
#include <dogear/core/ports/Clock.h>

#include "FetchQueue.h"
#include "FileHash.h"
#include "Logging.h"
#include "Parse.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <map>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

constexpr int QueueFormatVersion = 1;
constexpr int ManifestFormatVersion = 1;
constexpr qint64 ProgressIntervalMs = 200;
constexpr qint64 SpeedWindowMs = 1000;
constexpr qsizetype MaxFileNameLength = 180;
constexpr int MaxRestarts = 1;
constexpr char16_t FirstPrintable = 0x20;
constexpr QLatin1Char Slash('/');
constexpr QByteArrayView BytesUnit{"bytes "};
constexpr QLatin1StringView ManifestFormat{"dogear.download"};

enum class PartFile { Keep, Delete };

struct StateName {
    DownloadState state;
    QLatin1StringView name;
};

constexpr StateName StateNames[] = {
    {DownloadState::Queued, QLatin1StringView("queued")},
    {DownloadState::Running, QLatin1StringView("running")},
    {DownloadState::Paused, QLatin1StringView("paused")},
    {DownloadState::Verifying, QLatin1StringView("verifying")},
    {DownloadState::Finished, QLatin1StringView("finished")},
    {DownloadState::Failed, QLatin1StringView("failed")},
    {DownloadState::Cancelled, QLatin1StringView("cancelled")},
};

QString stateName(DownloadState state)
{
    for (const StateName &entry : StateNames) {
        if (entry.state == state)
            return entry.name;
    }
    return u"queued"_s;
}

DownloadState stateFromName(const QString &name)
{
    for (const StateName &entry : StateNames) {
        if (entry.name == name)
            return entry.state;
    }
    return DownloadState::Queued;
}

/// Not finished and not cancelled: owns (or will own) a partial file.
bool isPending(DownloadState state)
{
    return state != DownloadState::Finished && state != DownloadState::Cancelled;
}

/// A plain basename: no directories, no control or reserved characters, no
/// leading dots. Empty when nothing usable is left.
QString sanitizeFileName(const QString &raw)
{
    const QString base = raw.section(Slash, -1).section(QLatin1Char('\\'), -1);
    QString out;
    out.reserve(base.size());
    for (const QChar c : base) {
        const bool unsafe = c.unicode() < FirstPrintable || c == u':' || c == u'*' || c == u'?'
            || c == u'"' || c == u'<' || c == u'>' || c == u'|';
        out.append(unsafe ? QChar(u'_') : c);
    }
    while (out.startsWith(u'.') || out.startsWith(u' '))
        out.remove(0, 1);
    return out.trimmed().left(MaxFileNameLength);
}

struct ContentRange {
    qint64 start = -1;
    qint64 total = -1;
};

ContentRange parseContentRange(const QByteArray &value)
{
    ContentRange range;
    const QByteArray v = value.trimmed();
    if (!v.startsWith(BytesUnit))
        return range;
    const QByteArray spec = v.mid(BytesUnit.size());
    const qsizetype dash = spec.indexOf('-');
    const qsizetype slash = spec.indexOf('/');
    if (dash <= 0 || slash <= dash)
        return range;
    bool ok = false;
    const qint64 start = spec.left(dash).toLongLong(&ok);
    if (!ok)
        return range;
    range.start = start;
    const qint64 total = spec.mid(slash + 1).toLongLong(&ok);
    if (ok)
        range.total = total;
    return range;
}

Error budgetError()
{
    return makeError(ErrorCode::PermissionDenied,
                     u"not enough download space left in the budget"_s);
}

} // namespace

struct DownloadItem {
    DownloadInfo info;
    bool resumable = true;
    int restarts = 0;
    qint64 rangeStart = -1;
    std::unique_ptr<HttpReply> reply;
    std::unique_ptr<QFile> file;
    QElapsedTimer speedWindow;
    qint64 speedWindowBytes = 0;
    QElapsedTimer sinceProgress;
    std::shared_ptr<std::atomic_bool> stopHashing;
};

struct DownloadManager::Private {
    Private(DownloadManager *owner, HttpClient &httpClient, const Clock &clockSource,
            DownloadConfig cfg)
        : q(owner)
        , http(httpClient)
        , clock(clockSource)
        , config(std::move(cfg))
    {
        pool.setMaxThreadCount(1);
    }

    DownloadItem *find(const QString &id)
    {
        const auto it = items.find(id);
        return it == items.end() ? nullptr : &it->second;
    }

    [[nodiscard]] QString finalPath(const QString &fileName) const
    {
        return directory + Slash + fileName;
    }
    [[nodiscard]] QString partPath(const DownloadItem &item) const
    {
        return finalPath(item.info.fileName) + PartSuffix;
    }
    [[nodiscard]] bool isInsideDirectory(const QString &fileName) const
    {
        return QFileInfo(QFileInfo(finalPath(fileName)).absoluteFilePath()).absolutePath()
            == directory;
    }

    [[nodiscard]] static qint64 expectedBytes(const DownloadItem &item)
    {
        const CatalogArtefact &a = item.info.request.artefact;
        if (item.info.totalBytes > 0)
            return item.info.totalBytes;
        if (a.sizeBytes > 0)
            return a.sizeBytes;
        return std::max<qint64>(a.estimatedSizeBytes, 0);
    }
    [[nodiscard]] qint64 outstandingBytes(const DownloadItem &item) const
    {
        return std::max<qint64>(0, expectedBytes(item) - QFileInfo(partPath(item)).size());
    }
    [[nodiscard]] qint64 usedBytes() const
    {
        qint64 used = 0;
        const QFileInfoList files =
            QDir(directory).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QFileInfo &file : files)
            used += file.size();
        return used;
    }
    [[nodiscard]] bool fitsBudget(const DownloadItem &candidate) const
    {
        if (config.budgetBytes < 0)
            return true;
        qint64 reserved = 0;
        for (const auto &[itemId, other] : items) {
            if (itemId != candidate.info.id && isPending(other.info.state)
                && other.info.state != DownloadState::Failed)
                reserved += outstandingBytes(other);
        }
        return usedBytes() + reserved + outstandingBytes(candidate) <= config.budgetBytes;
    }

    void setState(DownloadItem &item, DownloadState state)
    {
        item.info.state = state;
        persist();
        Q_EMIT q->stateChanged(item.info.id, state);
    }

    void persist() const
    {
        if (directory.isEmpty())
            return;
        QJsonArray entries;
        for (const QString &id : order) {
            const DownloadItem &item = items.at(id);
            if (!isPending(item.info.state))
                continue;
            const DownloadRequest &r = item.info.request;
            QJsonObject entry{{u"id"_s, id},
                              {u"fileName"_s, item.info.fileName},
                              {u"state"_s, stateName(item.info.state)},
                              {u"resumable"_s, item.resumable},
                              {u"provider"_s, r.provider},
                              {u"bookId"_s, r.bookId},
                              {u"artefact"_s, catalogArtefactToJson(r.artefact)},
                              {u"book"_s, catalogBookToJson(r.book)}};
            if (item.info.error) {
                entry.insert(u"errorCode"_s, static_cast<int>(item.info.error->code));
                entry.insert(u"errorMessage"_s, item.info.error->message);
            }
            entries.append(entry);
        }
        const QJsonObject root{{u"version"_s, QueueFormatVersion}, {u"downloads"_s, entries}};
        QSaveFile file(directory + Slash + QueueFileName);
        if (!file.open(QIODevice::WriteOnly)
            || file.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) < 0 || !file.commit())
            qCWarning(lcCatalog) << "could not save the download queue";
    }

    void scheduleSoon()
    {
        if (scheduled)
            return;
        scheduled = true;
        QTimer::singleShot(0, q, [this] {
            scheduled = false;
            schedule();
        });
    }

    [[nodiscard]] bool networkAllowed() const { return !config.allowedNow || config.allowedNow(); }

    void schedule()
    {
        if (!networkAllowed())
            return;
        const int limit = std::max(1, config.maxConcurrent);
        int running =
            static_cast<int>(std::count_if(items.cbegin(), items.cend(), [](const auto &e) {
                return e.second.info.state == DownloadState::Running;
            }));
        const QStringList ids = order;
        for (const QString &id : ids) {
            if (running >= limit)
                break;
            DownloadItem *item = find(id);
            if (!item || item->info.state != DownloadState::Queued)
                continue;
            start(*item);
            if (item->info.state == DownloadState::Running)
                ++running;
        }
    }

    void start(DownloadItem &item)
    {
        if (!fitsBudget(item)) {
            fail(item, budgetError(), PartFile::Keep);
            return;
        }
        const QString part = partPath(item);
        const qint64 have = QFileInfo(part).size();
        if (have > 0 && !item.resumable)
            QFile::remove(part);
        item.rangeStart = (have > 0 && item.resumable) ? have : -1;
        item.info.receivedBytes = std::max<qint64>(item.rangeStart, 0);
        item.info.error.reset();

        HttpRequest request;
        request.url = item.info.request.artefact.url;
        // Byte-identical copies (OB-14): never let a transfer encoding alter the bytes.
        request.headers.emplaceBack("Accept-Encoding", "identity");
        request.rangeStartBytes = item.rangeStart;
        item.reply = http.get(request);
        const QString id = item.info.id;
        HttpReply *reply = item.reply.get();
        QObject::connect(reply, &HttpReply::metaDataReady, q, [this, id] { onMetaData(id); });
        QObject::connect(reply, &HttpReply::dataReceived, q,
                         [this, id](const QByteArray &chunk) { onData(id, chunk); });
        QObject::connect(reply, &HttpReply::finished, q, [this, id] { onFinished(id); });
        item.speedWindow.start();
        item.speedWindowBytes = item.info.receivedBytes;
        item.sinceProgress.start();
        setState(item, DownloadState::Running);
    }

    void closeFile(DownloadItem &item)
    {
        if (item.file) {
            item.file->close();
            item.file.reset();
        }
    }

    void stopTransfer(DownloadItem &item)
    {
        disposeReply(item.reply);
        closeFile(item);
        item.info.bytesPerSecond = 0;
    }

    void fail(DownloadItem &item, const Error &error, PartFile part)
    {
        stopTransfer(item);
        if (item.stopHashing)
            item.stopHashing->store(true);
        if (part == PartFile::Delete)
            QFile::remove(partPath(item));
        item.info.error = error;
        qCWarning(lcCatalog) << "download failed:" << error;
        setState(item, DownloadState::Failed);
        Q_EMIT q->failed(item.info.id, error);
        scheduleSoon();
    }

    void restartFromZero(DownloadItem &item, const QString &reason)
    {
        if (item.restarts >= MaxRestarts) {
            fail(item, makeError(ErrorCode::Network, reason), PartFile::Delete);
            return;
        }
        ++item.restarts;
        qCInfo(lcCatalog) << "restarting a download from the beginning:" << reason;
        stopTransfer(item);
        QFile::remove(partPath(item));
        item.resumable = false;
        start(item);
    }

    void onMetaData(const QString &id)
    {
        DownloadItem *item = find(id);
        if (!item || !item->reply)
            return;
        const HttpReply &reply = *item->reply;
        const int status = reply.statusCode();
        const QByteArray acceptRanges = reply.header("Accept-Ranges").trimmed().toLower();
        if (acceptRanges == "none")
            item->resumable = false;
        if (status == parse::http::RangeNotSatisfiable && item->rangeStart > 0) {
            onRangeNotSatisfiable(*item);
            return;
        }
        if (status != parse::http::Ok && status != parse::http::PartialContent) {
            fail(*item, makeError(ErrorCode::Network, u"the server answered HTTP %1"_s.arg(status)),
                 PartFile::Keep);
            return;
        }
        bool lengthOk = false;
        const qint64 length = reply.header("Content-Length").trimmed().toLongLong(&lengthOk);
        qint64 total = -1;
        bool append = false;
        if (status == parse::http::PartialContent) {
            const ContentRange range = parseContentRange(reply.header("Content-Range"));
            if (item->rangeStart < 0 || range.start != item->rangeStart) {
                restartFromZero(*item, u"the server sent a different byte range"_s);
                return;
            }
            append = true;
            total = range.total >= 0 ? range.total : (lengthOk ? item->rangeStart + length : -1);
        } else {
            if (item->rangeStart > 0) {
                // Range ignored: start over cleanly, and do not ask again.
                qCInfo(lcCatalog) << "server ignored Range; downloading from the beginning";
                item->resumable = false;
            }
            item->rangeStart = -1;
            item->info.receivedBytes = 0;
            total = lengthOk ? length : -1;
        }
        const qint64 catalogueSize = item->info.request.artefact.sizeBytes;
        if (catalogueSize > 0 && total >= 0 && total != catalogueSize) {
            fail(*item,
                 makeError(ErrorCode::Corrupt, u"the file size differs from the catalogue"_s),
                 PartFile::Delete);
            return;
        }
        item->info.totalBytes = total >= 0 ? total : catalogueSize;
        if (!append)
            QFile::remove(partPath(*item));
        if (!fitsBudget(*item)) {
            fail(*item, budgetError(), append ? PartFile::Keep : PartFile::Delete);
            return;
        }
        auto file = std::make_unique<QFile>(partPath(*item));
        const QIODevice::OpenMode mode = append ? (QIODevice::WriteOnly | QIODevice::Append)
                                                : (QIODevice::WriteOnly | QIODevice::Truncate);
        if (!file->open(mode)) {
            fail(*item, makeError(ErrorCode::Io, u"cannot write into the download directory"_s),
                 PartFile::Keep);
            return;
        }
        item->file = std::move(file);
    }

    void onRangeNotSatisfiable(DownloadItem &item)
    {
        const qint64 have = QFileInfo(partPath(item)).size();
        const qint64 expected = item.info.request.artefact.sizeBytes;
        if (expected > 0 && have == expected) {
            stopTransfer(item);
            item.info.receivedBytes = have;
            item.info.totalBytes = have;
            verify(item);
            return;
        }
        restartFromZero(item, u"the server cannot resume this download"_s);
    }

    void onData(const QString &id, const QByteArray &chunk)
    {
        DownloadItem *item = find(id);
        if (!item || !item->file)
            return;
        if (item->file->write(chunk) != chunk.size()) {
            fail(*item, makeError(ErrorCode::Io, u"writing the download failed"_s), PartFile::Keep);
            return;
        }
        item->info.receivedBytes += chunk.size();
        if (item->info.totalBytes >= 0 && item->info.receivedBytes > item->info.totalBytes) {
            fail(*item,
                 makeError(ErrorCode::Corrupt, u"the server sent more bytes than announced"_s),
                 PartFile::Delete);
            return;
        }
        const qint64 windowMs = item->speedWindow.elapsed();
        if (windowMs >= SpeedWindowMs) {
            item->info.bytesPerSecond =
                (item->info.receivedBytes - item->speedWindowBytes) * parse::MsPerSecond / windowMs;
            item->speedWindowBytes = item->info.receivedBytes;
            item->speedWindow.restart();
        }
        if (item->sinceProgress.elapsed() >= ProgressIntervalMs)
            emitProgress(*item);
    }

    void emitProgress(DownloadItem &item)
    {
        item.sinceProgress.restart();
        Q_EMIT q->progress(item.info.id, item.info.receivedBytes, item.info.totalBytes,
                           item.info.bytesPerSecond);
    }

    void onFinished(const QString &id)
    {
        DownloadItem *item = find(id);
        if (!item || !item->reply || item->info.state != DownloadState::Running)
            return;
        const Result<void> outcome = item->reply->result();
        stopTransfer(*item);
        if (!outcome) {
            fail(*item, outcome.error(), PartFile::Keep);
            return;
        }
        if (item->info.totalBytes >= 0 && item->info.receivedBytes != item->info.totalBytes) {
            fail(*item, makeError(ErrorCode::Network, u"the transfer ended early"_s),
                 PartFile::Keep);
            return;
        }
        emitProgress(*item);
        verify(*item);
    }

    void verify(DownloadItem &item)
    {
        setState(item, DownloadState::Verifying);
        auto stop = std::make_shared<std::atomic_bool>(false);
        item.stopHashing = stop;
        const QString path = partPath(item);
        const QString id = item.info.id;
        DownloadManager *owner = q;
        // The manager's destructor waits for this pool, so `owner` outlives the task.
        pool.start([owner, path, id, stop] {
            const Result<QByteArray> md5 = hashFileHex(path, QCryptographicHash::Md5, stop.get());
            QMetaObject::invokeMethod(
                owner, [owner, id, md5] { owner->d->onVerified(id, md5); }, Qt::QueuedConnection);
        });
    }

    void onVerified(const QString &id, const Result<QByteArray> &md5)
    {
        DownloadItem *item = find(id);
        if (!item || item->info.state != DownloadState::Verifying)
            return;
        item->stopHashing.reset();
        if (!md5) {
            fail(*item, md5.error(), PartFile::Keep);
            return;
        }
        const QByteArray expected = item->info.request.artefact.md5.trimmed().toLower();
        if (!expected.isEmpty() && expected != md5.value()) {
            fail(*item,
                 makeError(ErrorCode::Corrupt, u"the download does not match its checksum"_s),
                 PartFile::Delete);
            return;
        }
        const QString target = finalPath(item->info.fileName);
        if (QFileInfo::exists(target)) {
            fail(*item, makeError(ErrorCode::Conflict, u"a file with that name already exists"_s),
                 PartFile::Keep);
            return;
        }
        if (!QFile::rename(partPath(*item), target)) {
            fail(*item, makeError(ErrorCode::Io, u"could not complete the download"_s),
                 PartFile::Keep);
            return;
        }
        const qint64 size = QFileInfo(target).size();
        if (!writeManifest(*item, md5.value(), size))
            qCWarning(lcCatalog) << "could not write the download manifest";
        item->info.fileUrl = QUrl::fromLocalFile(target);
        item->info.receivedBytes = size;
        item->info.totalBytes = size;
        setState(*item, DownloadState::Finished);
        Q_EMIT q->finished(id, item->info.fileUrl);
        scheduleSoon();
    }

    bool writeManifest(const DownloadItem &item, const QByteArray &md5, qint64 size) const
    {
        const DownloadRequest &r = item.info.request;
        QJsonObject manifest{
            {u"format"_s, QString(ManifestFormat)},
            {u"version"_s, ManifestFormatVersion},
            {u"provider"_s, r.provider},
            {u"bookId"_s, r.bookId},
            {u"sourceUrl"_s, r.artefact.url.toString(QUrl::FullyEncoded)},
            {u"fileName"_s, item.info.fileName},
            {u"sizeBytes"_s, QJsonValue(size)},
            {u"md5"_s, QString::fromLatin1(md5)},
            {u"catalogueMd5"_s, QString::fromLatin1(r.artefact.md5.toLower())},
            {u"verified"_s, !r.artefact.md5.isEmpty()},
            {u"finishedAt"_s, clock.nowUtc().toUTC().toString(Qt::ISODateWithMs)},
            {u"artefact"_s, catalogArtefactToJson(r.artefact)},
            {u"book"_s, catalogBookToJson(r.book)},
        };
        QSaveFile file(finalPath(item.info.fileName) + ManifestSuffix);
        return file.open(QIODevice::WriteOnly)
            && file.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented)) >= 0
            && file.commit();
    }

    DownloadManager *q;
    HttpClient &http;
    const Clock &clock;
    DownloadConfig config;
    QString directory; ///< absolute, cleaned; empty when unusable
    std::map<QString, DownloadItem> items;
    QStringList order;
    QThreadPool pool;
    bool scheduled = false;
};

DownloadManager::DownloadManager(HttpClient &http, const Clock &clock, DownloadConfig config,
                                 QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>(this, http, clock, std::move(config)))
{
    if (d->config.directory.isLocalFile()) {
        const QString path =
            QDir::cleanPath(QFileInfo(d->config.directory.toLocalFile()).absoluteFilePath());
        if (QDir().mkpath(path))
            d->directory = path;
    }
    if (d->directory.isEmpty())
        qCWarning(lcCatalog) << "the download directory is not a usable local directory";
}

DownloadManager::~DownloadManager()
{
    // Leave partial files and the persisted queue as they are: the next
    // instance resumes them (restore()).
    for (auto &[id, item] : d->items) {
        if (item.stopHashing)
            item.stopHashing->store(true);
        d->stopTransfer(item);
    }
    d->pool.waitForDone();
}

Result<void> DownloadManager::restore()
{
    if (d->directory.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"no usable download directory"_s);
    QFile file(d->directory + Slash + QueueFileName);
    if (!file.exists())
        return ok();
    if (!file.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::Io, u"cannot read the download queue"_s);
    const Result<QJsonObject> root = parse::jsonObject(file.readAll());
    if (!root)
        return makeError(ErrorCode::Corrupt, u"the download queue is damaged"_s);

    QStringList toVerify;
    const QJsonArray entries = root->value(u"downloads"_s).toArray();
    for (const QJsonValue &value : entries) {
        const QJsonObject e = value.toObject();
        const QString id = e.value(u"id"_s).toString();
        const Result<CatalogArtefact> artefact =
            catalogArtefactFromJson(e.value(u"artefact"_s).toObject());
        const QString fileName = sanitizeFileName(e.value(u"fileName"_s).toString());
        if (id.isEmpty() || d->items.count(id) != 0 || !artefact || fileName.isEmpty()
            || !d->isInsideDirectory(fileName))
            continue;
        DownloadItem item;
        item.info.id = id;
        item.info.fileName = fileName;
        item.info.request.provider = e.value(u"provider"_s).toString();
        item.info.request.bookId = e.value(u"bookId"_s).toString();
        item.info.request.artefact = artefact.value();
        const Result<CatalogBook> book = catalogBookFromJson(e.value(u"book"_s).toObject());
        if (book)
            item.info.request.book = book.value();
        item.resumable = e.value(u"resumable"_s).toBool(true);
        DownloadState state = stateFromName(e.value(u"state"_s).toString());
        if (state == DownloadState::Running)
            state = DownloadState::Queued; // the app was killed mid-transfer
        item.info.state = state;
        item.info.totalBytes = artefact->sizeBytes;
        item.info.receivedBytes = QFileInfo(d->partPath(item)).size();
        if (e.contains(u"errorCode"_s)) {
            item.info.error = makeError(static_cast<ErrorCode>(e.value(u"errorCode"_s).toInt()),
                                        e.value(u"errorMessage"_s).toString());
        }
        if (state == DownloadState::Verifying)
            toVerify.append(id);
        d->items.emplace(id, std::move(item));
        d->order.append(id);
    }
    for (const QString &id : toVerify)
        d->verify(*d->find(id));
    d->scheduleSoon();
    return ok();
}

Result<QString> DownloadManager::enqueue(const DownloadRequest &request)
{
    if (d->directory.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"no usable download directory"_s);
    const QUrl &url = request.artefact.url;
    if (!url.isValid() || (url.scheme() != "https"_L1 && url.scheme() != "http"_L1))
        return makeError(ErrorCode::InvalidArgument, u"downloads need an http(s) URL"_s);
    if (request.provider.isEmpty() || request.bookId.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"a download needs a provider and book id"_s);
    const QString fileName =
        sanitizeFileName(request.artefact.fileName.isEmpty() ? parse::lastPathSegment(url)
                                                             : request.artefact.fileName);
    if (fileName.isEmpty() || !d->isInsideDirectory(fileName))
        return makeError(ErrorCode::InvalidArgument, u"no usable file name for the download"_s);
    for (const auto &[itemId, other] : d->items) {
        if (isPending(other.info.state) && other.info.fileName == fileName)
            return makeError(ErrorCode::Conflict, u"this file is already being downloaded"_s);
    }
    if (QFileInfo::exists(d->finalPath(fileName)))
        return makeError(ErrorCode::Conflict, u"this file has already been downloaded"_s);

    DownloadItem item;
    item.info.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.info.request = request;
    item.info.fileName = fileName;
    item.info.totalBytes = request.artefact.sizeBytes;
    item.resumable = request.artefact.resumable != Knowledge::No;
    if (!d->fitsBudget(item))
        return budgetError();
    const QString id = item.info.id;
    d->items.emplace(id, std::move(item));
    d->order.append(id);
    d->persist();
    d->scheduleSoon();
    return id;
}

void DownloadManager::pause(const QString &id)
{
    DownloadItem *item = d->find(id);
    if (!item)
        return;
    if (item->info.state == DownloadState::Running) {
        d->stopTransfer(*item);
        d->setState(*item, DownloadState::Paused);
        d->scheduleSoon();
    } else if (item->info.state == DownloadState::Queued) {
        d->setState(*item, DownloadState::Paused);
    }
}

void DownloadManager::resume(const QString &id)
{
    DownloadItem *item = d->find(id);
    if (!item || item->info.state != DownloadState::Paused)
        return;
    d->setState(*item, DownloadState::Queued);
    d->scheduleSoon();
}

void DownloadManager::cancel(const QString &id)
{
    DownloadItem *item = d->find(id);
    if (!item || !isPending(item->info.state))
        return;
    d->stopTransfer(*item);
    if (item->stopHashing)
        item->stopHashing->store(true);
    QFile::remove(d->partPath(*item));
    item->info.error.reset();
    d->setState(*item, DownloadState::Cancelled);
    d->scheduleSoon();
}

void DownloadManager::retry(const QString &id)
{
    DownloadItem *item = d->find(id);
    if (!item || item->info.state != DownloadState::Failed)
        return;
    item->info.error.reset();
    item->restarts = 0;
    d->setState(*item, DownloadState::Queued);
    d->scheduleSoon();
}

Result<void> DownloadManager::remove(const QString &id)
{
    DownloadItem *item = d->find(id);
    if (!item)
        return makeError(ErrorCode::NotFound, u"no such download"_s);
    if (item->info.state != DownloadState::Finished)
        return makeError(ErrorCode::InvalidArgument, u"only finished downloads are removed"_s);
    if (auto removed = removeFinishedFile(item->info.fileUrl); !removed)
        return removed;
    d->items.erase(id);
    d->order.removeAll(id);
    d->persist();
    Q_EMIT stateChanged(id, DownloadState::Cancelled);
    return ok();
}

Result<void> DownloadManager::removeFinishedFile(const QUrl &fileUrl)
{
    const QFileInfo file(fileUrl.toLocalFile());
    // Ours only: a regular file directly in the download directory, with the
    // manifest we write next to every finished download.
    if (d->directory.isEmpty() || !fileUrl.isLocalFile() || file.isSymLink() || !file.isFile()
        || file.absolutePath() != d->directory || !d->isInsideDirectory(file.fileName())
        || !readManifest(fileUrl).ok())
        return makeError(ErrorCode::PermissionDenied, u"not a finished download of ours"_s);
    if (!QFile::remove(file.absoluteFilePath()))
        return makeError(ErrorCode::Io, u"the download could not be deleted"_s);
    QFile::remove(file.absoluteFilePath() + ManifestSuffix);
    return ok();
}

void DownloadManager::reschedule()
{
    if (!d->networkAllowed()) {
        for (auto &[id, item] : d->items) {
            if (item.info.state == DownloadState::Running) {
                d->stopTransfer(item);
                d->setState(item, DownloadState::Queued);
            }
        }
        return;
    }
    d->schedule();
}

void DownloadManager::setMaxConcurrent(int maxConcurrent)
{
    d->config.maxConcurrent = maxConcurrent;
    d->scheduleSoon();
}

void DownloadManager::setBudgetBytes(qint64 budgetBytes)
{
    d->config.budgetBytes = budgetBytes;
}

void DownloadManager::setAllowedNow(std::function<bool()> allowedNow)
{
    d->config.allowedNow = std::move(allowedNow);
    reschedule();
}

QList<DownloadInfo> DownloadManager::downloads() const
{
    QList<DownloadInfo> out;
    for (const QString &id : d->order)
        out.append(d->items.at(id).info);
    return out;
}

std::optional<DownloadInfo> DownloadManager::download(const QString &id) const
{
    const auto it = d->items.find(id);
    if (it == d->items.end())
        return std::nullopt;
    return it->second.info;
}

qint64 DownloadManager::usedBytes() const
{
    return d->directory.isEmpty() ? 0 : d->usedBytes();
}

QString DownloadManager::directoryPath() const
{
    return d->directory;
}

Result<QJsonObject> DownloadManager::readManifest(const QUrl &fileUrl)
{
    if (!fileUrl.isLocalFile())
        return makeError(ErrorCode::InvalidArgument, u"not a local file"_s);
    QFile file(fileUrl.toLocalFile() + ManifestSuffix);
    if (!file.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::NotFound, u"no download manifest"_s);
    return parse::jsonObject(file.readAll());
}

} // namespace dogear::catalog
