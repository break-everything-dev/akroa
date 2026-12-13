// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/SidecarParser.h>

#include "Logging.h"

#include <dogear/core/Text.h>
#include <dogear/metadata/BookGrouping.h>
#include <dogear/metadata/Normalize.h>

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

constexpr int MinNfoKeys = 2;
constexpr qint64 MsPerSecond = 1000;
constexpr qint64 CueFramesPerSecond = 75;
constexpr double NanosecondsPerMs = 1.0e6;

Error parseError(const QString &what)
{
    return makeError(ErrorCode::Parse, what);
}

QString languageOrRaw(const QString &value)
{
    const QString code = normalize::languageCode(value);
    return code.isEmpty() ? value.trimmed() : code;
}

void addRaw(Evidence &e, const QString &key, const QString &value)
{
    if (!value.trimmed().isEmpty())
        e.raw.append(RawTag{key, value.trimmed()});
}

// --- Audiobookshelf metadata.json -------------------------------------------

QString jsonText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(value.toDouble(), 'g', QLocale::FloatingPointShortest);
    return {};
}

QStringList jsonNames(const QJsonValue &value)
{
    QStringList out;
    const auto addName = [&](const QJsonValue &v) {
        const QString name = v.isObject() ? jsonText(v.toObject().value(u"name"_s)) : jsonText(v);
        if (!name.isEmpty())
            out.append(name);
    };
    if (value.isArray()) {
        for (const QJsonValue &v : value.toArray())
            addName(v);
    } else {
        addName(value);
    }
    return out;
}

QList<SeriesMembership> jsonSeries(const QJsonValue &value)
{
    QList<SeriesMembership> out;
    static const QRegularExpression nameHash(uR"(^(.+?)\s*#\s*(\S.*)$)"_s);
    const QJsonArray items = value.isArray() ? value.toArray() : QJsonArray{value};
    for (const QJsonValue &v : items) {
        SeriesMembership m;
        if (v.isObject()) {
            m.name = jsonText(v.toObject().value(u"name"_s));
            m.sequence = jsonText(v.toObject().value(u"sequence"_s));
        } else if (const QString text = jsonText(v); !text.isEmpty()) {
            const auto match = nameHash.match(text);
            m.name = match.hasMatch() ? match.captured(1) : text;
            m.sequence = match.hasMatch() ? match.captured(2) : QString();
        }
        m.name = normalize::simplify(m.name);
        m.sequence = normalize::normalizeSequence(m.sequence);
        if (!m.name.isEmpty())
            out.append(m);
    }
    return out;
}

// --- OPF ----------------------------------------------------------------------

struct OpfCreator {
    QString id;
    QString name;
    QString role;
    QString fileAs;
};

QString attribute(const QXmlStreamAttributes &attributes, QStringView localName)
{
    for (const QXmlStreamAttribute &a : attributes) {
        if (a.name() == localName)
            return a.value().toString().trimmed();
    }
    return {};
}

void addOpfIdentifier(Evidence &e, const QString &scheme, const QString &value)
{
    const QString s = scheme.toLower();
    const QString v = value.trimmed();
    if (s == u"isbn"_s || v.startsWith(u"urn:isbn:"_s, Qt::CaseInsensitive)) {
        if (const QString isbn = normalize::isbn(v); !isbn.isEmpty())
            e.externalIds.insert(QString(externalid::Isbn), isbn);
    } else if (s == u"asin"_s || s == u"amazon"_s || s == u"mobi-asin"_s) {
        if (const QString asin = normalize::asin(v); !asin.isEmpty())
            e.externalIds.insert(QString(externalid::Asin), asin);
    } else if (s == u"goodreads"_s || s == u"google"_s) {
        e.externalIds.insert(s, v);
    }
    addRaw(e, u"identifier:"_s + s, v);
}

// --- NFO -----------------------------------------------------------------------

QString nfoKey(const QString &label)
{
    QString key;
    for (const QChar c : label.toLower()) {
        if (c.isLetter())
            key.append(c);
    }
    return key;
}

