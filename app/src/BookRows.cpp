// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookRows.h"

#include <dogear/core/BookTimeline.h>

#include <QDir>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

QString joined(const QStringList &names)
{
    return names.join(u", "_s);
}

} // namespace

QList<QByteArray> bookRoleNames()
{
    return {"bookId",     "title",          "subtitle",   "authors",    "narrators",
            "seriesName", "seriesSequence", "coverUrl",   "durationMs", "positionMs",
            "progress",   "readingStatus",  "available",  "sourceKind", "isDownload",
            "addedAt",    "lastPlayedAt",   "remainingMs"};
}

QList<QByteArray> chapterRoleNames()
{
    return {"index", "title", "startMs", "durationMs", "isCurrent", "isPlayed"};
}

QList<QByteArray> bookmarkRoleNames()
{
    return {"bookmarkId", "positionMs", "note", "createdAt", "chapterTitle", "isAutomatic"};
}

QVariant jsDate(const QDateTime &time)
{
    return time.isValid() ? QVariant(time) : QVariant();
}

QUrl coverUrl(const CoverRef &cover, const QString &coversDirectory)
{
    if (cover.isNull() || coversDirectory.isEmpty())
        return {};
    return QUrl::fromLocalFile(QDir(coversDirectory).filePath(cover.storeKey));
}

QVariantMap noSeriesReference()
{
    return {{u"available"_s, false}};
}

QVariantMap bookRow(const Book &book, const std::optional<Progress> &progress, bool available,
                    const RowContext &context)
{
    const auto duration = static_cast<double>(book.durationMs);
    // A sampled book (under 10 s heard) stays "not started" but keeps its
    // place, so the UI offers Resume next to it (LR-RES-8).
    const ReadingStatus status = progress ? progress->status : ReadingStatus::NotStarted;
    const bool finished = status == ReadingStatus::Finished;
    double position = progress ? static_cast<double>(progress->positionMs) : 0.0;
    if (duration > 0)
        position = std::min(position, duration);
    const double speed = progress && progress->speed > 0 ? progress->speed : context.defaultSpeed;
    double remaining = finished ? 0.0 : std::max(0.0, duration - position);
    if (context.timeLeftAtSpeed && speed > 0)
        remaining /= speed;
    const SeriesMembership series = book.series.value(0);

    return {
        {u"bookId"_s, static_cast<int>(book.id.value())},
        {u"title"_s, book.title},
        {u"subtitle"_s, book.subtitle},
        {u"authors"_s, joined(book.authorNames())},
        {u"narrators"_s, joined(book.narratorNames())},
        {u"seriesName"_s, series.name},
        {u"seriesSequence"_s, series.name.isEmpty() ? 0.0 : series.sequenceSortKey()},
        {u"coverUrl"_s, coverUrl(book.cover, context.coversDirectory)},
        {u"durationMs"_s, duration},
        {u"positionMs"_s, position},
        {u"progress"_s, finished ? 1.0 : (duration > 0 ? position / duration : 0.0)},
        {u"readingStatus"_s, static_cast<int>(status)},
        {u"available"_s, available},
        {u"sourceKind"_s, static_cast<int>(book.sourceKind)},
        {u"isDownload"_s, false},
        {u"addedAt"_s, jsDate(book.addedAt)},
        {u"lastPlayedAt"_s, jsDate(progress ? progress->lastPlayedAt : QDateTime())},
        {u"remainingMs"_s, remaining},
    };
}

QList<QVariantMap> bookRows(const QList<storage::LibraryEntry> &entries, const RowContext &context)
{
    QList<QVariantMap> rows;
    rows.reserve(entries.size());
    for (const storage::LibraryEntry &e : entries) {
        const bool available = e.book.availability == Availability::Present && !e.offline;
        rows.append(bookRow(e.book, e.progress, available, context));
    }
    return rows;
}

QVariantMap chapterRow(int index, const Chapter &chapter, qint64 positionMs, int currentIndex)
{
    return {
        {u"index"_s, index},
        {u"title"_s, chapter.title},
        {u"startMs"_s, static_cast<double>(chapter.startMs)},
        {u"durationMs"_s, static_cast<double>(chapter.durationMs())},
        {u"isCurrent"_s, index == currentIndex},
        {u"isPlayed"_s, chapter.endMs > chapter.startMs && chapter.endMs <= positionMs},
    };
}

QVariantMap bookmarkRow(const Bookmark &bookmark, const QList<Chapter> &chapters)
{
    const int chapter = BookTimeline::chapterIndexAt(chapters, bookmark.positionMs);
    return {
        {u"bookmarkId"_s, static_cast<int>(bookmark.id.value())},
        {u"positionMs"_s, static_cast<double>(bookmark.positionMs)},
        {u"note"_s, bookmark.note},
        {u"createdAt"_s, jsDate(bookmark.createdAt)},
        {u"chapterTitle"_s, chapter >= 0 ? chapters.at(chapter).title : QString()},
        {u"isAutomatic"_s, bookmark.kind != BookmarkKind::User},
    };
}

} // namespace dogear::app
