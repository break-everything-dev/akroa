// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/Evidence.h>

#include <dogear/metadata/Normalize.h>

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <functional>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

enum Column {
    TitleColumn,
    AuthorsColumn,
    NarratorsColumn,
    SeriesColumn,
    SequenceColumn,
    YearColumn,
    PublisherColumn,
    DescriptionColumn,
    GenresColumn,
    LanguageColumn,
    IdsColumn,
    ColumnCount,
};

struct WeightRow {
    EvidenceKind kind;
    std::array<double, ColumnCount> weights;
};

// Research notes §6.5 "Source × field weights": probability that a value is
// right if this source asserts it; 0 = the source does not provide the field.
// FfMetadata and IaFiles are not in the research table; they mirror generic
// tags at cue-sheet strength.
constexpr WeightRow WeightTable[] = {
    {EvidenceKind::User, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
    {EvidenceKind::AbsJson, {.95, .95, .95, .95, .95, .90, .90, .90, .90, .90, .95}},
    {EvidenceKind::Opf, {.90, .90, .85, .90, .90, .80, .85, .85, .70, .85, .90}},
    {EvidenceKind::Nfo, {.80, .80, .80, .80, .80, .70, .80, .80, .60, .70, .85}},
    {EvidenceKind::DescTxt, {0, 0, 0, 0, 0, 0, 0, .85, 0, 0, 0}},
    {EvidenceKind::ReaderTxt, {0, 0, .85, 0, 0, 0, 0, 0, 0, 0, 0}},
    {EvidenceKind::CueSheet, {.60, .40, 0, 0, 0, .50, 0, 0, .40, 0, 0}},
    {EvidenceKind::FfMetadata, {.60, .60, .50, 0, 0, .50, .60, .60, .40, .60, 0}},
    {EvidenceKind::IaMeta, {.90, .85, 0, 0, 0, .50, 0, .80, .50, .85, 1.0}},
    {EvidenceKind::IaFiles, {.70, .70, 0, 0, 0, 0, 0, 0, .30, 0, 1.0}},
    {EvidenceKind::TagDedicated, {0, 0, .90, .90, .90, 0, 0, 0, 0, 0, .90}},
    {EvidenceKind::TagGeneric, {.80, .80, .70, .60, .60, .60, .75, .70, .50, .70, 0}},
    {EvidenceKind::PathLayout, {.70, .70, .75, .70, .75, .60, 0, 0, 0, 0, .85}},
    {EvidenceKind::PathPattern, {.55, .45, .70, .50, .60, .60, 0, 0, 0, 0, .85}},
    {EvidenceKind::FileName, {.40, .30, 0, .30, .40, 0, 0, 0, 0, 0, 0}},
    {EvidenceKind::LibriVox, {.95, .97, .97, 0, 0, .80, 0, .90, .90, .95, 1.0}},
};

int columnFor(const QString &field)
{
    if (field == field::Title || field == field::Subtitle)
        return TitleColumn;
    if (field == field::Authors || field == field::Translators)
        return AuthorsColumn;
    if (field == field::Narrators)
        return NarratorsColumn;
    if (field == field::Series)
        return SeriesColumn;
    if (field == SequenceWeightField)
        return SequenceColumn;
    if (field == field::Year)
        return YearColumn;
    if (field == field::Publisher)
        return PublisherColumn;
    if (field == field::Description)
        return DescriptionColumn;
    if (field == field::Genres || field == field::Topics || field == field::AgeGroup)
        return GenresColumn;
    if (field == field::Language)
        return LanguageColumn;
    if (field == field::ExternalIds || field == field::Links)
        return IdsColumn;
    return -1;
}

// Tag weights by convention (§6.5 "Tags, generic keys" row and §1.1).
constexpr double AlbumArtistWeight = 0.80;
constexpr double ArtistWeight = 0.65;
constexpr double ArtistCreditWeight = 0.70;
constexpr double ComposerWeight = 0.70;
constexpr double ComposerWithoutHintWeight = 0.50;
constexpr double SplitNarratorWeight = 0.50;
constexpr double DedicatedWeight = 0.90;
constexpr double MovementWeight = 0.90;
constexpr double MovementWithoutHintWeight = 0.60;
constexpr double GroupingWeight = 0.60;
constexpr double AlbumSortWeight = 0.40;
constexpr double MinMajorityShare = 0.60;
constexpr double MinorityFactor = 0.5;

struct Pick {
    int index = -1;
    double share = 0.0;

    [[nodiscard]] bool found() const { return index >= 0; }
    [[nodiscard]] double factor() const { return share < MinMajorityShare ? MinorityFactor : 1.0; }
};

/// The most common non-empty key across files (ties: the earliest file).
Pick majority(const QList<FileTags> &files, const std::function<QString(const FileTags &)> &keyOf)
{
    QMap<QString, std::pair<int, int>> counts; // key -> (count, first index)
    for (qsizetype i = 0; i < files.size(); ++i) {
        const QString key = keyOf(files.at(i));
        if (key.isEmpty())
            continue;
        auto &entry = counts[key];
        if (entry.first == 0)
            entry.second = int(i);
        ++entry.first;
    }
    Pick best;
    int bestCount = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        const auto [count, first] = it.value();
        if (count > bestCount || (count == bestCount && first < best.index)) {
            bestCount = count;
            best.index = first;
        }
    }
    if (best.found())
        best.share = double(bestCount) / double(files.size());
    return best;
}

