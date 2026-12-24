// SPDX-License-Identifier: MIT
#pragma once

#include "RoleListModel.h"

#include <akroa/catalog/CatalogTypes.h>

#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <utility>

class QJSEngine;
class QQmlEngine;
class QThread;

namespace akroa::app {

class AppContext;

/// QML singleton `Downloads` on catalog::DownloadManager (ADR-011/017):
/// files go to the app's persistent downloads directory, which is a managed
/// library root. A finished download is scanned like any book; when the
/// book was being streamed, the downloaded files are attached to that same
/// record (matched by the catalogue id of the manifest), so the position,
/// bookmarks and history continue. Download ids are the manager's strings.
class DownloadsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Downloads)
    QML_SINGLETON
    Q_PROPERTY(QVariant items READ itemsVariant CONSTANT)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY changed)
    Q_PROPERTY(double usedBytes READ usedBytes NOTIFY changed)
    Q_PROPERTY(double budgetBytes READ budgetBytes NOTIFY changed)
    Q_PROPERTY(bool metered READ metered NOTIFY changed)

public:
    explicit DownloadsBackend(AppContext &context, QObject *parent = nullptr);
    ~DownloadsBackend() override;
    static DownloadsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] RoleListModel *items() const { return m_items; }
    [[nodiscard]] QVariant itemsVariant() const { return QVariant::fromValue<QObject *>(items()); }
    [[nodiscard]] int activeCount() const;
    [[nodiscard]] double usedBytes() const;
    [[nodiscard]] double budgetBytes() const;
    /// On mobile data or another metered network (Android); never on the
    /// desktop. Notifies through changed().
    [[nodiscard]] bool metered() const;

    /// Asks the provider for the book's archive and queues it. With
    /// @p allowMetered ("Use mobile data now") downloads may use the current
    /// metered connection until the network is unmetered again. An
    /// @p automatic download stays quiet when it cannot start.
    void download(const catalog::CatalogBook &book, bool allowMetered = false,
                  bool automatic = false);
    /// The finished download @p book plays from; empty when it is not one.
    [[nodiscard]] QString downloadOf(const Book &book) const;
    /// DownloadState (contract enum) and progress 0..1 of this book's download.
    [[nodiscard]] std::pair<int, double> stateFor(const QString &provider,
                                                  const QString &bookId) const;
    void cancelFor(const QString &provider, const QString &bookId);
    /// Attaches finished downloads to the records they belong to (after a scan).
    void reconcile();

    Q_INVOKABLE void pause(const QString &downloadId);
    Q_INVOKABLE void resume(const QString &downloadId);
    Q_INVOKABLE void cancel(const QString &downloadId);
    Q_INVOKABLE void retry(const QString &downloadId);
    Q_INVOKABLE void pauseAll();
    Q_INVOKABLE void resumeAll();
    Q_INVOKABLE void remove(const QString &downloadId);
    /// Byte-identical copy into @p folderUrl (a local folder, or on Android
    /// a document tree picked with write access) on a worker thread (OB-14);
    /// the result arrives as exportFinished().
    Q_INVOKABLE void exportTo(const QString &downloadId, const QUrl &folderUrl);

Q_SIGNALS:
    void changed();
    void exportFinished(const QString &downloadId, bool ok, const QString &message);

private:
    void refresh();
    void onFinished(const QString &downloadId, const QUrl &fileUrl);
    void reportExport(const QString &downloadId, bool ok, const QString &message);
    void attach(const QString &provider, const QString &bookId, const QUrl &fileUrl);

    AppContext &m_context;
    RoleListModel *m_items;
    QList<QThread *> m_exports;
    bool m_reconcileAfterScan = false;
};

} // namespace akroa::app
