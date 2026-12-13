// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <dogear/core/Ids.h>

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace dogear::app {

class AppContext;
struct ScanSummary;

/// QML singleton `Library`: roots, scanning, the home-screen lists, missing
/// books and the per-book operations of the contract. Reads and writes go
/// through the storage repositories; scanning through LibraryScanner.
class LibraryBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Library)
    QML_SINGLETON

    Q_PROPERTY(int bookCount READ bookCount NOTIFY countsChanged)
    Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY countsChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanChanged)
    Q_PROPERTY(double scanProgress READ scanProgress NOTIFY scanChanged)
    Q_PROPERTY(QString scanStatusText READ scanStatusText NOTIFY scanChanged)
    Q_PROPERTY(bool missingPromptPending READ missingPromptPending NOTIFY missingPromptChanged)
    Q_PROPERTY(QVariant lastScanSummary READ lastScanSummary NOTIFY scanChanged)
    Q_PROPERTY(QVariant roots READ rootsVariant CONSTANT)
    Q_PROPERTY(QVariant continueListening READ continueListeningVariant CONSTANT)
    Q_PROPERTY(QVariant recentlyAdded READ recentlyAddedVariant CONSTANT)
    Q_PROPERTY(QVariant recentlyFinished READ recentlyFinishedVariant CONSTANT)
    Q_PROPERTY(QVariant missingBooks READ missingBooksVariant CONSTANT)

public:
    explicit LibraryBackend(AppContext &context, QObject *parent = nullptr);
    static LibraryBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] int bookCount() const { return m_bookCount; }
    [[nodiscard]] bool isEmpty() const { return m_bookCount == 0; }
    [[nodiscard]] bool scanning() const { return m_scanning; }
    [[nodiscard]] double scanProgress() const { return m_scanProgress; }
    [[nodiscard]] QString scanStatusText() const { return m_scanStatusText; }
    [[nodiscard]] bool missingPromptPending() const { return m_missingPromptPending; }
    /// `{newCount, updatedCount, relocatedCount, missingCount, failedCount, failures: [{name,
    /// reason}]}`.
    [[nodiscard]] QVariant lastScanSummary() const { return m_lastScanSummary; }
    [[nodiscard]] RoleListModel *roots() const { return m_roots; }
    [[nodiscard]] QVariant rootsVariant() const { return QVariant::fromValue<QObject *>(roots()); }
    [[nodiscard]] RoleListModel *continueListening() const { return m_continue; }
    [[nodiscard]] QVariant continueListeningVariant() const
    {
        return QVariant::fromValue<QObject *>(continueListening());
    }
    [[nodiscard]] RoleListModel *recentlyAdded() const { return m_recentlyAdded; }
    [[nodiscard]] QVariant recentlyAddedVariant() const
    {
        return QVariant::fromValue<QObject *>(recentlyAdded());
    }
    [[nodiscard]] RoleListModel *recentlyFinished() const { return m_recentlyFinished; }
    [[nodiscard]] QVariant recentlyFinishedVariant() const
    {
        return QVariant::fromValue<QObject *>(recentlyFinished());
    }
    [[nodiscard]] RoleListModel *missingBooks() const { return m_missing; }
    [[nodiscard]] QVariant missingBooksVariant() const
    {
        return QVariant::fromValue<QObject *>(missingBooks());
    }

    Q_INVOKABLE void addRoot(const QUrl &location);
    Q_INVOKABLE void removeRoot(int rootId);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void cancelScan();
    /// Scans one library folder (e.g. after reconnecting a drive).
    Q_INVOKABLE void rescanRoot(int rootId);
    Q_INVOKABLE void resolveMissing(const QVariantList &bookIds, bool keepHistory);
    Q_INVOKABLE void markFinished(int bookId);
    Q_INVOKABLE void markUnfinished(int bookId);
    Q_INVOKABLE void restart(int bookId);
    Q_INVOKABLE void removeBook(int bookId, bool deleteHistory);
    Q_INVOKABLE void setCover(int bookId, const QUrl &imageUrl);
    Q_INVOKABLE void resetCover(int bookId);
    Q_INVOKABLE void updateBook(int bookId, const QVariantMap &changes);
    Q_INVOKABLE void addTag(int bookId, const QVariant &kind, const QString &name);
    Q_INVOKABLE void removeTag(int bookId, int tagId);

    /// Re-reads every list now (normally driven by AppContext::libraryChanged).
    void refresh();

Q_SIGNALS:
    void countsChanged();
    void scanChanged();
    void missingPromptChanged();
    /// Raised only when items could not be read (QA-8); @p summary as lastScanSummary.
    void scanFailed(const QVariant &summary);

private:
    void onScanProgress(double fraction, const QString &text);
    void onScanFinished(const ScanSummary &summary);
    void reportScanFailures(const ScanSummary &summary);
    void setMissingPrompt(bool pending);
    void changed();
    void markFinishedSilently(BookId id, bool finished);
    [[nodiscard]] bool isLoaded(BookId id) const;
    [[nodiscard]] QString titleOf(BookId id) const;

    AppContext &m_context;
    RoleListModel *m_roots;
    RoleListModel *m_continue;
    RoleListModel *m_recentlyAdded;
    RoleListModel *m_recentlyFinished;
    RoleListModel *m_missing;
    int m_bookCount = 0;
    bool m_scanning = false;
    double m_scanProgress = -1.0;
    QString m_scanStatusText;
    bool m_missingPromptPending = false;
    QVariantMap m_lastScanSummary;
};

} // namespace dogear::app