/// Applies one recognised key; false when the key is unknown.
bool applyNfoKey(Evidence &e, const QString &key, const QString &value, SeriesMembership &series)
{
    static const QStringList authorKeys{u"author"_s, u"authors"_s, u"writtenby"_s, u"writer"_s};
    static const QStringList narratorKeys{u"readby"_s,     u"narrator"_s, u"narrators"_s,
                                          u"narratedby"_s, u"reader"_s,   u"readers"_s};
    static const QStringList seriesKeys{u"seriesname"_s, u"series"_s};
    static const QStringList positionKeys{u"positioninseries"_s, u"bookinseries"_s,
                                          u"seriesnumber"_s,     u"seriesposition"_s,
                                          u"volume"_s,           u"book"_s};
    static const QStringList yearKeys{u"releasedate"_s, u"published"_s, u"year"_s,
                                      u"date"_s,        u"copyright"_s, u"publicationdate"_s};
    static const QStringList genreKeys{u"genre"_s, u"genres"_s, u"category"_s};
    if (key == u"title"_s) {
        e.title = normalize::simplify(value);
    } else if (key == u"subtitle"_s) {
        e.subtitle = normalize::simplify(value);
    } else if (authorKeys.contains(key)) {
        e.authors += normalize::peopleNames({value});
    } else if (narratorKeys.contains(key)) {
        e.narrators += normalize::peopleNames({value});
    } else if (seriesKeys.contains(key)) {
        series.name = normalize::simplify(value);
    } else if (positionKeys.contains(key)) {
        series.sequence = normalize::normalizeSequence(value);
    } else if (yearKeys.contains(key)) {
        if (e.year == 0)
            e.year = normalize::parseYear(value);
    } else if (genreKeys.contains(key)) {
        e.genres += normalize::splitGenres(value, true);
    } else if (key == u"tags"_s) {
        e.topics += normalize::splitGenres(value, true);
    } else if (key == u"publisher"_s) {
        e.publisher = normalize::simplify(value);
    } else if (key == u"isbn"_s) {
        if (const QString isbn = normalize::isbn(value); !isbn.isEmpty())
            e.externalIds.insert(QString(externalid::Isbn), isbn);
    } else if (key == u"asin"_s) {
        if (const QString asin = normalize::asin(value); !asin.isEmpty())
            e.externalIds.insert(QString(externalid::Asin), asin);
    } else if (key == u"language"_s) {
        e.language = languageOrRaw(value);
    } else if (key == u"unabridged"_s || key == u"abridged"_s) {
        const bool yes = value.trimmed().startsWith(u'y', Qt::CaseInsensitive)
            || value.trimmed() == u"1"_s
            || value.trimmed().compare(u"true"_s, Qt::CaseInsensitive) == 0;
        e.abridged = key == u"abridged"_s ? yes : !yes;
    } else if (key == u"description"_s || key == u"summary"_s) {
        e.description = value.trimmed();
    } else {
        return false;
    }
    return true;
}

Result<Evidence> parseXmlNfo(const QString &text)
{
    Evidence e = makeEvidence(EvidenceKind::Nfo, u"album.nfo"_s);
    QXmlStreamReader xml(text);
    int recognised = 0;
    int depth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isEndElement())
            --depth;
        if (!xml.isStartElement())
            continue;
        if (++depth == 1)
            continue; // the root (<album>, <movie> ...)
        const QString name = xml.name().toString().toLower();
        const QString value = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
        --depth;
        if (value.isEmpty())
            continue;
        addRaw(e, name, value);
        if (name == u"title"_s) {
            e.title = normalize::simplify(value);
        } else if (name == u"artist"_s || name == u"albumartist"_s || name == u"author"_s) {
            e.authors += normalize::peopleNames({value});
        } else if (name == u"narrator"_s) {
            e.narrators += normalize::peopleNames({value});
        } else if (name == u"genre"_s) {
            e.genres += normalize::splitGenres(value);
        } else if (name == u"year"_s || name == u"releasedate"_s) {
            e.year = normalize::parseYear(value);
        } else if (name == u"review"_s || name == u"plot"_s || name == u"outline"_s) {
            e.description = normalize::htmlToPlainText(value);
        } else if (name == u"publisher"_s || name == u"label"_s) {
            e.publisher = normalize::simplify(value);
        } else {
            continue;
        }
        ++recognised;
    }
    if (xml.hasError())
        return parseError(u"Malformed XML NFO: %1"_s.arg(xml.errorString()));
    if (recognised < MinNfoKeys)
        return parseError(u"NFO has too few recognised keys"_s);
    e.authors.removeDuplicates();
    return e;
}

// --- cue sheets ------------------------------------------------------------------

/// Text of a cue value: quoted (with \" escapes) or the rest of the line.
QString cueValue(const QString &rest)
{
    const QString r = rest.trimmed();
    if (!r.startsWith(u'"'))
        return r;
    QString out;
    for (qsizetype i = 1; i < r.size(); ++i) {
        const QChar c = r.at(i);
        if (c == u'\\' && i + 1 < r.size() && r.at(i + 1) == u'"') {
            out.append(u'"');
            ++i;
        } else if (c == u'"') {
            break;
        } else {
            out.append(c);
        }
    }
    return out;
}

qint64 cueTimeMs(const QString &text)
{
    static const QRegularExpression msf(uR"(^(\d+):(\d{1,2}):(\d{1,2})$)"_s);
    const auto m = msf.match(text.trimmed());
    if (!m.hasMatch())
        return -1;
    constexpr qint64 SecondsPerMinute = 60;
    const qint64 seconds =
        m.captured(1).toLongLong() * SecondsPerMinute + m.captured(2).toLongLong();
    const qint64 frames = m.captured(3).toLongLong();
    return seconds * MsPerSecond
        + (frames * MsPerSecond + CueFramesPerSecond / 2) / CueFramesPerSecond;
}

// --- ffmetadata -------------------------------------------------------------------

