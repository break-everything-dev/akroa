// SPDX-License-Identifier: MIT
#include "RecommendationService.h"

#include "AppContext.h"
#include "BookRows.h"
#include "CatalogBackend.h"
#include "CatalogBooks.h"
#include "ConfigMapping.h"
#include "DownloadsBackend.h"
#include "Enums.h"
#include "Logging.h"
#include "SettingsStore.h"

#include <akroa/catalog/CatalogProvider.h>
#include <akroa/catalog/DownloadManager.h>
#include <akroa/catalog/LibriVoxProvider.h>
#include <akroa/platform/NetworkMonitor.h>
#include <akroa/recommend/AutoDownloadPlanner.h>
#include <akroa/recommend/CatalogQuery.h>
#include <akroa/recommend/ContentBasedRecommender.h>
#include <akroa/recommend/ListeningRecord.h>
#include <akroa/recommend/TasteProfileBuilder.h>
#include <akroa/storage/AppStateRepository.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/HistoryRepository.h>
#include <akroa/storage/ProgressRepository.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QStorageInfo>
#include <QThread>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr int RefreshDebounceMs = 2'000;
constexpr int MaxRows = 10;
constexpr int MaxCatalogueQueries = 3;
constexpr qint64 PlanIntervalMs = 30'000;
constexpr QLatin1StringView DismissedKey{"recommend.dismissed"};
const QString FromLibriVoxKey = QStringLiteral("series/suggestionsFromLibriVox");
const QString OnHomeKey = QStringLiteral("series/suggestionsOnHome");
constexpr QLatin1StringView AutoKeysKey{"downloads.autoKeys"};
constexpr QLatin1StringView DeclinedKey{"downloads.declined"};

recommend::Candidate catalogueCandidate(const catalog::CatalogBook &book)
{
    recommend::Candidate c;
    c.key = recommend::externalKey(book.provider, book.id);
    c.aliases = recommend::aliasKeys(book.externalIds);
    c.provider = book.provider;
    c.features.title = book.title;
    for (const catalog::CatalogAuthor &a : book.authors)
        c.features.authors.append(a.displayName());
    for (const catalog::CatalogSection &s : book.sections) {
        for (const catalog::CatalogReader &r : s.readers) {
            if (!c.features.narrators.contains(r.displayName))
                c.features.narrators.append(r.displayName);
        }
    }
    c.features.genres = book.genres;
    c.features.language = bcp47FromLanguageName(book.language);
    c.features.durationMs = std::max<qint64>(0, book.durationMs);
    return c;
}

std::optional<catalog::CatalogQuery> toCatalogQuery(const recommend::CatalogQuery &intent)
{
    catalog::CatalogQuery q;
    switch (intent.kind) {
    case recommend::CatalogQueryKind::Author:
        q.kind = catalog::CatalogQuery::Kind::Author; // LibriVox: exact last name
        q.text = intent.value.section(u' ', -1, -1, QString::SectionSkipEmpty);
        break;
    case recommend::CatalogQueryKind::Genre:
        q.kind = catalog::CatalogQuery::Kind::Genre;
        q.text = intent.value;
        break;
    default:
        return std::nullopt; // not offered by LibriVox
    }
    if (q.text.isEmpty())
        return std::nullopt;
    return q;
}

} // namespace

QStringList deviceLanguages()
{
    QStringList languages;
    for (const QString &tag : QLocale::system().uiLanguages()) {
        const QString primary = tag.section(u'-', 0, 0).section(u'_', 0, 0).toLower();
        if (primary.size() >= 2 && primary != "c"_L1 && !languages.contains(primary))
            languages.append(primary);
    }
    if (languages.isEmpty())
        languages.append(u"en"_s);
    return languages;
}

