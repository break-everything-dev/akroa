// SPDX-License-Identifier: MIT
#include "BookDetails.h"

#include "AppContext.h"
#include "Enums.h"
#include "PlayerBackend.h"
#include "RecommendationService.h"

#include <akroa/core/BookTimeline.h>
#include <akroa/core/Metadata.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>
#include <akroa/storage/ProvenanceRepository.h>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

QString sourceText(MetadataSource source)
{
    switch (source) {
    case MetadataSource::User:
        return BookDetails::tr("edited by you");
    case MetadataSource::Sidecar:
        return BookDetails::tr("from a file next to the book");
    case MetadataSource::Catalog:
        return BookDetails::tr("from the catalogue");
    case MetadataSource::EmbeddedTags:
        return BookDetails::tr("from file tags");
    case MetadataSource::OnlineLookup:
        return BookDetails::tr("looked up online");
    case MetadataSource::Path:
        return BookDetails::tr("from folder names");
    case MetadataSource::Inferred:
        break;
    }
    return BookDetails::tr("guessed");
}

QString tagKindName(TagKind kind)
{
    switch (kind) {
    case TagKind::Genre:
        return u"genre"_s;
    case TagKind::Topic:
        return u"topic"_s;
    case TagKind::AgeGroup:
        return u"ageGroup"_s;
    case TagKind::Era:
        return u"era"_s;
    case TagKind::Custom:
        break;
    }
    return u"custom"_s;
}

QStringList tagNames(const Book &book, TagKind kind)
{
    QStringList names;
    for (const Tag &t : book.tags) {
        if (t.kind == kind)
            names.append(t.name);
    }
    return names;
}

QList<QVariantMap> people(const Book &book, ContributorRole role)
{
    QList<QVariantMap> rows;
    for (const Contributor &c : book.contributors) {
        if (c.role == role)
            rows.append(
                {{u"personId"_s, static_cast<int>(c.personId.value())}, {u"name"_s, c.name}});
    }
    return rows;
}

} // namespace

BookDetails::BookDetails(QObject *parent)
    : QObject(parent)
    , m_context(AppContext::current())
    , m_tags(new RoleListModel({"tagId", "kind", "name"}, this))
    , m_authorsModel(new RoleListModel({"personId", "name"}, this))
    , m_narratorsModel(new RoleListModel({"personId", "name"}, this))
    , m_chapters(new RoleListModel(chapterRoleNames(), this))
    , m_bookmarks(new RoleListModel(bookmarkRoleNames(), this))
    , m_links(new RoleListModel({"kind", "url", "label"}, this))
{
    m_nextInSeries = noSeriesReference();
    m_previousInSeries = noSeriesReference();
    if (!m_context)
        return;
    connect(m_context, &AppContext::libraryChanged, this, &BookDetails::schedule);
    connect(m_context->playerBackend(), &PlayerBackend::chapterChanged, this, [this]() {
        if (m_context->playerBackend()->bookId() == m_bookId)
            schedule();
    });
}

void BookDetails::setBookId(int bookId)
{
    if (bookId == m_bookId)
        return;
    m_bookId = bookId;
    Q_EMIT bookIdChanged();
    schedule();
}

void BookDetails::schedule()
{
    if (m_scheduled)
        return;
    m_scheduled = true;
    QMetaObject::invokeMethod(this, &BookDetails::refresh, Qt::QueuedConnection);
}

void BookDetails::clearModels()
{
    for (RoleListModel *model :
         {m_tags, m_authorsModel, m_narratorsModel, m_chapters, m_bookmarks, m_links})
        model->clear();
}