bool endsWithEscape(const QString &line)
{
    qsizetype backslashes = 0;
    for (qsizetype i = line.size() - 1; i >= 0 && line.at(i) == u'\\'; --i)
        ++backslashes;
    return backslashes % 2 == 1;
}

QString ffUnescape(const QString &text)
{
    QString out;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == u'\\' && i + 1 < text.size())
            ++i;
        out.append(text.at(i));
    }
    return out;
}

qsizetype unescapedEquals(const QString &line)
{
    for (qsizetype i = 0; i < line.size(); ++i) {
        if (line.at(i) == u'\\')
            ++i;
        else if (line.at(i) == u'=')
            return i;
    }
    return -1;
}

struct FfChapter {
    qint64 num = 0;
    qint64 den = 0;
    qint64 start = -1;
    qint64 end = -1;
    QString title;
};

qint64 ffToMs(qint64 value, const FfChapter &c, double unitsPerMs)
{
    if (c.num > 0 && c.den > 0)
        return qint64(double(value) * double(c.num) * double(MsPerSecond) / double(c.den));
    return qint64(double(value) / unitsPerMs);
}

} // namespace

QList<IaFile> IaFileList::originalAudio() const
{
    QList<IaFile> out;
    for (const IaFile &f : files) {
        if (f.source == u"original"_s && BookGrouping::isAudioFileName(f.name))
            out.append(f);
    }
    std::stable_sort(out.begin(), out.end(), [](const IaFile &a, const IaFile &b) {
        if ((a.track > 0) != (b.track > 0))
            return a.track > 0;
        if (a.track != b.track)
            return a.track < b.track;
        return text::naturalCompare(a.name, b.name) < 0;
    });
    return out;
}

SidecarKind SidecarParser::detect(const QString &fileName, const QByteArray &head)
{
    if (head.startsWith(";FFMETADATA") || head.startsWith("\xEF\xBB\xBF;FFMETADATA"))
        return SidecarKind::FfMetadata;
    const QString name = QFileInfo(fileName).fileName().toLower();
    if (name == u"metadata.json"_s)
        return SidecarKind::AbsJson;
    if (name.endsWith(u".opf"_s))
        return SidecarKind::Opf;
    if (name.endsWith(u".nfo"_s))
        return SidecarKind::Nfo;
    if (name == u"desc.txt"_s)
        return SidecarKind::DescTxt;
    if (name == u"reader.txt"_s)
        return SidecarKind::ReaderTxt;
    if (name.endsWith(u".cue"_s))
        return SidecarKind::CueSheet;
    if (name.endsWith(u".ffmetadata"_s) || name.endsWith(u".chapters.txt"_s))
        return SidecarKind::FfMetadata;
    if (name.endsWith(u"_meta.xml"_s))
        return SidecarKind::IaMeta;
    if (name.endsWith(u"_files.xml"_s))
        return SidecarKind::IaFiles;
    return SidecarKind::Unknown;
}

Result<Evidence> SidecarParser::parse(SidecarKind kind, const QByteArray &bytes,
                                      const QString &locator)
{
    Result<Evidence> result = parseError(u"Unknown sidecar kind"_s);
    switch (kind) {
    case SidecarKind::AbsJson:
        result = parseAbsJson(bytes);
        break;
    case SidecarKind::Opf:
        result = parseOpf(bytes);
        break;
    case SidecarKind::Nfo:
        result = parseNfo(bytes);
        break;
    case SidecarKind::DescTxt:
        result = parseDescTxt(bytes);
        break;
    case SidecarKind::ReaderTxt:
        result = parseReaderTxt(bytes);
        break;
    case SidecarKind::CueSheet:
        result = parseCue(bytes);
        break;
    case SidecarKind::FfMetadata:
        result = parseFfMetadata(bytes);
        break;
    case SidecarKind::IaMeta:
        result = parseIaMeta(bytes);
        break;
    case SidecarKind::IaFiles: {
        const Result<IaFileList> list = parseIaFiles(bytes);
        if (!list)
            return list.error();
        result = evidenceFromIaFiles(list.value());
        break;
    }
    case SidecarKind::Unknown:
        break;
    }
    if (result && !locator.isEmpty())
        result.value().locator = locator;
    if (!result)
        qCDebug(lcMetadata) << "Sidecar not usable:" << result.error();
    return result;
}

