// SPDX-License-Identifier: MIT
#include "BookRows.h"

#include <akroa/core/BookTimeline.h>
#include <akroa/storage/BookRepository.h>

#include <QCoreApplication>
#include <QMap>

#include <QDir>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

QString joined(const QStringList &names)
{
    return names.join(u", "_s);
}

} // namespace

QList<QByteArray> bookRoleNames()
{
    return {"bookId",     "offline",    "formatText", "locationHint", "title",
            "subtitle",   "authors",    "narrators",  "seriesName",   "seriesSequence",
            "coverUrl",   "durationMs", "positionMs", "progress",     "readingStatus",
            "available",  "sourceKind", "isDownload", "addedAt",      "lastPlayedAt",
            "remainingMs"};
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

QString formatText(const Book &book, const QList<Track> &tracks)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("BookRows", text); };
    QMap<QString, int> suffixes;
    for (const Track &t : tracks)
        ++suffixes[t.relativePath.section(u'.', -1).toUpper()];
    QString format = tr("Audio");
    int most = 0;
    for (auto it = suffixes.constBegin(); it != suffixes.constEnd(); ++it) {
        if (it.value() > most && it.key().size() <= 5) {
            most = it.value();
            format = it.key();
        }
    }
    const auto n = tracks.size();
    switch (book.sourceKind) {
    case BookSourceKind::Archive: {
        const QString name = book.rootUrl.adjusted(QUrl::RemoveFragment).fileName().toLower();
        const QString archive =
            name.endsWith(".tar.gz"_L1) ? u"TAR.GZ"_s : name.section(u'.', -1).toUpper();
        return n == 1 ? tr("%1 archive · 1 %2 file").arg(archive, format)
                      : tr("%1 archive · %2 %3 files").arg(archive).arg(n).arg(format);
    }
    case BookSourceKind::Stream:
        return n == 1 ? tr("Streamed · 1 part") : tr("Streamed · %1 parts").arg(n);
    default:
        return n == 1 ? tr("%1 · 1 file").arg(format) : tr("%1 · %2 files").arg(format).arg(n);
    }
}

QString locationHint(const Book &book)
{
    switch (book.sourceKind) {
    case BookSourceKind::Stream:
        return u"archive.org"_s; // where LibriVox's recordings are stored
    case BookSourceKind::Folder:
        return book.rootUrl.adjusted(QUrl::StripTrailingSlash).fileName();
    default:
        return book.rootUrl.adjusted(QUrl::RemoveFragment).fileName();
    }
}

QVariantMap bookRow(const Book &book, const std::optional<Progress> &progress, bool offline,
                    const RowContext &context)
{
    const bool available = book.availability == Availability::Present;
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
        {u"offline"_s, offline},
        {u"formatText"_s,
         context.books ? formatText(book, context.books->tracks(book.id).valueOr({})) : QString()},
        {u"locationHint"_s, locationHint(book)},
    };
}

QList<QVariantMap> bookRows(const QList<storage::LibraryEntry> &entries, const RowContext &context)
{
    QList<QVariantMap> rows;
    rows.reserve(entries.size());
    for (const storage::LibraryEntry &e : entries) {
        rows.append(bookRow(e.book, e.progress, e.offline, context));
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

} // namespace akroa::app
