// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/PathParser.h>

#include <dogear/metadata/Normalize.h>

#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

constexpr auto Ci =
    QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;
constexpr double AmbiguousConfidence = 0.8;

QSet<QString> keysOf(const QStringList &names)
{
    QSet<QString> keys;
    for (const QString &name : names)
        keys.insert(normalize::personKey(name));
    return keys;
}

/// Mutable state of one parse, following the P3 steps of the specification.
struct BookSegment {
    QStringList parts;
    bool sequenceFound = false;
    bool yearFound = false;
};

const QRegularExpression &yearPart()
{
    static const QRegularExpression re(uR"(^\(?((?:1[0-9]|20)\d{2})\)?$)"_s);
    return re;
}

const QRegularExpression &seqExplicit()
{
    static const QRegularExpression re(
        uR"(^(?:vol(?:ume)?\.?|book|bk\.?|#)\s*(\d{1,3}(?:\.\d{1,2})?)$)"_s, Ci);
    return re;
}

QString stripIdsNarratorsNoise(QString book, PathInfo &info)
{
    static const QRegularExpression ids(uR"(\s*\[(B0[0-9A-Z]{8}|97[89]\d{10}|\d{9}[\dXx])\])"_s);
    static const QRegularExpression narrator(uR"(\s*\{([^{}]+)\})"_s);
    static const QRegularExpression abridged(uR"(\s*[\(\[](un)?abridged[\)\]])"_s, Ci);
    static const QRegularExpression noise(
        uR"(\s*[\(\[]audio ?book[\)\]]|\s*[\(\[]mp3[\)\]]|\s*[\(\[]librivox[\)\]]|[ _](?:64|128)kb[ _]mp3$|(?:[ _]\d{4})?[ _]librivox$)"_s,
        Ci);

    for (auto m = ids.match(book); m.hasMatch(); m = ids.match(book)) {
        const QString id = m.captured(1);
        if (id.startsWith(u"B0"_s))
            info.asin = id;
        else
            info.isbn = id.toUpper();
        book.remove(m.capturedStart(), m.capturedLength());
    }
    for (auto m = narrator.match(book); m.hasMatch(); m = narrator.match(book)) {
        info.narrators += normalize::peopleNames({m.captured(1)});
        book.remove(m.capturedStart(), m.capturedLength());
    }
    constexpr int MaxPasses = 6;
    for (int pass = 0; pass < MaxPasses; ++pass) {
        const QString before = book;
        if (const auto m = abridged.match(book); m.hasMatch()) {
            info.abridged = m.captured(1).isEmpty();
            book.remove(m.capturedStart(), m.capturedLength());
        }
        book.remove(noise);
        book = book.trimmed();
        if (book == before)
            break;
    }
    return book;
}

void takeAuthorPart(BookSegment &s, PathInfo &info)
{
    if (s.parts.size() < 2)
        return;
    if (!info.authors.isEmpty()) {
        const QStringList named = normalize::peopleNames({s.parts.first()});
        if (keysOf(named) == keysOf(info.authors))
            s.parts.removeFirst();
        else if (normalize::looksLikePerson(s.parts.first()))
            info.ambiguous = true;
        return;
    }
    const bool firstIsPerson = normalize::looksLikePerson(s.parts.first());
    const bool lastIsPerson = normalize::looksLikePerson(s.parts.last());
    if (firstIsPerson) {
        info.authors = normalize::peopleNames({s.parts.takeFirst()});
        info.ambiguous = lastIsPerson;
    } else if (lastIsPerson) {
        info.authors = normalize::peopleNames({s.parts.takeLast()});
    }
}