Result<Evidence> SidecarParser::parseAbsJson(const QByteArray &bytes)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return parseError(u"metadata.json: %1"_s.arg(error.errorString()));
    const QJsonObject root = doc.object();
    // Newer files nest the book under "metadata"; chapters stay at the root.
    const QJsonObject meta =
        root.value(u"metadata"_s).isObject() ? root.value(u"metadata"_s).toObject() : root;

    Evidence e = makeEvidence(EvidenceKind::AbsJson, u"metadata.json"_s);
    e.title = normalize::simplify(jsonText(meta.value(u"title"_s)));
    e.subtitle = normalize::simplify(jsonText(meta.value(u"subtitle"_s)));
    e.description = jsonText(meta.value(u"description"_s));
    e.publisher = normalize::simplify(jsonText(meta.value(u"publisher"_s)));
    e.language = languageOrRaw(jsonText(meta.value(u"language"_s)));
    e.year = normalize::parseYear(jsonText(meta.value(u"publishedYear"_s)));
    if (e.year == 0)
        e.year = normalize::parseYear(jsonText(meta.value(u"publishedDate"_s)));
    e.authors = normalize::peopleNames(jsonNames(meta.value(u"authors"_s)));
    if (e.authors.isEmpty())
        e.authors = normalize::peopleNames({jsonText(meta.value(u"authorName"_s))});
    e.narrators = normalize::peopleNames(jsonNames(meta.value(u"narrators"_s)));
    if (e.narrators.isEmpty())
        e.narrators = normalize::peopleNames({jsonText(meta.value(u"narratorName"_s))});
    e.series = jsonSeries(meta.value(u"series"_s));
    for (const QString &g : jsonNames(meta.value(u"genres"_s)))
        e.genres += normalize::splitGenres(g);
    for (const QString &t : jsonNames(root.value(u"tags"_s)))
        e.topics.append(normalize::simplify(t));
    if (const QString isbn = normalize::isbn(jsonText(meta.value(u"isbn"_s))); !isbn.isEmpty())
        e.externalIds.insert(QString(externalid::Isbn), isbn);
    if (const QString asin = normalize::asin(jsonText(meta.value(u"asin"_s))); !asin.isEmpty())
        e.externalIds.insert(QString(externalid::Asin), asin);
    if (meta.value(u"abridged"_s).isBool())
        e.abridged = meta.value(u"abridged"_s).toBool();

    const QJsonArray chapters = root.value(u"chapters"_s).toArray();
    for (const QJsonValue &v : chapters) {
        const QJsonObject o = v.toObject();
        bool ok = false;
        const double start = jsonText(o.value(u"start"_s)).toDouble(&ok);
        if (!ok || start < 0)
            continue;
        Chapter c;
        c.title = jsonText(o.value(u"title"_s));
        c.startMs = qRound64(start * double(MsPerSecond));
        c.endMs = qRound64(jsonText(o.value(u"end"_s)).toDouble() * double(MsPerSecond));
        c.source = ChapterSource::CueSheet;
        e.chapters.append(c);
    }
    if (!e.chapters.isEmpty())
        normalize::finalizeChapters(e.chapters, e.chapters.last().endMs);
    for (auto it = meta.constBegin(); it != meta.constEnd(); ++it)
        addRaw(e, it.key(), jsonText(it.value()));
    return e;
}