QString bcp47FromLanguageName(const QString &name)
{
    static const QHash<QString, QString> table = {
        {u"english"_s, u"en"_s},    {u"french"_s, u"fr"_s},    {u"german"_s, u"de"_s},
        {u"spanish"_s, u"es"_s},    {u"italian"_s, u"it"_s},   {u"dutch"_s, u"nl"_s},
        {u"portuguese"_s, u"pt"_s}, {u"russian"_s, u"ru"_s},   {u"polish"_s, u"pl"_s},
        {u"swedish"_s, u"sv"_s},    {u"danish"_s, u"da"_s},    {u"finnish"_s, u"fi"_s},
        {u"norwegian"_s, u"no"_s},  {u"greek"_s, u"el"_s},     {u"ancient greek"_s, u"grc"_s},
        {u"latin"_s, u"la"_s},      {u"hungarian"_s, u"hu"_s}, {u"czech"_s, u"cs"_s},
        {u"hebrew"_s, u"he"_s},     {u"arabic"_s, u"ar"_s},    {u"chinese"_s, u"zh"_s},
        {u"japanese"_s, u"ja"_s},   {u"esperanto"_s, u"eo"_s}, {u"tagalog"_s, u"tl"_s},
        {u"bulgarian"_s, u"bg"_s},  {u"ukrainian"_s, u"uk"_s}, {u"catalan"_s, u"ca"_s},
        {u"welsh"_s, u"cy"_s},      {u"irish"_s, u"ga"_s},     {u"turkish"_s, u"tr"_s},
    };
    return table.value(name.trimmed().toLower());
}

struct RecommendationService::Snapshot {
    recommend::RecommendationContext context;
    QList<recommend::Recommendation> forYou;
    QList<recommend::CatalogQuery> intents;
};

RecommendationService::RecommendationService(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(RefreshDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &RecommendationService::startWorker);
    connect(&context.settings(), &SettingsStore::changed, this,
            &RecommendationService::onSettingChanged);
}

RecommendationService::~RecommendationService()
{
    if (m_worker) {
        m_worker->wait();
        delete m_worker;
    }
}

QList<QByteArray> RecommendationService::roleNames()
{
    QList<QByteArray> roles = bookRoleNames();
    for (const QByteArray &role : catalogBookRoleNames()) {
        if (!roles.contains(role))
            roles.append(role);
    }
    return roles;
}

// ---- series ----------------------------------------------------------------------

std::optional<RecommendationService::SeriesInfo>
RecommendationService::series(BookId book, const recommend::EndOfBookState &state)
{
    const auto found = m_context.books().find(book);
    if (!found || found.value().series.isEmpty()
        || !found.value().series.first().seriesId.isValid())
        return std::nullopt;
    SeriesInfo info;
    QList<recommend::SeriesBook> known;
    recommend::SeriesBook current;
    for (const storage::LibraryEntry &e :
         m_context.books().booksInSeries(found.value().series.first().seriesId).valueOr({})) {
        const recommend::Candidate c = recommend::candidateFromBook(e.book);
        recommend::SeriesBook sb =
            recommend::seriesBook(c, e.progress ? e.progress->status : ReadingStatus::NotStarted);
        sb.downloaded = e.book.availability == Availability::Present;
        info.localIds.insert(c.key, e.book.id);
        known.append(sb);
        if (e.book.id == book)
            current = sb;
    }
    if (current.key.isEmpty()) { // binned or otherwise not listed: still navigable
        current = recommend::seriesBook(recommend::candidateFromBook(found.value()));
        info.localIds.insert(current.key, book);
        known.append(current);
    }
    const QList<recommend::SeriesNavigation> navigations =
        recommend::SeriesNavigator(seriesNavigatorConfigFrom(m_context.settings()))
            .navigate(current, known, state);
    if (navigations.isEmpty())
        return std::nullopt;
    info.navigation = navigations.first();
    return info;
}

QVariantMap RecommendationService::seriesReference(const QString &key, const SeriesInfo &info)
{
    const auto id = info.localIds.constFind(key);
    if (key.isEmpty() || id == info.localIds.constEnd())
        return noSeriesReference();
    const auto book = m_context.books().find(*id);
    if (!book)
        return noSeriesReference();
    return {{u"available"_s, true},
            {u"bookId"_s, static_cast<int>(id->value())},
            {u"providerId"_s, QString()},
            {u"bookKey"_s, QString()},
            {u"title"_s, book.value().title},
            {u"coverUrl"_s, coverUrl(book.value().cover, m_context.coversDirectory())},
            {u"sequence"_s, book.value().series.value(0).sequenceSortKey()},
            {u"isLocal"_s, true}};
}

