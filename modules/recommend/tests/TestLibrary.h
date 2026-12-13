// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A small, readable public-domain library shared by the recommend tests.

#include <dogear/recommend/Candidate.h>
#include <dogear/recommend/ListeningRecord.h>

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTimeZone>

namespace dogear::recommend::testlib {

inline constexpr qint64 HourMs = 60LL * 60 * 1000;

/// The fixed "now" of every test.
inline QDateTime now()
{
    return QDateTime(QDate(2026, 6, 1), QTime(12, 0), QTimeZone::utc());
}

inline QDateTime daysAgo(int days)
{
    return now().addDays(-days);
}

inline Candidate book(const QString &key, const QString &title, const QString &author,
                      const QStringList &genres, int year, double hours,
                      const QString &language = QStringLiteral("en"))
{
    Candidate candidate;
    candidate.key = key;
    candidate.features.title = title;
    if (!author.isEmpty())
        candidate.features.authors = {author};
    candidate.features.genres = genres;
    candidate.features.year = year;
    candidate.features.durationMs = static_cast<qint64>(hours * static_cast<double>(HourMs));
    candidate.features.language = language;
    return candidate;
}

inline Candidate inSeries(Candidate candidate, const QString &series, const QString &sequence)
{
    candidate.features.series.append(SeriesMembership{SeriesId(), series, sequence});
    return candidate;
}

inline Candidate readBy(Candidate candidate, const QString &narrator)
{
    candidate.features.narrators = {narrator};
    return candidate;
}

inline Candidate about(Candidate candidate, const QStringList &topics)
{
    candidate.features.topics = topics;
    return candidate;
}

inline ListeningRecord recordOf(const Candidate &candidate)
{
    ListeningRecord record;
    record.key = candidate.key;
    record.aliases = candidate.aliases;
    record.features = candidate.features;
    return record;
}

inline ListeningRecord finished(const Candidate &candidate, int daysSince, int times = 1)
{
    ListeningRecord record = recordOf(candidate);
    record.status = ReadingStatus::Finished;
    record.fractionCompleted = 1.0;
    record.furthestPositionMs = candidate.features.durationMs;
    record.totalListenedMs = candidate.features.durationMs;
    record.timesFinished = times;
    record.lastPlayedAt = daysAgo(daysSince);
    record.finishedAt = daysAgo(daysSince);
    return record;
}

inline ListeningRecord inProgress(const Candidate &candidate, double fraction, int daysSince)
{
    ListeningRecord record = recordOf(candidate);
    record.status = ReadingStatus::InProgress;
    record.fractionCompleted = fraction;
    record.furthestPositionMs =
        static_cast<qint64>(fraction * static_cast<double>(candidate.features.durationMs));
    record.totalListenedMs = record.furthestPositionMs;
    record.lastPlayedAt = daysAgo(daysSince);
    return record;
}

inline ListeningRecord abandoned(const Candidate &candidate, int daysSince)
{
    ListeningRecord record = inProgress(candidate, 0.05, daysSince);
    record.abandonedEarly = true;
    return record;
}

inline const QStringList Romance = {QStringLiteral("Romance"), QStringLiteral("Classics")};
inline const QStringList Social = {QStringLiteral("Social Novel"), QStringLiteral("Classics")};
inline const QStringList Mystery = {QStringLiteral("Mystery"), QStringLiteral("Detective Fiction")};
inline const QStringList Children = {QStringLiteral("Children's Fiction")};
inline const QStringList Fantasy = {QStringLiteral("Children's Fiction"),
                                    QStringLiteral("Fantasy")};

inline QList<Candidate> austen()
{
    const QString author = QStringLiteral("Jane Austen");
    return {
        book(QStringLiteral("austen-sense"), QStringLiteral("Sense and Sensibility"), author,
             Romance, 1811, 12.5),
        book(QStringLiteral("austen-pride"), QStringLiteral("Pride and Prejudice"), author,
             Romance, 1813, 11.5),
        book(QStringLiteral("austen-mansfield"), QStringLiteral("Mansfield Park"), author, Romance,
             1814, 15.0),
        book(QStringLiteral("austen-emma"), QStringLiteral("Emma"), author, Romance, 1815, 14.5),
        book(QStringLiteral("austen-northanger"), QStringLiteral("Northanger Abbey"), author,
             Romance, 1817, 7.5),
        book(QStringLiteral("austen-persuasion"), QStringLiteral("Persuasion"), author, Romance,
             1817, 8.0),
    };
}

inline QList<Candidate> dickens()
{
    const QString author = QStringLiteral("Charles Dickens");
    return {
        book(QStringLiteral("dickens-twist"), QStringLiteral("Oliver Twist"), author, Social, 1838,
             16.0),
        book(QStringLiteral("dickens-carol"), QStringLiteral("A Christmas Carol"), author, Social,
             1843, 2.9),
        book(QStringLiteral("dickens-copperfield"), QStringLiteral("David Copperfield"), author,
             Social, 1850, 34.0),
        book(QStringLiteral("dickens-bleak"), QStringLiteral("Bleak House"), author, Social, 1853,
             35.0),
        book(QStringLiteral("dickens-cities"), QStringLiteral("A Tale of Two Cities"), author,
             Social, 1859, 14.0),
        book(QStringLiteral("dickens-expectations"), QStringLiteral("Great Expectations"), author,
             Social, 1861, 18.5),
    };
}

/// One series entry per row: key suffix, title, year, hours.
struct SeriesRow {
    QString sequence;
    QString title;
    int year;
    double hours;
};

inline QList<Candidate> seriesBooks(const QString &keyPrefix, const QString &series,
                                    const QString &author, const QStringList &genres,
                                    const QList<SeriesRow> &rows)
{
    QList<Candidate> books;
    for (const SeriesRow &row : rows) {
        books.append(inSeries(book(keyPrefix + QLatin1Char('-') + row.sequence, row.title, author,
                                   genres, row.year, row.hours),
                              series, row.sequence));
    }
    return books;
}

inline QList<Candidate> holmes()
{
    return seriesBooks(QStringLiteral("holmes"), QStringLiteral("Sherlock Holmes"),
                       QStringLiteral("Arthur Conan Doyle"), Mystery,
                       {
                           {QStringLiteral("1"), QStringLiteral("A Study in Scarlet"), 1887, 4.5},
                           {QStringLiteral("2"), QStringLiteral("The Sign of the Four"), 1890, 4.3},
                           {QStringLiteral("3"),
                            QStringLiteral("The Adventures of Sherlock Holmes"), 1892, 11.0},
                           {QStringLiteral("4"), QStringLiteral("The Memoirs of Sherlock Holmes"),
                            1894, 8.5},
                           {QStringLiteral("5"), QStringLiteral("The Hound of the Baskervilles"),
                            1902, 6.5},
                           {QStringLiteral("6"), QStringLiteral("The Return of Sherlock Holmes"),
                            1905, 11.5},
                       });
}

inline QList<Candidate> anne()
{
    return seriesBooks(QStringLiteral("anne"), QStringLiteral("Anne of Green Gables"),
                       QStringLiteral("L. M. Montgomery"), Children,
                       {
                           {QStringLiteral("1"), QStringLiteral("Anne of Green Gables"), 1908, 9.5},
                           {QStringLiteral("2"), QStringLiteral("Anne of Avonlea"), 1909, 8.5},
                           {QStringLiteral("3"), QStringLiteral("Anne of the Island"), 1915, 7.5},
                           {QStringLiteral("4"), QStringLiteral("Anne of Windy Poplars"), 1936,
                            9.0},
                           {QStringLiteral("5"), QStringLiteral("Anne's House of Dreams"), 1917,
                            8.0},
                           {QStringLiteral("6"), QStringLiteral("Anne of Ingleside"), 1939, 9.5},
                           {QStringLiteral("7"), QStringLiteral("Rainbow Valley"), 1919, 7.5},
                       });
}

inline QList<Candidate> oz()
{
    return seriesBooks(QStringLiteral("oz"), QStringLiteral("Oz"), QStringLiteral("L. Frank Baum"),
                       Fantasy,
                       {
                           {QStringLiteral("1"), QStringLiteral("The Wonderful Wizard of Oz"), 1900,
                            3.9},
                           {QStringLiteral("2"), QStringLiteral("The Marvelous Land of Oz"), 1904,
                            4.5},
                           {QStringLiteral("3"), QStringLiteral("Ozma of Oz"), 1907, 4.0},
                           {QStringLiteral("4"), QStringLiteral("Dorothy and the Wizard in Oz"),
                            1908, 4.2},
                           {QStringLiteral("5"), QStringLiteral("The Road to Oz"), 1909, 4.1},
                       });
}

/// Everything above in one catalogue.
inline QList<Candidate> wholeLibrary()
{
    return austen() + dickens() + holmes() + anne() + oz();
}

inline Candidate byKey(const QList<Candidate> &books, const QString &key)
{
    for (const Candidate &candidate : books) {
        if (candidate.key == key)
            return candidate;
    }
    return {};
}

} // namespace dogear::recommend::testlib
