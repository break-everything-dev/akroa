// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>

#include <QList>
#include <QString>
#include <QStringList>

#include <array>
#include <optional>

namespace dogear::recommend {

/// The dimensions taste is learned on and candidates are matched on.
enum class FeatureDimension {
    Author,
    Narrator,
    Series,
    Genre,
    Topic,
    Language,
    Era,    ///< Half-century of first publication, plus explicit era tags.
    Length, ///< Duration bucket: short, medium, long, epic.
};

inline constexpr int FeatureDimensionCount = 8;

inline constexpr std::array<FeatureDimension, FeatureDimensionCount> AllFeatureDimensions = {
    FeatureDimension::Author, FeatureDimension::Narrator, FeatureDimension::Series,
    FeatureDimension::Genre,  FeatureDimension::Topic,    FeatureDimension::Language,
    FeatureDimension::Era,    FeatureDimension::Length,
};

/// Stable lower-case name used in JSON ("author", "narrator", ...).
[[nodiscard]] QLatin1StringView dimensionName(FeatureDimension dimension);
[[nodiscard]] std::optional<FeatureDimension> dimensionFromName(QStringView name);

/// Upper bounds of the duration buckets, in milliseconds of audio.
inline constexpr qint64 ShortBookMaxMs = 3LL * 60 * 60 * 1000;
inline constexpr qint64 MediumBookMaxMs = 10LL * 60 * 60 * 1000;
inline constexpr qint64 LongBookMaxMs = 20LL * 60 * 60 * 1000;

/// What the recommender needs to know about a book, whether it is in the
/// library or only known from a catalogue. Everything is optional: missing
/// metadata means "no evidence", never an error.
struct BookFeatures {
    QString title;
    QStringList authors;
    QStringList narrators;
    QList<SeriesMembership> series;
    QStringList genres;
    QStringList topics;    ///< Topics and age groups.
    QStringList eras;      ///< Explicit era tags such as "Victorian".
    QString language;      ///< BCP 47 tag ("en", "pt-BR") or empty when unknown.
    qint64 durationMs = 0; ///< 0 when unknown.
    int year = 0;          ///< First publication year, 0 when unknown.

    friend bool operator==(const BookFeatures &, const BookFeatures &) = default;
};

/// Features of a library book. Genre tags become genres; topic and age-group
/// tags become topics; era tags become eras. Custom (user) tags are ignored
/// because they describe the listener's shelves, not the book.
[[nodiscard]] BookFeatures extractFeatures(const Book &book);

/// One value of one dimension, in matching form and in display form.
struct FeatureValue {
    QString key;   ///< Normalised: see normalizedKey().
    QString label; ///< As written in the metadata; shown in explanations.

    friend bool operator==(const FeatureValue &, const FeatureValue &) = default;
};

/// BookFeatures in comparison-ready form: per dimension a list of values
/// sorted by key without duplicates.
struct FeatureSet {
    std::array<QList<FeatureValue>, FeatureDimensionCount> values;
    /// Identity of the work across editions and recordings (title + first
    /// author); empty when the title is unknown.
    QString work;

    [[nodiscard]] const QList<FeatureValue> &of(FeatureDimension dimension) const
    {
        return values[static_cast<std::size_t>(dimension)];
    }

    friend bool operator==(const FeatureSet &, const FeatureSet &) = default;
};

[[nodiscard]] FeatureSet featureSet(const BookFeatures &features);

/// Folds a name for matching: case, accents, punctuation and spacing are
/// ignored, so "L. M. Montgomery", "L.M. Montgomery" and "l m montgomery" are
/// the same key, as are "Brontë" and "Bronte".
[[nodiscard]] QString normalizedKey(const QString &text);

/// Primary language subtag in lower case: "en-GB" and "en_US" are both "en".
[[nodiscard]] QString languageKey(const QString &bcp47);

/// Key of a series: its normalised name, or "#<id>" when it has no name.
/// Empty when the membership identifies no series.
[[nodiscard]] QString seriesKey(const SeriesMembership &membership);

/// "1850-1899" style label for the half-century of @p year; "pre-1500" for
/// earlier years; empty when the year is unknown (<= 0).
[[nodiscard]] QString eraLabel(int year);

/// "short", "medium", "long" or "epic"; empty when the duration is unknown.
[[nodiscard]] QString lengthBucket(qint64 durationMs);

/// Identity of a work regardless of recording: the title without qualifiers
/// such as "(version 2)" and without articles, plus the given author.
/// Empty when the title is empty.
[[nodiscard]] QString workKey(const QString &title, const QString &author);

} // namespace dogear::recommend