// ---- recommendations ---------------------------------------------------------------

void RecommendationService::refresh()
{
    m_debounce.start();
}

void RecommendationService::startWorker()
{
    if (m_worker) {
        m_again = true;
        return;
    }
    m_again = false;
    QList<recommend::Candidate> catalogue;
    for (const catalog::CatalogBook &book : std::as_const(m_catalogueBooks))
        catalogue.append(catalogueCandidate(book));
    const QSet<QString> dismissed = storedKeys(DismissedKey);
    const QStringList languages = deviceLanguages();
    const QDateTime now = m_context.clock().nowUtc();
    storage::Database *database = &m_context.database();
    auto out = std::make_shared<std::shared_ptr<Snapshot>>();
    m_worker = QThread::create([database, catalogue, dismissed, languages, now, out]() {
        storage::BookRepository books(*database);
        storage::HistoryRepository history(*database);
        auto snapshot = std::make_shared<Snapshot>();
        recommend::RecommendationContext &ctx = snapshot->context;
        for (const storage::LibraryEntry &e : books.list({}).valueOr({})) {
            const bool started = e.progress
                && (e.progress->status != ReadingStatus::NotStarted
                    || e.progress->timesFinished > 0);
            if (started) {
                const qint64 listened =
                    recommend::totalListenedMs(history.listForBook(e.book.id).valueOr({}));
                ctx.history.append(
                    recommend::makeListeningRecord(e.book, *e.progress, listened, now));
            } else if (e.book.availability == Availability::Present && !e.offline) {
                recommend::Candidate c = recommend::candidateFromBook(e.book);
                c.downloaded = true;
                ctx.candidates.append(c);
            }
        }
        ctx.candidates.append(catalogue);
        ctx.dismissedKeys = dismissed;
        ctx.preferredLanguages = languages;
        ctx.limit = MaxRows;
        ctx.profile = recommend::buildTasteProfile(ctx.history, now);
        snapshot->forYou = recommend::ContentBasedRecommender().recommend(ctx);
        snapshot->intents = recommend::suggestCatalogQueries(ctx.profile, languages);
        *out = snapshot;
    });
    m_worker->setObjectName(u"akroa-recommend"_s);
    connect(m_worker, &QThread::finished, this, [this, out]() {
        m_worker->wait();
        delete m_worker;
        m_worker = nullptr;
        if (*out)
            onSnapshot(*out);
        if (m_again)
            startWorker();
    });
    m_worker->start(QThread::LowPriority);
}

void RecommendationService::onSnapshot(const std::shared_ptr<Snapshot> &snapshot)
{
    m_last = snapshot;
    m_forYou.clear();
    m_personalised = false;
    for (const recommend::Recommendation &rec : snapshot->forYou) {
        const QVariantMap row = rowFor(rec.candidateKey, &rec);
        if (row.isEmpty())
            continue;
        m_forYou.append(row);
        m_personalised = m_personalised || rec.personalised;
    }
    rebuildUpNext();
    // A book is suggested once: "up next in your series" says more about it.
    m_forYou.removeIf([this](const QVariantMap &row) {
        const int id = row.value(u"bookId"_s).toInt();
        return id > 0
            && std::any_of(m_upNext.cbegin(), m_upNext.cend(), [id](const QVariantMap &next) {
                   return next.value(u"bookId"_s).toInt() == id;
               });
    });
    Q_EMIT updated();
    if (catalogueAllowed() && !m_catalogueFetched)
        fetchCatalogue(*snapshot);
    else
        startPlannedDownloads();
}