Result<Evidence> SidecarParser::parseOpf(const QByteArray &bytes)
{
    Evidence e = makeEvidence(EvidenceKind::Opf, u"metadata.opf"_s);
    QXmlStreamReader xml(bytes);
    QList<OpfCreator> creators;
    QMap<QString, QString> refinedRole;
    QMap<QString, QString> collections;
    QMap<QString, QString> collectionType;
    QMap<QString, QString> collectionPosition;
    QMap<QString, QString> manifest;
    QString calibreSeries;
    QString calibreIndex;
    QString coverId;
    QString guideCover;

    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        const QString name = xml.name().toString();
        const QXmlStreamAttributes attributes = xml.attributes();
        if (name == u"title"_s && e.title.isEmpty()) {
            e.title =
                normalize::simplify(xml.readElementText(QXmlStreamReader::IncludeChildElements));
        } else if (name == u"creator"_s || name == u"contributor"_s) {
            OpfCreator c{attribute(attributes, u"id"),
                         {},
                         attribute(attributes, u"role"),
                         attribute(attributes, u"file-as")};
            if (c.role.isEmpty() && name == u"contributor"_s)
                c.role = u"ctb"_s;
            c.name =
                normalize::simplify(xml.readElementText(QXmlStreamReader::IncludeChildElements));
            creators.append(c);
        } else if (name == u"date"_s && e.year == 0) {
            e.year = normalize::parseYear(xml.readElementText());
        } else if (name == u"description"_s) {
            e.description = normalize::htmlToPlainText(
                xml.readElementText(QXmlStreamReader::IncludeChildElements));
        } else if (name == u"publisher"_s) {
            e.publisher = normalize::simplify(xml.readElementText());
        } else if (name == u"identifier"_s) {
            const QString scheme = attribute(attributes, u"scheme");
            addOpfIdentifier(e, scheme, xml.readElementText());
        } else if (name == u"language"_s) {
            e.language = languageOrRaw(xml.readElementText());
        } else if (name == u"subject"_s) {
            e.genres += normalize::splitGenres(xml.readElementText());
        } else if (name == u"meta"_s) {
            const QString metaName = attribute(attributes, u"name");
            const QString content = attribute(attributes, u"content");
            const QString property = attribute(attributes, u"property");
            const QString refines = attribute(attributes, u"refines").remove(u'#');
            if (metaName == u"calibre:series"_s)
                calibreSeries = content;
            else if (metaName == u"calibre:series_index"_s)
                calibreIndex = content;
            else if (metaName == u"cover"_s)
                coverId = content;
            else if (!metaName.isEmpty())
                addRaw(e, metaName, content);
            if (!property.isEmpty()) {
                const QString text = xml.readElementText().trimmed();
                if (property == u"belongs-to-collection"_s)
                    collections.insert(attribute(attributes, u"id"), text);
                else if (property == u"collection-type"_s)
                    collectionType.insert(refines, text);
                else if (property == u"group-position"_s)
                    collectionPosition.insert(refines, text);
                else if (property == u"role"_s)
                    refinedRole.insert(refines, text);
            }
        } else if (name == u"item"_s) {
            manifest.insert(attribute(attributes, u"id"), attribute(attributes, u"href"));
        } else if (name == u"reference"_s && attribute(attributes, u"type") == u"cover"_s) {
            guideCover = attribute(attributes, u"href");
        }
    }
    if (xml.hasError())
        return parseError(u"Malformed OPF: %1"_s.arg(xml.errorString()));

    for (const OpfCreator &c : std::as_const(creators)) {
        const QString role = (c.role.isEmpty() ? refinedRole.value(c.id) : c.role).toLower();
        addRaw(e, u"creator:"_s + (role.isEmpty() ? u"aut"_s : role), c.name);
        if (!c.fileAs.isEmpty())
            addRaw(e, u"file-as"_s, c.fileAs);
        if (role.isEmpty() || role == u"aut"_s)
            e.authors += normalize::peopleNames({c.name});
        else if (role == u"nrt"_s)
            e.narrators += normalize::peopleNames({c.name});
        else if (role == u"trl"_s)
            e.translators += normalize::peopleNames({c.name});
    }
    if (!calibreSeries.trimmed().isEmpty()) {
        SeriesMembership m;
        m.name = normalize::simplify(calibreSeries);
        m.sequence = normalize::normalizeSequence(calibreIndex);
        e.series.append(m);
    }
    for (auto it = collections.cbegin(); it != collections.cend(); ++it) {
        const QString type = collectionType.value(it.key());
        if (!type.isEmpty() && type != u"series"_s)
            continue;
        SeriesMembership m;
        m.name = normalize::simplify(it.value());
        m.sequence = normalize::normalizeSequence(collectionPosition.value(it.key()));
        if (!m.name.isEmpty()
            && std::none_of(e.series.cbegin(), e.series.cend(), [&](const SeriesMembership &s) {
                   return normalize::titleKey(s.name) == normalize::titleKey(m.name);
               }))
            e.series.append(m);
    }
    e.coverPath = !guideCover.isEmpty() ? guideCover : manifest.value(coverId);
    return e;
}

Result<Evidence> SidecarParser::parseNfo(const QByteArray &bytes)
{
    const QString text = normalize::decodeText(bytes);
    if (text.trimmed().startsWith(u'<'))
        return parseXmlNfo(text);

    Evidence e = makeEvidence(EvidenceKind::Nfo, u"book.nfo"_s);
    static const QRegularExpression keyValue(
        uR"(^\s*([A-Za-z][A-Za-z '’]{1,30}?)\s*[:=]\s*(.+)$)"_s);
    static const QRegularExpression heading(
        uR"(^\s*(?:(?:book\s+)?description|publisher'?s summary|synopsis|overview|summary)\s*:?\s*$)"_s,
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression underline(uR"(^\s*[=\-_*~]{3,}\s*$)"_s);

    QStringList lines = text.split(u'\n');
    for (QString &line : lines) {
        if (line.endsWith(u'\r'))
            line.chop(1);
    }
    int recognised = 0;
    SeriesMembership series;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (heading.match(lines.at(i)).hasMatch()) {
            qsizetype j = i + 1;
            while (j < lines.size() && underline.match(lines.at(j)).hasMatch())
                ++j;
            QStringList paragraphs;
            QStringList paragraph;
            for (; j < lines.size(); ++j) {
                const QString line = lines.at(j).trimmed();
                // A non-empty line followed by an underline starts the next section.
                if (!line.isEmpty() && j + 1 < lines.size()
                    && underline.match(lines.at(j + 1)).hasMatch())
                    break;
                if (line.isEmpty()) {
                    if (!paragraph.isEmpty())
                        paragraphs.append(paragraph.join(u' '));
                    paragraph.clear();
                } else {
                    paragraph.append(line);
                }
            }
            if (!paragraph.isEmpty())
                paragraphs.append(paragraph.join(u' '));
            if (!paragraphs.isEmpty()) {
                e.description = paragraphs.join(u"\n\n"_s);
                ++recognised;
            }
            i = j - 1;
            continue;
        }
        const auto m = keyValue.match(lines.at(i));
        if (!m.hasMatch())
            continue;
        addRaw(e, m.captured(1).trimmed(), m.captured(2));
        if (applyNfoKey(e, nfoKey(m.captured(1)), m.captured(2), series))
            ++recognised;
    }
    if (recognised < MinNfoKeys)
        return parseError(u"NFO has too few recognised keys"_s);
    if (!series.name.isEmpty())
        e.series.append(series);
    return e;
}