QString peopleKey(const QStringList &names)
{
    QStringList keys;
    for (const QString &name : names)
        keys.append(normalize::personKey(name));
    keys.sort();
    return keys.join(u'|');
}

QString bookTitleOf(const FileTags &f, bool singleFile)
{
    return singleFile && f.album.isEmpty() ? f.title : f.album;
}

QStringList realGenres(const QStringList &genres)
{
    QStringList out;
    for (const QString &g : genres) {
        if (!normalize::isMediaKindGenre(g))
            out.append(g);
    }
    return out;
}

void setWeight(Evidence &e, QLatin1StringView field, double weight)
{
    e.fieldWeights.insert(QString(field), weight);
}

void addNarrators(const QList<FileTags> &files, Evidence &generic, Evidence &dedicated)
{
    const Pick pick = majority(files, [](const FileTags &f) { return peopleKey(f.narrators); });
    if (!pick.found())
        return;
    const FileTags &f = files.at(pick.index);
    double weight = 0.0;
    Evidence *target = &generic;
    switch (f.narratorBasis) {
    case NarratorBasis::Dedicated:
        target = &dedicated;
        weight = DedicatedWeight;
        break;
    case NarratorBasis::Composer:
        weight = f.audiobookHint ? ComposerWeight : ComposerWithoutHintWeight;
        break;
    case NarratorBasis::ArtistCredit:
        weight = ArtistCreditWeight;
        break;
    case NarratorBasis::ArtistExtra:
        weight = SplitNarratorWeight;
        break;
    case NarratorBasis::None:
        return;
    }
    target->narrators = f.narrators;
    setWeight(*target, field::Narrators, weight * pick.factor());
}

void addSeries(const QList<FileTags> &files, Evidence &generic, Evidence &dedicated)
{
    const Pick pick = majority(files, [](const FileTags &f) {
        return f.series.isEmpty() ? QString()
                                  : normalize::titleKey(f.series) + u'#' + f.seriesSequence;
    });
    if (!pick.found())
        return;
    const FileTags &f = files.at(pick.index);
    double weight = 0.0;
    Evidence *target = &generic;
    switch (f.seriesBasis) {
    case SeriesBasis::Dedicated:
        target = &dedicated;
        weight = DedicatedWeight;
        break;
    case SeriesBasis::Movement:
        target = &dedicated;
        weight = (f.showMovement || f.audiobookHint) ? MovementWeight : MovementWithoutHintWeight;
        break;
    case SeriesBasis::Grouping:
        weight = GroupingWeight;
        break;
    case SeriesBasis::AlbumSort:
        weight = AlbumSortWeight;
        break;
    case SeriesBasis::None:
        return;
    }
    SeriesMembership membership;
    membership.name = f.series;
    membership.sequence = f.seriesSequence;
    target->series = {membership};
    setWeight(*target, field::Series, weight * pick.factor());
    setWeight(*target, SequenceWeightField, weight * pick.factor());
}