void RecommendationService::fetchCatalogue(const Snapshot &snapshot)
{
    QList<catalog::CatalogQuery> queries;
    for (const recommend::CatalogQuery &intent : snapshot.intents) {
        if (const auto q = toCatalogQuery(intent); q && queries.size() < MaxCatalogueQueries)
            queries.append(*q);
    }
    if (queries.isEmpty())
        return; // nothing listened to yet: nothing to look for either
    m_catalogueFetched = true;
    catalog::CatalogProvider *provider = m_context.catalogBackend()->provider({});
    m_pendingQueries = static_cast<int>(queries.size());
    for (const catalog::CatalogQuery &q : std::as_const(queries)) {
        provider->search(q, this, [this](const Result<catalog::CatalogPage> &page) {
            --m_pendingQueries;
            if (!catalogueAllowed())
                return; // switched off meanwhile
            for (const catalog::CatalogBook &book : page.valueOr({}).books)
                m_catalogueBooks.insert(recommend::externalKey(book.provider, book.id), book);
            if (m_pendingQueries == 0 && !m_catalogueBooks.isEmpty())
                refresh();
        });
    }
}

void RecommendationService::onSettingChanged(const QString &key)
{
    if (key != FromLibriVoxKey && key != OnHomeKey && key != "privacy/offlineMode"_L1
        && key != "downloads/autoSuggestions"_L1)
        return;
    if (!catalogueAllowed()) {
        m_catalogueBooks.clear();
        m_catalogueFetched = false;
    }
    refresh();
}

void RecommendationService::rebuildUpNext()
{
    m_upNext.clear();
    const QSet<QString> dismissed = storedKeys(DismissedKey);
    QSet<BookId> seen;
    for (const storage::LibraryEntry &e : m_context.books().recentlyFinished(MaxRows).valueOr({})) {
        const auto info = series(e.book.id);
        if (!info)
            continue;
        const QString next = info->navigation.nextUnfinishedKey.isEmpty()
            ? info->navigation.nextKey
            : info->navigation.nextUnfinishedKey;
        const auto id = info->localIds.value(next);
        if (!id.isValid() || seen.contains(id) || dismissed.contains(next))
            continue;
        const auto progress = m_context.progress().load(id).valueOr(std::nullopt);
        if (progress && progress->status != ReadingStatus::NotStarted)
            continue;
        QVariantMap row = rowFor(next, nullptr);
        if (row.isEmpty())
            continue;
        row.insert(u"reasonText"_s, tr("Next in %1").arg(info->navigation.seriesName));
        m_upNext.append(row);
        seen.insert(id);
    }
}

QVariantMap RecommendationService::rowFor(const QString &key, const recommend::Recommendation *rec)
{
    QVariantMap row;
    const QString reason =
        rec && !rec->reasons.isEmpty() ? reasonText(rec->reasons.first()) : QString();
    if (key.startsWith("book:"_L1)) {
        const BookId id(key.mid(5).toLongLong());
        const auto book = m_context.books().find(id);
        if (!book)
            return {};
        const auto progress = m_context.progress().load(id).valueOr(std::nullopt);
        row = bookRow(book.value(), progress, false, m_context.rowContext());
        row.insert(u"providerId"_s, QString());
        row.insert(u"bookKey"_s, key);
        row.insert(u"language"_s, book.value().language);
        row.insert(u"year"_s, book.value().year);
        row.insert(u"summary"_s, book.value().description);
        row.insert(u"inLibrary"_s, true);
        row.insert(u"downloadState"_s, 0);
        row.insert(u"downloadProgress"_s, 0.0);
    } else {
        const auto book = m_catalogueBooks.constFind(key);
        if (book == m_catalogueBooks.constEnd())
            return {};
        row = catalogRow(m_context, *book);
        const double duration = row.value(u"durationMs"_s).toDouble();
        row.insert(u"subtitle"_s, QString());
        row.insert(u"narrators"_s, QString());
        row.insert(u"seriesName"_s, QString());
        row.insert(u"seriesSequence"_s, 0.0);
        row.insert(u"positionMs"_s, 0.0);
        row.insert(u"progress"_s, 0.0);
        row.insert(u"readingStatus"_s, 0);
        row.insert(u"available"_s, true);
        row.insert(u"sourceKind"_s, static_cast<int>(BookSourceKind::Stream));
        row.insert(u"isDownload"_s, false);
        row.insert(u"addedAt"_s, QVariant());
        row.insert(u"lastPlayedAt"_s, QVariant());
        row.insert(u"remainingMs"_s, duration);
    }
    row.insert(u"reasonText"_s, reason);
    return row;
}