Result<Evidence> SidecarParser::parseDescTxt(const QByteArray &bytes)
{
    const QString text = normalize::decodeText(bytes).trimmed();
    if (text.isEmpty())
        return parseError(u"desc.txt is empty"_s);
    Evidence e = makeEvidence(EvidenceKind::DescTxt, u"desc.txt"_s);
    e.description = text;
    return e;
}

Result<Evidence> SidecarParser::parseReaderTxt(const QByteArray &bytes)
{
    const QString text = normalize::decodeText(bytes);
    for (const QString &line : text.split(u'\n')) {
        if (line.trimmed().isEmpty())
            continue;
        Evidence e = makeEvidence(EvidenceKind::ReaderTxt, u"reader.txt"_s);
        e.narrators = normalize::peopleNames({line});
        if (e.narrators.isEmpty())
            break;
        return e;
    }
    return parseError(u"reader.txt names nobody"_s);
}

Result<Evidence> SidecarParser::parseCue(const QByteArray &bytes, qint64 durationMs)
{
    Evidence e = makeEvidence(EvidenceKind::CueSheet, u"cue"_s);
    static const QRegularExpression command(uR"(^\s*(\S+)\s*(.*?)\s*$)"_s);
    QList<Chapter> chapters;
    int files = 0;
    bool inTrack = false;
    for (QString line : normalize::decodeText(bytes).split(u'\n')) {
        if (line.endsWith(u'\r'))
            line.chop(1);
        const auto m = command.match(line);
        if (!m.hasMatch())
            continue;
        const QString keyword = m.captured(1).toUpper();
        const QString rest = m.captured(2);
        if (keyword == u"REM"_s) {
            const QString sub = rest.section(u' ', 0, 0).toUpper();
            const QString value = cueValue(rest.section(u' ', 1));
            if (sub == u"GENRE"_s)
                e.genres += normalize::splitGenres(value);
            else if (sub == u"DATE"_s)
                e.year = normalize::parseYear(value);
            addRaw(e, u"REM "_s + sub, value);
        } else if (keyword == u"PERFORMER"_s) {
            if (!inTrack)
                e.authors += normalize::peopleNames({cueValue(rest)});
            addRaw(e, inTrack ? u"TRACK PERFORMER"_s : u"PERFORMER"_s, cueValue(rest));
        } else if (keyword == u"TITLE"_s) {
            if (inTrack && !chapters.isEmpty())
                chapters.last().title = cueValue(rest);
            else
                e.title = normalize::simplify(cueValue(rest));
        } else if (keyword == u"FILE"_s) {
            const QString name = rest.startsWith(u'"') ? cueValue(rest) : rest.section(u' ', 0, -2);
            e.fileOrder.append(name);
            ++files;
            inTrack = false;
        } else if (keyword == u"TRACK"_s) {
            inTrack = true;
            Chapter c;
            c.startMs = -1;
            c.source = ChapterSource::CueSheet;
            chapters.append(c);
        } else if (keyword == u"INDEX"_s && inTrack && !chapters.isEmpty()) {
            if (rest.section(u' ', 0, 0).toInt() == 1)
                chapters.last().startMs = cueTimeMs(rest.section(u' ', 1, 1));
        }
    }
    if (files == 0 && chapters.isEmpty())
        return parseError(u"Not a cue sheet"_s);
    chapters.removeIf([](const Chapter &c) { return c.startMs < 0; });
    if (files <= 1) {
        normalize::finalizeChapters(chapters, durationMs);
        e.chapters = chapters;
    }
    return e;
}