void addAuthors(const QList<FileTags> &files, Evidence &generic)
{
    const Pick pick = majority(files, [](const FileTags &f) { return peopleKey(f.authors); });
    if (!pick.found())
        return;
    const FileTags &f = files.at(pick.index);
    double weight = AlbumArtistWeight;
    if (f.authorBasis == AuthorBasis::Artist)
        weight = ArtistWeight;
    else if (f.authorBasis == AuthorBasis::ArtistCredit)
        weight = ArtistCreditWeight;
    generic.authors = f.authors;
    setWeight(generic, field::Authors, weight * pick.factor());
}

/// Adds a plain text field chosen by majority.
void addText(const QList<FileTags> &files, Evidence &e, QLatin1StringView field,
             QString Evidence::*target, const std::function<QString(const FileTags &)> &valueOf,
             const std::function<QString(const QString &)> &keyOf)
{
    const Pick pick = majority(files, [&](const FileTags &f) { return keyOf(valueOf(f)); });
    if (!pick.found())
        return;
    e.*target = valueOf(files.at(pick.index));
    if (pick.factor() < 1.0)
        setWeight(e, field, baseWeight(e.kind, field) * pick.factor());
}

QString foldKey(const QString &value)
{
    return normalize::simplify(value).toCaseFolded();
}

QString boundaryTitle(const FileTags &f, const QString &fileName)
{
    QString title = f.title;
    if (title.isEmpty())
        title = QFileInfo(fileName).completeBaseName();
    if (!f.album.isEmpty()) {
        for (const QString &separator : {u" - "_s, u": "_s}) {
            if (title.startsWith(f.album + separator, Qt::CaseInsensitive)
                && title.size() > f.album.size() + separator.size())
                title = title.mid(f.album.size() + separator.size());
        }
    }
    static const QRegularExpression trackPrefix(uR"(^\d{1,3}\s*(?:[-._]\s*|\s+)(?=\S))"_s);
    const QString stripped = QString(title).remove(trackPrefix).trimmed();
    return stripped.isEmpty() ? title.trimmed() : stripped;
}

} // namespace

QStringList Evidence::rawValues(const QString &key) const
{
    QStringList out;
    for (const RawTag &tag : raw) {
        if (tag.key.compare(key, Qt::CaseInsensitive) == 0)
            out.append(tag.value);
    }
    return out;
}

Evidence makeEvidence(EvidenceKind kind, const QString &locator)
{
    Evidence e;
    e.kind = kind;
    e.source = sourceFor(kind);
    e.locator = locator;
    return e;
}

MetadataSource sourceFor(EvidenceKind kind)
{
    switch (kind) {
    case EvidenceKind::User:
        return MetadataSource::User;
    case EvidenceKind::AbsJson:
    case EvidenceKind::Opf:
    case EvidenceKind::Nfo:
    case EvidenceKind::DescTxt:
    case EvidenceKind::ReaderTxt:
    case EvidenceKind::CueSheet:
    case EvidenceKind::FfMetadata:
    case EvidenceKind::IaMeta:
    case EvidenceKind::IaFiles:
        return MetadataSource::Sidecar;
    case EvidenceKind::TagDedicated:
    case EvidenceKind::TagGeneric:
        return MetadataSource::EmbeddedTags;
    case EvidenceKind::PathLayout:
    case EvidenceKind::PathPattern:
    case EvidenceKind::FileName:
        return MetadataSource::Path;
    case EvidenceKind::LibriVox:
        return MetadataSource::Catalog;
    }
    return MetadataSource::Inferred;
}

int familyOf(EvidenceKind kind)
{
    switch (kind) {
    case EvidenceKind::DescTxt:
    case EvidenceKind::ReaderTxt:
        return int(EvidenceKind::DescTxt);
    case EvidenceKind::IaMeta:
    case EvidenceKind::IaFiles:
        return int(EvidenceKind::IaMeta);
    case EvidenceKind::TagDedicated:
    case EvidenceKind::TagGeneric:
        return int(EvidenceKind::TagGeneric);
    case EvidenceKind::PathLayout:
    case EvidenceKind::PathPattern:
    case EvidenceKind::FileName:
        return int(EvidenceKind::PathLayout);
    default:
        return int(kind);
    }
}