QString RecommendationService::reasonText(const recommend::Reason &r) const
{
    using recommend::ReasonKind;
    switch (r.kind) {
    case ReasonKind::NextInSeries:
        return tr("Next in %1").arg(r.value);
    case ReasonKind::StartsSeries:
        return tr("Starts the series %1").arg(r.value);
    case ReasonKind::SameAuthor:
        return tr("More by %1").arg(r.value);
    case ReasonKind::SameNarrator:
        return tr("Read by %1").arg(r.value);
    case ReasonKind::SameSeries:
        return tr("From the series %1").arg(r.value);
    case ReasonKind::SimilarGenre:
    case ReasonKind::SimilarTopic:
        return tr("Because you like %1").arg(r.value);
    case ReasonKind::SameEra:
        return tr("Written in %1, like books you enjoyed").arg(r.value);
    case ReasonKind::SimilarLength:
        return tr("A %1 listen, as you like them").arg(r.value);
    case ReasonKind::SimilarTo:
        return tr("Because you listened to %1").arg(r.value);
    case ReasonKind::Popular:
        return tr("Popular");
    case ReasonKind::StarterPick:
        return tr("A good first listen");
    case ReasonKind::Downloaded:
        return tr("Already on this device");
    case ReasonKind::Model:
        break;
    }
    return r.value;
}

QList<QVariantMap> RecommendationService::similarTo(const QString &key)
{
    if (!m_last)
        return {};
    recommend::BookFeatures seed;
    if (key.startsWith("book:"_L1)) {
        const auto book = m_context.books().find(BookId(key.mid(5).toLongLong()));
        if (!book)
            return {};
        seed = recommend::candidateFromBook(book.value()).features;
    } else if (const auto book = m_catalogueBooks.constFind(key);
               book != m_catalogueBooks.constEnd()) {
        seed = catalogueCandidate(*book).features;
    } else {
        return {};
    }
    QList<QVariantMap> rows;
    for (const recommend::Recommendation &rec :
         recommend::ContentBasedRecommender().moreLikeThis(seed, key, m_last->context)) {
        if (const QVariantMap row = rowFor(rec.candidateKey, &rec); !row.isEmpty())
            rows.append(row);
    }
    return rows;
}

void RecommendationService::dismiss(const QString &key)
{
    QSet<QString> dismissed = storedKeys(DismissedKey);
    dismissed.insert(key);
    storeKeys(DismissedKey, dismissed);
    auto matches = [&key](const QVariantMap &row) {
        const QString rowKey = row.value(u"providerId"_s).toString().isEmpty()
            ? row.value(u"bookKey"_s).toString()
            : recommend::externalKey(row.value(u"providerId"_s).toString(),
                                     row.value(u"bookKey"_s).toString());
        return rowKey == key;
    };
    m_forYou.removeIf(matches);
    m_upNext.removeIf(matches);
    Q_EMIT updated();
    refresh();
}

void RecommendationService::resetDismissed()
{
    storeKeys(DismissedKey, {});
    refresh();
}

bool RecommendationService::catalogueAllowed() const
{
    const SettingsStore &s = m_context.settings();
    return s.value(FromLibriVoxKey).toBool() && s.value(OnHomeKey).toBool()
        && !s.value(u"privacy/offlineMode"_s).toBool();
}

QSet<QString> RecommendationService::storedKeys(const QString &name) const
{
    QSet<QString> keys;
    const auto stored = m_context.appState().value(name);
    if (!stored || !stored.value())
        return keys;
    for (const QJsonValue &v : QJsonDocument::fromJson(stored.value()->toString().toUtf8()).array())
        keys.insert(v.toString());
    return keys;
}