Result<Evidence> SidecarParser::parseFfMetadata(const QByteArray &bytes, qint64 durationMs)
{
    const QString text = normalize::decodeText(bytes);
    if (!text.startsWith(u";FFMETADATA"_s))
        return parseError(u"Missing ;FFMETADATA header"_s);

    // Join lines continued with an escaped newline.
    QStringList logical;
    QString pending;
    bool continuing = false;
    const QStringList physical = text.split(u'\n');
    for (qsizetype i = 1; i < physical.size(); ++i) {
        QString line = physical.at(i);
        if (line.endsWith(u'\r'))
            line.chop(1);
        if (continuing)
            pending += u'\n' + line;
        else
            pending = line;
        continuing = endsWithEscape(pending);
        if (continuing) {
            pending.chop(1);
            continue;
        }
        logical.append(pending);
    }
    if (continuing)
        logical.append(pending);

    enum class Section { Global, Chapter, Stream };
    Section section = Section::Global;
    QList<FfChapter> chapters;
    QMap<QString, QString> global;
    Evidence e = makeEvidence(EvidenceKind::FfMetadata, u"ffmetadata"_s);
    for (const QString &line : std::as_const(logical)) {
        if (line.isEmpty() || line.startsWith(u';') || line.startsWith(u'#'))
            continue;
        if (line == u"[CHAPTER]"_s) {
            section = Section::Chapter;
            chapters.append(FfChapter{});
            continue;
        }
        if (line == u"[STREAM]"_s) {
            section = Section::Stream;
            continue;
        }
        const qsizetype eq = unescapedEquals(line);
        if (eq < 0)
            continue;
        const QString key = ffUnescape(line.left(eq));
        const QString value = ffUnescape(line.mid(eq + 1));
        if (section == Section::Global) {
            global.insert(key.toLower(), value);
            addRaw(e, key, value);
        } else if (section == Section::Chapter) {
            FfChapter &c = chapters.last();
            const QString k = key.toUpper();
            if (k == u"TIMEBASE"_s) {
                c.num = value.section(u'/', 0, 0).toLongLong();
                c.den = value.section(u'/', 1, 1).toLongLong();
            } else if (k == u"START"_s) {
                c.start = value.toLongLong();
            } else if (k == u"END"_s) {
                c.end = value.toLongLong();
            } else if (key.compare(u"title"_s, Qt::CaseInsensitive) == 0) {
                c.title = value.trimmed();
            }
        }
    }

    e.title = normalize::simplify(global.value(u"album"_s, global.value(u"title"_s)));
    e.authors =
        normalize::peopleNames({global.value(u"album_artist"_s, global.value(u"artist"_s))});
    e.narrators = normalize::peopleNames({global.value(u"composer"_s)});
    e.genres = normalize::splitGenres(global.value(u"genre"_s));
    e.year = normalize::parseYear(global.value(u"date"_s));
    e.publisher = normalize::simplify(global.value(u"publisher"_s));
    e.description = global.value(u"description"_s, global.value(u"comment"_s)).trimmed();
    e.language = languageOrRaw(global.value(u"language"_s));

    // Without TIMEBASE the unit is ambiguous: nanoseconds or milliseconds.
    double unitsPerMs = 1.0;
    if (durationMs > 0 && !chapters.isEmpty()) {
        const double lastEnd = double(chapters.last().end);
        if (std::abs(lastEnd / NanosecondsPerMs - double(durationMs))
            < std::abs(lastEnd - double(durationMs)))
            unitsPerMs = NanosecondsPerMs;
    }
    for (const FfChapter &f : std::as_const(chapters)) {
        if (f.start < 0)
            continue;
        Chapter c;
        c.title = f.title;
        c.startMs = ffToMs(f.start, f, unitsPerMs);
        c.endMs = f.end >= 0 ? ffToMs(f.end, f, unitsPerMs) : c.startMs;
        c.source = ChapterSource::CueSheet;
        e.chapters.append(c);
    }
    if (!e.chapters.isEmpty())
        normalize::finalizeChapters(e.chapters, std::max(durationMs, e.chapters.last().endMs));
    return e;
}

Result<Evidence> SidecarParser::parseIaMeta(const QByteArray &bytes)
{
    Evidence e = makeEvidence(EvidenceKind::IaMeta, u"_meta.xml"_s);
    QXmlStreamReader xml(bytes);
    bool sawRoot = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        const QString name = xml.name().toString();
        if (!sawRoot) {
            if (name != u"metadata"_s)
                return parseError(u"Not an Internet Archive _meta.xml"_s);
            sawRoot = true;
            continue;
        }
        const QString value = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        if (value.isEmpty())
            continue;
        addRaw(e, name, value);
        if (name == u"identifier"_s) {
            e.externalIds.insert(QString(externalid::InternetArchive), value);
        } else if (name == u"title"_s) {
            e.title = normalize::simplify(value);
        } else if (name == u"creator"_s) {
            e.authors += normalize::peopleNames({value});
        } else if (name == u"description"_s) {
            e.description = normalize::htmlToPlainText(value);
        } else if (name == u"date"_s) {
            e.year = normalize::parseYear(value);
        } else if (name == u"subject"_s) {
            for (const QString &s : normalize::splitGenres(value)) {
                if (!normalize::isMediaKindGenre(s) && !e.genres.contains(s, Qt::CaseInsensitive))
                    e.genres.append(s);
            }
        } else if (name == u"language"_s) {
            e.language = languageOrRaw(value);
        } else if (name == u"isbn"_s) {
            if (const QString isbn = normalize::isbn(value); !isbn.isEmpty())
                e.externalIds.insert(QString(externalid::Isbn), isbn);
        } else if (name == u"external-identifier"_s) {
            static const QRegularExpression urn(uR"(^urn:(asin|isbn):(.+)$)"_s,
                                                QRegularExpression::CaseInsensitiveOption);
            if (const auto m = urn.match(value); m.hasMatch()) {
                const bool isIsbn = m.captured(1).compare(u"isbn"_s, Qt::CaseInsensitive) == 0;
                const QString id =
                    isIsbn ? normalize::isbn(m.captured(2)) : normalize::asin(m.captured(2));
                if (!id.isEmpty())
                    e.externalIds.insert(QString(isIsbn ? externalid::Isbn : externalid::Asin), id);
            }
        }
    }
    if (xml.hasError() || !sawRoot)
        return parseError(u"Malformed _meta.xml: %1"_s.arg(xml.errorString()));
    return e;
}

