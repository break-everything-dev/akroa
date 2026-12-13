// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/Features.h>

#include <dogear/core/Text.h>

#include <QRegularExpression>

#include <algorithm>

namespace dogear::recommend {

namespace {

constexpr int FirstBucketedYear = 1500;
constexpr int EraSpanYears = 50;
constexpr char16_t LastAsciiCodePoint = 0x7f;

struct DimensionName {
    FeatureDimension dimension;
    QLatin1StringView name;
};

constexpr std::array<DimensionName, FeatureDimensionCount> DimensionNames = {{
    {FeatureDimension::Author, QLatin1StringView{"author"}},
    {FeatureDimension::Narrator, QLatin1StringView{"narrator"}},
    {FeatureDimension::Series, QLatin1StringView{"series"}},
    {FeatureDimension::Genre, QLatin1StringView{"genre"}},
    {FeatureDimension::Topic, QLatin1StringView{"topic"}},
    {FeatureDimension::Language, QLatin1StringView{"language"}},
    {FeatureDimension::Era, QLatin1StringView{"era"}},
    {FeatureDimension::Length, QLatin1StringView{"length"}},
}};

void sortUnique(QList<FeatureValue> &values)
{
    std::sort(values.begin(), values.end(), [](const FeatureValue &left, const FeatureValue &right) {
        return left.key != right.key ? left.key < right.key : left.label < right.label;
    });
    const auto last =
        std::unique(values.begin(), values.end(),
                    [](const FeatureValue &left, const FeatureValue &right) {
                        return left.key == right.key;
                    });
    values.erase(last, values.end());
}

QList<FeatureValue> namedValues(const QStringList &names)
{
    QList<FeatureValue> values;
    values.reserve(names.size());
    for (const QString &name : names) {
        QString key = normalizedKey(name);
        if (!key.isEmpty())
            values.append({std::move(key), name.simplified()});
    }
    sortUnique(values);
    return values;
}

QList<FeatureValue> singleValue(const QString &key)
{
    if (key.isEmpty())
        return {};
    return {FeatureValue{key, key}};
}

QList<FeatureValue> seriesValues(const QList<SeriesMembership> &memberships)
{
    QList<FeatureValue> values;
    for (const SeriesMembership &membership : memberships) {
        QString key = seriesKey(membership);
        if (!key.isEmpty())
            values.append({std::move(key), membership.name.simplified()});
    }
    sortUnique(values);
    return values;
}

QList<FeatureValue> eraValues(const BookFeatures &features)
{
    QList<FeatureValue> values = namedValues(features.eras);
    const QString bucket = eraLabel(features.year);
    if (!bucket.isEmpty())
        values.append({bucket, bucket});
    sortUnique(values);
    return values;
}

QString firstAuthor(const QList<FeatureValue> &authors)
{
    return authors.isEmpty() ? QString() : authors.constFirst().label;
}

} // namespace

QLatin1StringView dimensionName(FeatureDimension dimension)
{
    for (const DimensionName &entry : DimensionNames) {
        if (entry.dimension == dimension)
            return entry.name;
    }
    return {};
}

std::optional<FeatureDimension> dimensionFromName(QStringView name)
{
    for (const DimensionName &entry : DimensionNames) {
        if (name == entry.name)
            return entry.dimension;
    }
    return std::nullopt;
}

BookFeatures extractFeatures(const Book &book)
{
    BookFeatures features;
    features.title = book.title;
    features.authors = book.authorNames();
    features.narrators = book.narratorNames();
    features.series = book.series;
    features.language = book.language;
    features.durationMs = book.durationMs;
    features.year = book.year;
    for (const Tag &tag : book.tags) {
        switch (tag.kind) {
        case TagKind::Genre:
            features.genres.append(tag.name);
            break;
        case TagKind::Topic:
        case TagKind::AgeGroup:
            features.topics.append(tag.name);
            break;
        case TagKind::Era:
            features.eras.append(tag.name);
            break;
        case TagKind::Custom:
            break;
        }
    }
    return features;
}

FeatureSet featureSet(const BookFeatures &features)
{
    FeatureSet set;
    const auto at = [&set](FeatureDimension dimension) -> QList<FeatureValue> & {
        return set.values[static_cast<std::size_t>(dimension)];
    };
    at(FeatureDimension::Author) = namedValues(features.authors);
    at(FeatureDimension::Narrator) = namedValues(features.narrators);
    at(FeatureDimension::Series) = seriesValues(features.series);
    at(FeatureDimension::Genre) = namedValues(features.genres);
    at(FeatureDimension::Topic) = namedValues(features.topics);
    at(FeatureDimension::Language) = singleValue(languageKey(features.language));
    at(FeatureDimension::Era) = eraValues(features);
    at(FeatureDimension::Length) = singleValue(lengthBucket(features.durationMs));
    set.work = workKey(features.title, firstAuthor(set.of(FeatureDimension::Author)));
    return set;
}

QString normalizedKey(const QString &text)
{
    const bool ascii = std::all_of(text.cbegin(), text.cend(), [](QChar character) {
        return character.unicode() <= LastAsciiCodePoint;
    });
    // Decomposing separates accents from their letters so they can be dropped.
    const QString source = ascii ? text : text.normalized(QString::NormalizationForm_KD);

    QString key;
    key.reserve(source.size());
    for (const QChar character : source) {
        if (character.isLetterOrNumber())
            key.append(character.toCaseFolded());
        else if (character.isSurrogate())
            key.append(character); // Outside the BMP: keep as written.
    }
    return key;
}

QString languageKey(const QString &bcp47)
{
    const QString trimmed = bcp47.trimmed();
    qsizetype end = 0;
    while (end < trimmed.size() && trimmed.at(end).isLetter())
        ++end;
    return trimmed.left(end).toLower();
}

QString seriesKey(const SeriesMembership &membership)
{
    QString key = normalizedKey(membership.name);
    if (key.isEmpty() && membership.seriesId.isValid())
        key = QLatin1Char('#') + QString::number(membership.seriesId.value());
    return key;
}

QString eraLabel(int year)
{
    if (year <= 0)
        return {};
    if (year < FirstBucketedYear)
        return QStringLiteral("pre-%1").arg(FirstBucketedYear);
    const int start = year - year % EraSpanYears;
    return QStringLiteral("%1-%2").arg(start).arg(start + EraSpanYears - 1);
}

QString lengthBucket(qint64 durationMs)
{
    if (durationMs <= 0)
        return {};
    if (durationMs < ShortBookMaxMs)
        return QStringLiteral("short");
    if (durationMs < MediumBookMaxMs)
        return QStringLiteral("medium");
    if (durationMs < LongBookMaxMs)
        return QStringLiteral("long");
    return QStringLiteral("epic");
}

QString workKey(const QString &title, const QString &author)
{
    // "Emma (version 2) [dramatic reading]" -> "Emma"
    static const QRegularExpression trailingQualifier(
        QStringLiteral(R"(\s*[\(\[][^\)\]]*[\)\]]\s*$)"));
    // "Adventures of Sherlock Holmes, The" -> "Adventures of Sherlock Holmes"
    static const QRegularExpression trailingArticle(QStringLiteral(R"(,\s*(the|a|an)\s*$)"),
                                                    QRegularExpression::CaseInsensitiveOption);

    QString bare = title;
    for (;;) {
        const QRegularExpressionMatch match = trailingQualifier.match(bare);
        if (!match.hasMatch() || match.capturedStart() == 0)
            break;
        bare.truncate(match.capturedStart());
    }
    bare.remove(trailingArticle);

    const QString titleKey = normalizedKey(text::sortKey(bare));
    if (titleKey.isEmpty())
        return {};
    return titleKey + QLatin1Char('|') + normalizedKey(author);
}

} // namespace dogear::recommend