void RecommendationService::storeKeys(const QString &name, const QSet<QString> &keys)
{
    QJsonArray array;
    for (const QString &key : keys)
        array.append(key);
    (void)m_context.appState().set(
        name, QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
}

// ---- automatic downloads --------------------------------------------------------------

void RecommendationService::declineAutoDownload(const QString &key)
{
    QSet<QString> automatic = storedKeys(AutoKeysKey);
    m_startingDownloads.remove(key);
    if (!automatic.remove(key))
        return; // the listener's own download: nothing to remember
    storeKeys(AutoKeysKey, automatic);
    QSet<QString> declined = storedKeys(DeclinedKey);
    declined.insert(key);
    storeKeys(DeclinedKey, declined);
}

void RecommendationService::planAutoDownloads()
{
    const QDateTime now = m_context.clock().nowUtc();
    if (m_lastPlanAt.isValid() && m_lastPlanAt.msecsTo(now) < PlanIntervalMs)
        return;
    startPlannedDownloads();
}

void RecommendationService::startPlannedDownloads()
{
    const recommend::AutoDownloadSettings settings = autoDownloadSettingsFrom(m_context.settings());
    if (!settings.recommended || !catalogueAllowed())
        return; // off by default (ADR-018)
    m_lastPlanAt = m_context.clock().nowUtc();

    // Series books are not planned: LibriVox does not say which series a book
    // belongs to, so the next one is only ever known when it is already here.
    recommend::AutoDownloadState state;
    const QSet<QString> automatic = storedKeys(AutoKeysKey);
    for (const catalog::DownloadInfo &d : m_context.downloadManager().downloads()) {
        const QString key = recommend::externalKey(d.request.provider, d.request.bookId);
        if (!automatic.contains(key) || d.state == catalog::DownloadState::Cancelled)
            continue;
        m_startingDownloads.remove(key);
        state.automaticBytesUsed += std::max(d.receivedBytes, d.totalBytes);
        const auto record = catalogBookRecord(m_context, d.request.provider, d.request.bookId);
        const auto progress = record ? m_context.progress().load(*record).valueOr(std::nullopt)
                                     : std::optional<Progress>();
        if (!progress || progress->status == ReadingStatus::NotStarted)
            ++state.pendingRecommended;
    }
    state.pendingRecommended += static_cast<int>(m_startingDownloads.size());
    for (const QVariantMap &row : std::as_const(m_forYou)) {
        const QString provider = row.value(u"providerId"_s).toString();
        const QString bookId = row.value(u"bookKey"_s).toString();
        if (provider.isEmpty())
            continue;
        recommend::DownloadOption option;
        option.key = recommend::externalKey(provider, bookId);
        // The archive is made on request, so its size is an estimate.
        const auto seconds = row.value(u"durationMs"_s).toLongLong() / 1000;
        if (seconds > 0)
            option.sizeBytes = seconds * catalog::LibriVoxProvider::ZipBytesPerSecondOfAudio;
        option.queued = m_startingDownloads.contains(option.key)
            || m_context.downloadsBackend()->stateFor(provider, bookId).first
                != qmlenums::DownloadState::None;
        state.recommended.append(option);
    }
    if (m_context.settings().value(u"privacy/offlineMode"_s).toBool())
        state.network = recommend::NetworkKind::Offline;
    else
        state.network = m_context.network().isMetered() ? recommend::NetworkKind::Metered
                                                        : recommend::NetworkKind::Unmetered;
    state.freeSpaceBytes = QStorageInfo(m_context.downloadsDirectory()).bytesAvailable();
    state.declinedKeys = storedKeys(DeclinedKey);

    const recommend::AutoDownloadPlan plan = recommend::planAutoDownloads(settings, state);
    if (plan.toStart.isEmpty())
        return;
    storeKeys(AutoKeysKey, automatic + QSet<QString>(plan.toStart.cbegin(), plan.toStart.cend()));
    for (const QString &key : plan.toStart) {
        m_startingDownloads.insert(key);
        m_context.downloadsBackend()->download(m_catalogueBooks.value(key), false, true);
    }
}

} // namespace akroa::app