double baseWeight(EvidenceKind kind, const QString &field)
{
    const int column = columnFor(field);
    if (column < 0)
        return 0.0;
    for (const WeightRow &row : WeightTable) {
        if (row.kind == kind)
            return row.weights.at(std::size_t(column));
    }
    return 0.0;
}

double weightOf(const Evidence &evidence, const QString &field)
{
    const auto it = evidence.fieldWeights.constFind(field);
    const double base =
        it != evidence.fieldWeights.constEnd() ? *it : baseWeight(evidence.kind, field);
    return base * std::clamp(evidence.confidence, 0.0, 1.0);
}

QList<Evidence> evidenceFromTags(const QList<FileTags> &files, const QStringList &fileNames)
{
    if (files.isEmpty())
        return {};
    const bool single = files.size() == 1;
    Evidence generic = makeEvidence(EvidenceKind::TagGeneric, u"tags"_s);
    Evidence dedicated = makeEvidence(EvidenceKind::TagDedicated, u"tags"_s);

    addText(
        files, generic, field::Title, &Evidence::title,
        [single](const FileTags &f) { return bookTitleOf(f, single); }, normalize::titleKey);
    addText(
        files, generic, field::Subtitle, &Evidence::subtitle,
        [](const FileTags &f) { return f.subtitle; }, foldKey);
    addAuthors(files, generic);
    addNarrators(files, generic, dedicated);
    addSeries(files, generic, dedicated);
    addText(
        files, generic, field::Publisher, &Evidence::publisher,
        [](const FileTags &f) { return f.publisher; }, foldKey);
    addText(
        files, generic, field::Description, &Evidence::description,
        [](const FileTags &f) { return f.description; }, foldKey);
    addText(
        files, generic, field::Language, &Evidence::language,
        [](const FileTags &f) { return f.language; }, foldKey);

    const Pick year = majority(
        files, [](const FileTags &f) { return f.year > 0 ? QString::number(f.year) : QString(); });
    if (year.found()) {
        generic.year = files.at(year.index).year;
        if (year.factor() < 1.0)
            setWeight(generic, field::Year, baseWeight(generic.kind, field::Year) * year.factor());
    }
    const Pick genres = majority(
        files, [](const FileTags &f) { return realGenres(f.genres).join(u'|').toCaseFolded(); });
    if (genres.found()) {
        generic.genres = realGenres(files.at(genres.index).genres);
        if (genres.factor() < 1.0)
            setWeight(generic, field::Genres,
                      baseWeight(generic.kind, field::Genres) * genres.factor());
    }
    for (const FileTags &f : files) {
        if (!f.isbn.isEmpty() && !dedicated.externalIds.contains(QString(externalid::Isbn)))
            dedicated.externalIds.insert(QString(externalid::Isbn), f.isbn);
        if (!f.asin.isEmpty() && !dedicated.externalIds.contains(QString(externalid::Asin)))
            dedicated.externalIds.insert(QString(externalid::Asin), f.asin);
    }

    const bool anyEmbedded = std::any_of(files.cbegin(), files.cend(),
                                         [](const FileTags &f) { return !f.chapters.isEmpty(); });
    const QList<Chapter> chapters = chaptersFromFiles(files, fileNames);
    (anyEmbedded ? dedicated : generic).chapters = chapters;

    QList<Evidence> out;
    out.append(dedicated);
    out.append(generic);
    return out;
}

QList<Chapter> chaptersFromFiles(const QList<FileTags> &files, const QStringList &fileNames)
{
    QList<Chapter> out;
    qint64 offsetMs = 0;
    for (qsizetype i = 0; i < files.size(); ++i) {
        const FileTags &f = files.at(i);
        if (!f.chapters.isEmpty()) {
            for (Chapter c : f.chapters) {
                c.startMs += offsetMs;
                c.endMs += offsetMs;
                out.append(c);
            }
        } else {
            Chapter c;
            c.title = boundaryTitle(f, fileNames.value(i));
            if (c.title.isEmpty())
                c.title = QString::number(i + 1);
            c.startMs = offsetMs;
            c.endMs = offsetMs + f.durationMs;
            c.source = ChapterSource::FileBoundary;
            out.append(c);
        }
        offsetMs += f.durationMs;
    }
    normalize::finalizeChapters(out, offsetMs);
    return out;
}

} // namespace dogear::metadata