/// Step h: consume year / sequence / series markers from the left.
void consumeHead(BookSegment &s, PathInfo &info)
{
    static const QRegularExpression seqBare(uR"(^(\d{1,3}(?:\.\d{1,2})?)$)"_s);
    static const QRegularExpression seriesSeq(
        uR"(^\[?(.+?),?\s+(?:(?:vol(?:ume)?\.?|book|bk\.?)\s*|#)(\d{1,3}(?:\.\d{1,2})?)\]?$)"_s,
        Ci);
    static const QRegularExpression seriesPadded(uR"(^\[?(.+?)\s+(0\d{1,2})\]?$)"_s);
    static const QRegularExpression seqGlued(
        uR"(^(?:(vol(?:ume)?\.?|book|bk\.?)\s*)?(\d{1,3}(?:\.\d{1,2})?)\.\s+(.+)$)"_s, Ci);

    bool consumedAny = false;
    bool afterSequence = false;
    while (!s.parts.isEmpty()) {
        const QString head = s.parts.first();
        const bool anotherFollows = s.parts.size() >= 2;
        if (anotherFollows && !s.yearFound && (!consumedAny || afterSequence)) {
            if (const auto m = yearPart().match(head); m.hasMatch()) {
                info.year = m.captured(1).toInt();
                s.yearFound = true;
                s.parts.removeFirst();
                consumedAny = true;
                afterSequence = false;
                continue;
            }
        }
        if (anotherFollows && !s.sequenceFound) {
            if (const auto m = seqExplicit().match(head); m.hasMatch()) {
                info.sequence = m.captured(1);
                s.sequenceFound = true;
                s.parts.removeFirst();
                consumedAny = afterSequence = true;
                continue;
            }
            if (const auto m = seqBare.match(head); m.hasMatch()) {
                // A bare number is a sequence only within a known series; else a sort prefix.
                s.sequenceFound = !info.series.isEmpty();
                if (s.sequenceFound)
                    info.sequence = m.captured(1);
                s.parts.removeFirst();
                consumedAny = true;
                afterSequence = s.sequenceFound;
                continue;
            }
            auto m = seriesSeq.match(head);
            if (!m.hasMatch())
                m = seriesPadded.match(head);
            if (m.hasMatch()) {
                if (info.series.isEmpty())
                    info.series = m.captured(1).trimmed();
                info.sequence = m.captured(2);
                s.sequenceFound = true;
                s.parts.removeFirst();
                consumedAny = afterSequence = true;
                continue;
            }
        }
        if (!s.sequenceFound) {
            if (const auto m = seqGlued.match(head); m.hasMatch()) {
                if (!m.captured(1).isEmpty() || !info.series.isEmpty()) {
                    info.sequence = m.captured(2);
                    s.sequenceFound = true;
                }
                s.parts.first() = m.captured(3).trimmed();
            }
        }
        break;
    }
}

/// Step i: a trailing explicit sequence, then a trailing year.
void consumeTail(BookSegment &s, PathInfo &info)
{
    if (s.parts.size() >= 2 && !s.sequenceFound) {
        if (const auto m = seqExplicit().match(s.parts.last()); m.hasMatch()) {
            info.sequence = m.captured(1);
            s.sequenceFound = true;
            s.parts.removeLast();
        }
    }
    if (s.parts.size() >= 2 && !s.yearFound) {
        if (const auto m = yearPart().match(s.parts.last()); m.hasMatch()) {
            info.year = m.captured(1).toInt();
            s.yearFound = true;
            s.parts.removeLast();
        }
    }
}

/// Step k: patterns inside the remaining title.
void parseTitlePatterns(const BookSegment &s, PathInfo &info)
{
    static const QRegularExpression parenSeries(
        uR"(^(.+?)\s*\(([^()]+?),?\s+(?:(?:vol(?:ume)?\.?|book|bk\.?)\s*|#)(\d{1,3}(?:\.\d{1,2})?)\)$)"_s,
        Ci);
    static const QRegularExpression parenAny(uR"(^(.+?)\s*\(([^()]+)\)$)"_s);
    static const QRegularExpression by(uR"(^(.+)\s+by\s+(.+)$)"_s, Ci);

    if (info.series.isEmpty() && !s.sequenceFound) {
        if (const auto m = parenSeries.match(info.title); m.hasMatch()) {
            info.title = m.captured(1).trimmed();
            info.series = m.captured(2).trimmed();
            info.sequence = m.captured(3);
        }
    }
    if (info.authors.isEmpty()) {
        for (const QRegularExpression *re : {&parenAny, &by}) {
            const auto m = re->match(info.title);
            if (m.hasMatch() && normalize::looksLikePerson(m.captured(2))) {
                info.title = m.captured(1).trimmed();
                info.authors = normalize::peopleNames({m.captured(2)});
                break;
            }
        }
    }
}

} // namespace

