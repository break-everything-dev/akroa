// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Session.h"

#include <dogear/core/Ids.h>
#include <dogear/storage/BookRecord.h>
#include <dogear/storage/Database.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QTest>
#include <QTimeZone>

#include <memory>

/// Fails the test with the error's message when @p expression yields an
/// error. Evaluates the expression once (Qt 6.4's QVERIFY2 evaluates its
/// message even on success).
#define VERIFY_OK(expression)                                                                      \
    do {                                                                                           \
        const auto &verifiedResult = (expression);                                                 \
        const QString verifiedMessage = ::dogear::storage::test::describe(verifiedResult);         \
        QVERIFY2(verifiedResult.ok(), qPrintable(verifiedMessage));                                \
    } while (false)

namespace dogear::storage::test {

using namespace Qt::StringLiterals;

template <typename T>
QString describe(const Result<T> &result)
{
    return result.ok() ? u"ok"_s : result.error().message;
}

inline std::unique_ptr<Database>
temporaryDatabase(SynchronousMode synchronous = SynchronousMode::Normal)
{
    Result<std::unique_ptr<Database>> opened = Database::openTemporary(synchronous);
    if (!opened)
        qFatal("no temporary database: %s", qPrintable(opened.error().message));
    return std::move(opened).value();
}

inline QDateTime utc(int year, int month, int day, int hour = 0, int minute = 0, int second = 0)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute, second), QTimeZone::utc());
}

/// Runs one statement directly on the calling thread's connection.
inline Result<void> rawExec(const Database &database, const QString &sql,
                            const QVariantList &bindings = {})
{
    return detail::withSession(database, [&](detail::Session &session) -> Result<void> {
        const auto done =
            session.execute(sql, bindings, "test statement"_L1, detail::StatementCache::Transient);
        return done ? ok() : Result<void>(done.error());
    });
}

/// First column of the first row, read directly on the calling thread's connection.
inline QVariant rawScalar(const Database &database, const QString &sql,
                          const QVariantList &bindings = {})
{
    const Result<QVariant> value = detail::withSession(database, [&](detail::Session &session) {
        return session.scalar(sql, bindings, "test query"_L1, detail::StatementCache::Transient);
    });
    if (!value)
        qFatal("test query failed: %s", qPrintable(value.error().message));
    return value.value();
}

/// A book row with nothing but a title and a location, for tests of the
/// tables that hang off a book.
inline BookId insertBareBook(const Database &database, const QString &title = u"A book"_s)
{
    const Result<void> inserted =
        rawExec(database, u"INSERT INTO books (title, root_url) VALUES (?, ?)"_s,
                {title, QString(u"file:///books/"_s + title)});
    if (!inserted)
        qFatal("no test book: %s", qPrintable(inserted.error().message));
    return BookId(rawScalar(database, u"SELECT MAX(id) FROM books"_s).toLongLong());
}

inline void insertBareTrack(const Database &database, BookId bookId, int position,
                            const QString &fingerprint)
{
    const Result<void> inserted =
        rawExec(database, u"INSERT INTO tracks (book_id, position, fingerprint) VALUES (?, ?, ?)"_s,
                {bookId.value(), position, fingerprint});
    if (!inserted)
        qFatal("no test track: %s", qPrintable(inserted.error().message));
}

/// A minimal folder book with one 10-minute track per fingerprint.
inline BookRecord makeRecord(const QString &title, const QStringList &trackFingerprints = {},
                             const QString &author = {})
{
    constexpr qint64 TrackMs = 600'000;
    BookRecord record;
    record.book.title = title;
    record.book.rootUrl = QUrl::fromLocalFile(u"/books/"_s + title + u'/');
    record.book.fingerprint = u"fp-"_s + title;
    record.book.addedAt = utc(2026, 1, 1);
    if (!author.isEmpty())
        record.book.contributors = {{PersonId(), author, ContributorRole::Author}};
    for (qsizetype i = 0; i < trackFingerprints.size(); ++i) {
        Track track;
        track.index = int(i);
        track.relativePath = u"%1.mp3"_s.arg(i + 1, 2, 10, QLatin1Char('0'));
        track.url = QUrl::fromLocalFile(u"/books/"_s + title + u'/' + track.relativePath);
        track.durationMs = TrackMs;
        track.fingerprint = trackFingerprints.at(i);
        record.tracks.append(track);
        record.book.durationMs += TrackMs;
    }
    return record;
}

inline QStringList titlesOf(const QList<LibraryEntry> &entries)
{
    QStringList titles;
    for (const LibraryEntry &entry : entries)
        titles.append(entry.book.title);
    return titles;
}

inline QStringList titlesOf(const QList<Book> &books)
{
    QStringList titles;
    for (const Book &book : books)
        titles.append(book.title);
    return titles;
}

inline QByteArray fileDigest(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

} // namespace dogear::storage::test