Result<IaFileList> SidecarParser::parseIaFiles(const QByteArray &bytes)
{
    IaFileList list;
    QXmlStreamReader xml(bytes);
    bool sawRoot = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (!sawRoot) {
            if (xml.name() != u"files"_s)
                return parseError(u"Not an Internet Archive _files.xml"_s);
            sawRoot = true;
            continue;
        }
        if (xml.name() != u"file"_s) {
            xml.skipCurrentElement();
            continue;
        }
        IaFile f;
        f.name = attribute(xml.attributes(), u"name");
        f.source = attribute(xml.attributes(), u"source");
        while (xml.readNextStartElement()) {
            const QString name = xml.name().toString();
            const QString value = xml.readElementText().trimmed();
            if (name == u"format"_s)
                f.format = value;
            else if (name == u"original"_s)
                f.original = value;
            else if (name == u"md5"_s)
                f.md5 = value.toLower();
            else if (name == u"sha1"_s)
                f.sha1 = value.toLower();
            else if (name == u"size"_s)
                f.sizeBytes = value.toLongLong();
            else if (name == u"length"_s)
                f.lengthMs = qRound64(value.toDouble() * double(MsPerSecond));
            else if (name == u"title"_s)
                f.title = value;
            else if (name == u"album"_s)
                f.album = value;
            else if (name == u"creator"_s || (name == u"artist"_s && f.creator.isEmpty()))
                f.creator = value;
            else if (name == u"genre"_s)
                f.genre = value;
            else if (name == u"track"_s)
                f.track = value.section(u'/', 0, 0).toInt();
        }
        for (const QString &suffix : {u"_meta.xml"_s, u"_files.xml"_s}) {
            if (list.identifier.isEmpty() && f.name.endsWith(suffix))
                list.identifier = f.name.left(f.name.size() - suffix.size());
        }
        if (!f.name.isEmpty())
            list.files.append(f);
    }
    if (xml.hasError() || !sawRoot)
        return parseError(u"Malformed _files.xml: %1"_s.arg(xml.errorString()));
    return list;
}

Evidence SidecarParser::evidenceFromIaFiles(const IaFileList &list)
{
    Evidence e = makeEvidence(EvidenceKind::IaFiles, u"_files.xml"_s);
    if (!list.identifier.isEmpty())
        e.externalIds.insert(QString(externalid::InternetArchive), list.identifier);
    const QList<IaFile> audio = list.originalAudio();
    QMap<QString, int> albums;
    QMap<QString, int> creators;
    for (const IaFile &f : audio) {
        e.fileOrder.append(f.name);
        if (!f.album.isEmpty())
            ++albums[f.album];
        if (!f.creator.isEmpty())
            ++creators[f.creator];
        if (!f.genre.isEmpty() && !normalize::isMediaKindGenre(f.genre)
            && !e.genres.contains(f.genre, Qt::CaseInsensitive))
            e.genres.append(f.genre);
    }
    const auto mostCommon = [](const QMap<QString, int> &counts) {
        QString best;
        int bestCount = 0;
        for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
            if (it.value() > bestCount) {
                best = it.key();
                bestCount = it.value();
            }
        }
        return best;
    };
    e.title = normalize::simplify(mostCommon(albums));
    e.authors = normalize::peopleNames({mostCommon(creators)});
    return e;
}

Result<QList<Chapter>> SidecarParser::parseOverDriveMarkers(const QString &xmlText)
{
    QList<Chapter> chapters;
    QXmlStreamReader xml(xmlText);
    QString name;
    QString time;
    static const QRegularExpression position(uR"(\(\d)"_s);
    static const QRegularExpression continued(uR"([Cc]ontinued)"_s);
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.name() == u"Marker"_s) {
                name.clear();
                time.clear();
            } else if (xml.name() == u"Name"_s) {
                name = xml.readElementText().trimmed();
            } else if (xml.name() == u"Time"_s) {
                time = xml.readElementText().trimmed();
            }
        } else if (xml.isEndElement() && xml.name() == u"Marker"_s) {
            if (name.contains(position) || name.contains(continued))
                continue;
            const qint64 start = normalize::parseClockMs(time);
            if (start < 0)
                continue;
            Chapter c;
            c.title = name;
            c.startMs = start;
            c.endMs = start;
            c.source = ChapterSource::Embedded;
            chapters.append(c);
        }
    }
    if (xml.hasError() && chapters.isEmpty())
        return parseError(u"Malformed OverDrive markers: %1"_s.arg(xml.errorString()));
    normalize::finalizeChapters(chapters, 0);
    return chapters;
}

} // namespace dogear::metadata