PathInfo PathParser::parse(const QString &relativePath)
{
    PathInfo info;
    QStringList segments =
        QString(relativePath).replace(u'\\', u'/').split(u'/', Qt::SkipEmptyParts);
    if (segments.isEmpty())
        return info;

    // P0: the book segment.
    static const QRegularExpression extension(
        uR"(\.(?:tar\.(?:gz|bz2|xz|zst)|tgz|mp3|m4b|m4a|aac|flac|ogg|oga|opus|wma|wav|mka|aiff?|ape|wv|mp4|zip|rar|7z|tar)$)"_s,
        Ci);
    segments.last().remove(extension);
    if (segments.size() > 1) {
        if (const int disc = discNumber(segments.last()); disc > 0) {
            info.discNumber = disc;
            segments.removeLast();
        }
    }
    QString book = segments.takeLast();

    // P1 + P2: ancestors give author and series.
    QStringList ancestors;
    for (const QString &segment : std::as_const(segments)) {
        if (!isGenericContainer(segment))
            ancestors.append(segment);
    }
    QString layoutAuthor;
    if (ancestors.size() == 1) {
        layoutAuthor = ancestors.first();
    } else if (ancestors.size() >= 2) {
        layoutAuthor = ancestors.at(ancestors.size() - 2);
        info.series = ancestors.last().trimmed();
        info.seriesFromLayout = true;
    }
    if (!layoutAuthor.isEmpty()) {
        info.authors = normalize::peopleNames({layoutAuthor});
        info.authorFromLayout = !info.authors.isEmpty();
    }

    // P3 a–e.
    if (!book.contains(u' '))
        book.replace(u'_', u' ');
    book = stripIdsNarratorsNoise(book.simplified(), info);
    static const QRegularExpression yearTrail(uR"(\s*[\(\[]((?:1[0-9]|20)\d{2})[\)\]]\s*$)"_s);
    BookSegment s;
    if (const auto m = yearTrail.match(book); m.hasMatch()) {
        info.year = m.captured(1).toInt();
        s.yearFound = true;
        book.truncate(m.capturedStart());
    }

    // f–j.
    for (const QString &part : book.split(u" - "_s)) {
        if (!part.trimmed().isEmpty())
            s.parts.append(part.trimmed());
    }
    takeAuthorPart(s, info);
    consumeHead(s, info);
    consumeTail(s, info);
    if (!s.parts.isEmpty()) {
        info.title = s.parts.takeFirst();
        info.subtitle = s.parts.join(u" - "_s);
    }
    parseTitlePatterns(s, info);
    info.sequence = normalize::normalizeSequence(info.sequence);
    return info;
}

QList<Evidence> PathParser::toEvidence(const PathInfo &info, const QString &locator)
{
    Evidence layout = makeEvidence(EvidenceKind::PathLayout, locator);
    Evidence pattern = makeEvidence(EvidenceKind::PathPattern, locator);
    (info.authorFromLayout ? layout : pattern).authors = info.authors;
    if (!info.series.isEmpty() || !info.sequence.isEmpty()) {
        SeriesMembership membership;
        membership.name = info.series;
        membership.sequence = info.sequence;
        (info.seriesFromLayout ? layout : pattern).series = {membership};
    }
    pattern.title = info.title;
    pattern.subtitle = info.subtitle;
    pattern.year = info.year;
    pattern.narrators = info.narrators;
    if (!info.asin.isEmpty())
        pattern.externalIds.insert(QString(externalid::Asin), info.asin);
    if (!info.isbn.isEmpty())
        pattern.externalIds.insert(QString(externalid::Isbn), info.isbn);
    if (info.abridged)
        pattern.abridged = true;
    if (info.ambiguous)
        (info.authorFromLayout ? layout : pattern).confidence = AmbiguousConfidence;

    QList<Evidence> out;
    if (!layout.authors.isEmpty() || !layout.series.isEmpty())
        out.append(layout);
    out.append(pattern);
    return out;
}

int PathParser::discNumber(const QString &segment)
{
    static const QRegularExpression disc(uR"(^(?:cd|dis[ck])\s*0*(\d{1,3})$)"_s, Ci);
    const auto m = disc.match(segment.trimmed());
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

bool PathParser::isGenericContainer(const QString &segment)
{
    static const QStringList generic{
        u"audiobooks"_s, u"audiobook"_s, u"audio books"_s,  u"books"_s,       u"library"_s,
        u"media"_s,      u"music"_s,     u"downloads"_s,    u"incoming"_s,    u"unsorted"_s,
        u"new"_s,        u"misc"_s,      u"fiction"_s,      u"non-fiction"_s, u"nonfiction"_s,
        u"hörbücher"_s,  u"hörbuch"_s,   u"livres audio"_s, u"audiolibros"_s, u"librivox"_s,
    };
    const QString s = normalize::simplify(segment).toCaseFolded();
    static const QRegularExpression single(uR"(^(?:\p{L}|#)$)"_s);
    return generic.contains(s) || single.match(s).hasMatch();
}

} // namespace dogear::metadata