void BookDetails::refresh()
{
    m_scheduled = false;
    if (!m_context || m_bookId <= 0) {
        clearModels();
        m_status = qmlenums::LoadStatus::Idle;
        Q_EMIT detailsChanged();
        return;
    }
    const BookId id(m_bookId);
    auto record = m_context->books().load(id);
    if (!record) {
        clearModels();
        m_status = qmlenums::LoadStatus::Error;
        Q_EMIT detailsChanged();
        return;
    }
    const storage::BookRecord &r = record.value();
    const Book &b = r.book;
    const std::optional<Progress> progress = m_context->progress().load(id).valueOr(std::nullopt);
    const RowContext rc = m_context->rowContext();
    const bool offline = b.libraryRootId.isValid()
        && !m_context->roots().status(b.libraryRootId).valueOr({}).reachable;
    const QVariantMap row = bookRow(b, progress, offline, rc);
    m_offline = offline;
    m_formatText = formatText(b, r.tracks);
    m_locationHint = locationHint(b);

    m_title = b.title;
    m_subtitle = b.subtitle;
    m_authors = row.value(u"authors"_s).toString();
    m_narrators = row.value(u"narrators"_s).toString();
    m_seriesName = row.value(u"seriesName"_s).toString();
    m_seriesSequence = row.value(u"seriesSequence"_s).toDouble();
    m_coverUrl = row.value(u"coverUrl"_s).toUrl();
    m_durationMs = row.value(u"durationMs"_s).toDouble();
    m_positionMs = row.value(u"positionMs"_s).toDouble();
    m_progress = row.value(u"progress"_s).toDouble();
    m_readingStatus = row.value(u"readingStatus"_s).toInt();
    m_available = row.value(u"available"_s).toBool();
    m_canShowInFileManager = b.rootUrl.isLocalFile() && m_available && !m_offline;
    m_sourceKind = row.value(u"sourceKind"_s).toInt();
    m_isDownload = false;
    m_addedAt = row.value(u"addedAt"_s);
    m_lastPlayedAt = row.value(u"lastPlayedAt"_s);
    m_remainingMs = row.value(u"remainingMs"_s).toDouble();
    m_description = b.description;
    m_language = b.language;
    m_publisher = b.publisher;
    m_year = b.year;
    qint64 size = 0;
    for (const Track &t : r.tracks)
        size += std::max<qint64>(0, t.sizeBytes);
    m_sizeBytes = double(size);
    m_locationText = b.rootUrl.toDisplayString(QUrl::PreferLocalFile);
    if (b.sourceKind == BookSourceKind::Stream) {
        // Not on this device: say where the audio comes from.
        QString host;
        for (const Track &t : r.tracks) {
            if (host.isEmpty())
                host = t.url.host();
        }
        m_locationText = tr("Streamed from the Internet Archive (%1)").arg(host);
    }
    m_genres = tagNames(b, TagKind::Genre);
    m_topics = tagNames(b, TagKind::Topic);
    m_ageGroup = tagNames(b, TagKind::AgeGroup).value(0);
    m_seriesId = static_cast<int>(b.series.value(0).seriesId.value());
    m_timesFinished = progress ? progress->timesFinished : 0;
    m_startedAt = jsDate(progress ? progress->startedAt : QDateTime());
    m_finishedAt = jsDate(progress ? progress->finishedAt : QDateTime());
    m_hasCustomCover = b.cover.source == CoverSource::User;

    QList<QVariantMap> tags;
    for (const Tag &t : b.tags)
        tags.append({{u"tagId"_s, static_cast<int>(t.id.value())},
                     {u"kind"_s, tagKindName(t.kind)},
                     {u"name"_s, t.name}});
    m_tags->setRows(tags);
    m_authorsModel->setRows(people(b, ContributorRole::Author));
    m_narratorsModel->setRows(people(b, ContributorRole::Narrator));

    QList<QVariantMap> links;
    for (const Link &l : b.links)
        links.append({{u"kind"_s, static_cast<int>(l.kind)},
                      {u"url"_s, l.url.toString()},
                      {u"label"_s, l.label}});
    m_links->setRows(links);

    const QList<Chapter> chapters =
        r.chapters.isEmpty() ? BookTimeline::chaptersFromTracks(r.tracks) : r.chapters;
    const playback::PlayerController &player = m_context->player();
    const bool loaded = player.hasBook() && player.book().id == id;
    const qint64 position = loaded ? player.positionMs() : static_cast<qint64>(m_positionMs);
    int current = loaded ? player.chapterIndex() : -1;
    if (!loaded && m_readingStatus == qmlenums::ReadingStatus::InProgress)
        current = BookTimeline::chapterIndexAt(chapters, position);
    QList<QVariantMap> chapterRows;
    for (int i = 0; i < chapters.size(); ++i)
        chapterRows.append(chapterRow(i, chapters.at(i), position, current));
    m_chapters->setRows(chapterRows);

    QList<QVariantMap> marks;
    for (const Bookmark &bm : m_context->bookmarks().listForBook(id).valueOr({}))
        marks.append(bookmarkRow(bm, chapters));
    m_bookmarks->setRows(marks);

    QVariantMap sources;
    for (const FieldProvenance &p : m_context->provenance().list(id).valueOr({}))
        sources.insert(p.field, sourceText(p.source));
    if (m_hasCustomCover)
        sources.insert(QString(field::Cover), tr("chosen by you"));
    else if (m_coverUrl.isEmpty())
        sources.insert(QString(field::Cover), tr("generated"));
    m_fieldSources = sources;

    m_nextInSeries = noSeriesReference();
    m_previousInSeries = noSeriesReference();
    RecommendationService &service = m_context->recommendations();
    if (const auto info = service.series(id)) {
        m_nextInSeries = service.seriesReference(info->navigation.nextKey, *info);
        m_previousInSeries = service.seriesReference(info->navigation.previousKey, *info);
    }
    m_status = qmlenums::LoadStatus::Ready;
    Q_EMIT detailsChanged();
}

} // namespace akroa::app
