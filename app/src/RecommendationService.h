// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Ids.h>
#include <dogear/recommend/Recommender.h>
#include <dogear/recommend/SeriesNavigator.h>

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

#include <optional>

class QThread;

namespace dogear::app {

class AppContext;

/// The app side of `recommend` (docs/handoff/recommend.md): series
/// navigation for the player and the book pages (ADR-021), the "For you",
/// "Up next" and "More like this" lists, and the automatic-download plan.
///
/// The recommendation context (history, taste profile, local candidates and
/// the catalogue books gathered so far) is built and ranked on a worker
/// thread; the GUI thread only renders the few rows on screen. Catalogue
/// candidates are fetched only once the listener has opened Discover or
/// agreed to online lookups (ADR-018): a fresh install makes no request.
class RecommendationService : public QObject
{
    Q_OBJECT

public:
    explicit RecommendationService(AppContext &context, QObject *parent = nullptr);
    ~RecommendationService() override;

    /// Where @p book sits in its series, with the end-of-book decision for
    /// @p state. nullopt for books outside a series.
    struct SeriesInfo {
        recommend::SeriesNavigation navigation;
        QHash<QString, BookId> localIds; ///< Candidate key → library book.
    };
    [[nodiscard]] std::optional<SeriesInfo> series(BookId book,
                                                   const recommend::EndOfBookState &state = {});
    /// The contract's series reference (`{available, bookId, title, …}`) for @p key.
    [[nodiscard]] QVariantMap seriesReference(const QString &key, const SeriesInfo &info);

    /// Union of the book roles, the catalogue roles and `reasonText`.
    [[nodiscard]] static QList<QByteArray> roleNames();
    [[nodiscard]] QList<QVariantMap> forYouRows() const { return m_forYou; }
    [[nodiscard]] QList<QVariantMap> upNextRows() const { return m_upNext; }
    [[nodiscard]] bool personalised() const { return m_personalised; }
    [[nodiscard]] bool isBusy() const { return m_worker != nullptr; }
    /// "More like this" for a library book (key "book:<id>") or a catalogue book.
    [[nodiscard]] QList<QVariantMap> similarTo(const QString &key);

    /// Rebuilds the lists soon (coalesced) on the worker thread.
    void refresh();
    /// "Not interested" (persisted); @p key as in the rows' `bookKey`/catalogue key.
    void dismiss(const QString &key);
    void resetDismissed();
    /// The listener opened the catalogue: catalogue candidates may be fetched.
    void allowCatalogue();
    [[nodiscard]] bool catalogueAllowed() const;
    /// The listener removed an automatic download: never fetch it again.
    void declineAutoDownload(const QString &key);
    /// Runs planAutoDownloads() for the current state and starts its plan.
    void planAutoDownloads();

Q_SIGNALS:
    void updated();

private:
    struct Snapshot;
    void startWorker();
    void onSnapshot(const std::shared_ptr<Snapshot> &snapshot);
    void rebuildUpNext();
    [[nodiscard]] QVariantMap rowFor(const QString &key, const recommend::Recommendation *rec);
    [[nodiscard]] QString reasonText(const recommend::Reason &reason) const;
    [[nodiscard]] QSet<QString> storedKeys(const QString &name) const;
    void storeKeys(const QString &name, const QSet<QString> &keys);

    AppContext &m_context;
    QTimer m_debounce;
    QThread *m_worker = nullptr;
    bool m_again = false;
    std::shared_ptr<Snapshot> m_last;
    QHash<QString, catalog::CatalogBook> m_catalogueBooks;
    bool m_catalogueFetched = false;
    int m_pendingQueries = 0;
    QList<QVariantMap> m_forYou;
    QList<QVariantMap> m_upNext;
    bool m_personalised = false;
    QDateTime m_lastPlanAt;
};

/// "English" → "en": LibriVox names languages in English; recommend needs BCP 47.
[[nodiscard]] QString bcp47FromLanguageName(const QString &name);
/// Primary language subtags of the device's UI languages ("en" when unknown).
[[nodiscard]] QStringList deviceLanguages();

} // namespace dogear::app
