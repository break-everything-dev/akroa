// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Result.h>

#include <QJsonObject>
#include <QLatin1StringView>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace dogear {
class Clock;
}

namespace dogear::catalog {

class HttpClient;

struct DownloadConfig {
    /// Local directory (file:// URL) the manager owns: app-private persistent
    /// storage (ADR-017). Nothing is ever written anywhere else.
    QUrl directory;
    int maxConcurrent = 2;
    /// Most bytes the directory may hold, counting finished files, partial
    /// files and the bytes still expected for queued downloads. Negative
    /// means no limit.
    qint64 budgetBytes = -1;
    /// The app's network policy (metered connection, Wi-Fi only). Asked
    /// before every start and by reschedule(). Empty means always allowed.
    std::function<bool()> allowedNow;
};

enum class DownloadState { Queued, Running, Paused, Verifying, Finished, Failed, Cancelled };

struct DownloadRequest {
    QString provider; ///< providerid
    QString bookId;
    CatalogArtefact artefact;
    /// Catalogue metadata snapshot written into the manifest (ADR-011).
    CatalogBook book;
};

struct DownloadInfo {
    QString id;
    DownloadRequest request;
    QString fileName; ///< inside the download directory
    DownloadState state = DownloadState::Queued;
    qint64 receivedBytes = 0;
    qint64 totalBytes = -1; ///< -1 while unknown
    qint64 bytesPerSecond = 0;
    std::optional<Error> error; ///< set while Failed
    QUrl fileUrl;               ///< the finished file, once Finished
};

/// Downloads catalogue artefacts into one directory (OB-9, OB-14, ADR-011).
///
/// Each file is written as `<name>.part`, verified (MD5 when the catalogue
/// gives one, mismatch deletes the partial file and fails), then renamed
/// atomically to `<name>`, and a manifest `<name>.dogear.json` is written
/// next to it (provider, book id, source URL, size, MD5, finish time and the
/// catalogue snapshot). Transfers resume with Range when the server allows
/// (206) and restart cleanly when it does not (200). The queue is persisted
/// in the directory, so a killed app resumes after restore().
///
/// Downloaded bytes are never modified. Thread-confined; hashing runs on a
/// private worker thread.
class DownloadManager : public QObject
{
    Q_OBJECT

public:
    static constexpr QLatin1StringView PartSuffix{".part"};
    static constexpr QLatin1StringView ManifestSuffix{".dogear.json"};
    static constexpr QLatin1StringView QueueFileName{".dogear-queue.json"};

    /// @p http and @p clock must outlive the manager. Creates the directory.
    DownloadManager(HttpClient &http, const Clock &clock, DownloadConfig config,
                    QObject *parent = nullptr);
    ~DownloadManager() override;

    /// Reloads the queue an earlier instance persisted and resumes it.
    /// Call once, after connecting signals.
    Result<void> restore();

    /// Queues a download and returns its id. Fails with InvalidArgument (bad
    /// URL or name), Conflict (same file queued or already downloaded) or
    /// PermissionDenied (over budget).
    Result<QString> enqueue(const DownloadRequest &request);
    void pause(const QString &id);
    void resume(const QString &id);
    /// Stops and deletes the partial file.
    void cancel(const QString &id);
    /// Re-queues a failed download (resuming when possible).
    void retry(const QString &id);
    /// Deletes a finished download's file and its manifest, and forgets the
    /// download. Only a file this manager wrote is touched: it must lie in the
    /// download directory and carry our manifest; nothing else is ever
    /// deleted. Listening history lives elsewhere and is not affected.
    /// `NotFound` for an unknown id, `InvalidArgument` for an unfinished one
    /// (cancel() it), `PermissionDenied` for a file that is not ours.
    Result<void> remove(const QString &id);
    /// remove() for a finished file of an earlier session (finished downloads
    /// are not kept in the queue across restarts), by its URL.
    Result<void> removeFinishedFile(const QUrl &fileUrl);
    /// Re-evaluates allowedNow: stops running downloads (back to Queued,
    /// partial files kept) when not allowed, starts queued ones when allowed.
    void reschedule();

    void setMaxConcurrent(int maxConcurrent);
    void setBudgetBytes(qint64 budgetBytes);
    void setAllowedNow(std::function<bool()> allowedNow);

    /// This session's downloads, in queue order.
    [[nodiscard]] QList<DownloadInfo> downloads() const;
    [[nodiscard]] std::optional<DownloadInfo> download(const QString &id) const;
    /// Bytes currently stored in the download directory.
    [[nodiscard]] qint64 usedBytes() const;
    /// The download directory as a local path; empty when unusable.
    [[nodiscard]] QString directoryPath() const;

    /// The manifest written next to a finished download.
    [[nodiscard]] static Result<QJsonObject> readManifest(const QUrl &fileUrl);

Q_SIGNALS:
    void stateChanged(const QString &id, dogear::catalog::DownloadState state);
    void progress(const QString &id, qint64 receivedBytes, qint64 totalBytes,
                  qint64 bytesPerSecond);
    void finished(const QString &id, const QUrl &fileUrl);
    void failed(const QString &id, const dogear::Error &error);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace dogear::catalog
