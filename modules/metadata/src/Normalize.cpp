// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/Normalize.h>

#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::metadata::normalize {

namespace {

constexpr auto Ci =
    QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

constexpr int MaxRomanValue = 100;
constexpr int Isbn10Length = 10;
constexpr int Isbn13Length = 13;
constexpr int Isbn10Modulus = 11;

const QStringList &numberWords()
{
    static const QStringList words{
        u"one"_s,     u"two"_s,       u"three"_s,    u"four"_s,     u"five"_s,
        u"six"_s,     u"seven"_s,     u"eight"_s,    u"nine"_s,     u"ten"_s,
        u"eleven"_s,  u"twelve"_s,    u"thirteen"_s, u"fourteen"_s, u"fifteen"_s,
        u"sixteen"_s, u"seventeen"_s, u"eighteen"_s, u"nineteen"_s, u"twenty"_s,
    };
    return words;
}

const QStringList &nameParticles()
{
    static const QStringList particles{u"de"_s, u"del"_s, u"della"_s, u"di"_s,  u"da"_s,
                                       u"du"_s, u"van"_s, u"von"_s,   u"der"_s, u"den"_s,
                                       u"le"_s, u"la"_s,  u"dos"_s,   u"das"_s, u"ter"_s};
    return particles;
}

QString romanNumeral(int value)
{
    static const std::pair<int, QLatin1StringView> table[] = {
        {100, "C"_L1}, {90, "XC"_L1}, {50, "L"_L1}, {40, "XL"_L1}, {10, "X"_L1},
        {9, "IX"_L1},  {5, "V"_L1},   {4, "IV"_L1}, {1, "I"_L1},
    };
    QString out;
    for (const auto &[number, letters] : table) {
        while (value >= number) {
            out += letters;
            value -= number;
        }
    }
    return out;
}

int romanValue(const QString &text)
{
    const QString upper = text.toUpper();
    for (int value = 1; value <= MaxRomanValue; ++value) {
        if (romanNumeral(value) == upper)
            return value;
    }
    return 0;
}

QString stripZeros(const QString &integer)
{
    QString out = integer;
    while (out.size() > 1 && out.startsWith(u'0'))
        out.remove(0, 1);
    return out;
}

/// A numeric sequence in canonical form, or empty when @p text is not one.
QString numericSequence(const QString &text)
{
    const QString t = text.trimmed();
    static const QRegularExpression decimal(uR"(^(\d+)(?:[.,](\d+))?$)"_s);
    if (const auto m = decimal.match(t); m.hasMatch()) {
        QString fraction = m.captured(2);
        while (fraction.endsWith(u'0'))
            fraction.chop(1);
        const QString integer = stripZeros(m.captured(1));
        return fraction.isEmpty() ? integer : integer + u'.' + fraction;
    }
    static const QRegularExpression range(uR"(^(\d+)\s*-\s*(\d+)$)"_s);
    if (const auto m = range.match(t); m.hasMatch())
        return stripZeros(m.captured(1)) + u'-' + stripZeros(m.captured(2));
    if (const int roman = romanValue(t); roman > 0)
        return QString::number(roman);
    const qsizetype word = numberWords().indexOf(t.toCaseFolded());
    if (word >= 0)
        return QString::number(word + 1);
    return {};
}

QString stripDiacritics(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() != QChar::Mark_NonSpacing)
            out.append(c);
    }
    return out;
}

bool isSurnameLike(const QString &chunk)
{
    const QStringList tokens = chunk.split(u' ', Qt::SkipEmptyParts);
    if (std::any_of(chunk.cbegin(), chunk.cend(), [](QChar c) { return c.isDigit(); }))
        return false;
    if (tokens.size() == 1)
        return true;
    return tokens.size() == 2 && nameParticles().contains(tokens.first().toCaseFolded());
}

bool isNameSuffix(const QString &text)
{
    static const QStringList suffixes{u"jr"_s,  u"jr."_s, u"sr"_s,  u"sr."_s,  u"ii"_s,
                                      u"iii"_s, u"iv"_s,  u"phd"_s, u"ph.d."_s};
    return suffixes.contains(text.trimmed().toCaseFolded());
}

std::optional<ContributorRole> roleFromWord(const QString &word)
{
    const QString w = word.toCaseFolded();
    if (w == u"narrator"_s || w == u"reader"_s || w == u"read by"_s)
        return ContributorRole::Narrator;
    if (w.startsWith(u"translat"_s))
        return ContributorRole::Translator;
    if (w == u"editor"_s)
        return ContributorRole::Editor;
    if (w == u"author"_s)
        return ContributorRole::Author;
    return ContributorRole::Other;
}

QString decodeEntity(const QString &name, const QString &whole)
{
    if (name.startsWith(u'#')) {
        bool ok = false;
        const bool hex = name.size() > 1 && (name.at(1) == u'x' || name.at(1) == u'X');
        const uint code = hex ? name.mid(2).toUInt(&ok, 16) : name.mid(1).toUInt(&ok, 10);
        if (ok && code > 0 && code <= 0x10FFFF) {
            const char32_t ch = code;
            return QString::fromUcs4(&ch, 1);
        }
        return whole;
    }
    static const QHash<QString, QString> named{
        {u"amp"_s, u"&"_s},   {u"lt"_s, u"<"_s},    {u"gt"_s, u">"_s},     {u"quot"_s, u"\""_s},
        {u"apos"_s, u"'"_s},  {u"nbsp"_s, u" "_s},  {u"ndash"_s, u"–"_s},  {u"mdash"_s, u"—"_s},
        {u"rsquo"_s, u"’"_s}, {u"lsquo"_s, u"‘"_s}, {u"hellip"_s, u"…"_s},
    };
    return named.value(name, whole);
}

} // namespace

QString simplify(const QString &text)
{
    return text.normalized(QString::NormalizationForm_KC).simplified();
}

bool isPlaceholder(const QString &value)
{
    const QString v = simplify(value).toCaseFolded();
    if (v.isEmpty())
        return true;
    static const QStringList words{
        u"unknown"_s,
        u"unknown artist"_s,
        u"unknown album"_s,
        u"unknown title"_s,
        u"various"_s,
        u"various artists"_s,
        u"va"_s,
        u"title"_s,
        u"artist"_s,
        u"album"_s,
        u"untitled"_s,
        u"<unknown>"_s,
        u"n/a"_s,
        u"none"_s,
        u"null"_s,
        u"[unknown]"_s,
    };
    if (words.contains(v))
        return true;
    static const QRegularExpression track(uR"(^(?:audio\s*)?track\s*\d+$)"_s, Ci);
    return track.match(v).hasMatch();
}

bool isProducerName(const QString &value)
{
    static const QStringList producers{
        u"librivox"_s,
        u"librivox.org"_s,
        u"audible"_s,
        u"audible studios"_s,
        u"recorded books"_s,
        u"bbc audio"_s,
        u"bbc"_s,
        u"blackstone audio"_s,
        u"brilliance audio"_s,
        u"tantor audio"_s,
        u"naxos audiobooks"_s,
        u"penguin audio"_s,
        u"harperaudio"_s,
        u"macmillan audio"_s,
        u"random house audio"_s,
        u"podium publishing"_s,
        u"internet archive"_s,
    };
    return producers.contains(simplify(value).toCaseFolded());
}

CleanTitle cleanTitle(const QString &raw)
{
    CleanTitle out;
    QString s = simplify(raw);
    if (!s.contains(u' ') && s.contains(u'_'))
        s = simplify(QString(s).replace(u'_', u' '));

    static const QRegularExpression extension(
        uR"(\.(?:mp3|m4b|m4a|aac|flac|ogg|oga|opus|wma|wav|mka|aiff?|ape|wv|zip|rar|7z)$)"_s, Ci);
    static const QRegularExpression unabridged(
        uR"(\s*(?:[(\[]\s*unabridged(?:\s+edition)?\s*[)\]]|[-–:]\s*unabridged\s*$))"_s, Ci);
    static const QRegularExpression abridged(uR"(\s*[(\[]\s*abridged(?:\s+edition)?\s*[)\]])"_s,
                                             Ci);
    static const QRegularExpression edition(
        uR"(\s*[(\[]\s*((?:dramati[sz]ed|dramatic reading|full[- ]cast)(?:\s+(?:edition|version|recording))?|version\s+\d+)\s*[)\]])"_s,
        Ci);
    static const QRegularExpression noise(
        uR"(\s*[(\[]\s*(?:librivox(?:\.org)?|audio\s?book|mp3(?:\s+cd)?|m4b)\s*[)\]]|\s*[-–]\s*librivox\s*$|[\s_-]+\d{2,3}\s?kb(?:ps)?(?:[\s_]mp3)?\s*$|(?:[\s_]\d{4})?[\s_-]+librivox\s*$)"_s,
        Ci);
    static const QRegularExpression disc(
        uR"(\s*[(\[]?\s*(?:[-–,]\s*)?(?:disc|disk|cd)\s*\d{1,3}(?:\s*(?:of|/)\s*\d{1,3})?\s*[)\]]?\s*$)"_s,
        Ci);
    static const QRegularExpression partOf(
        uR"(\s*[(\[]?\s*(?:[-–,]\s*)?part\s+\d{1,3}\s+of\s+\d{1,3}\s*[)\]]?\s*$)"_s, Ci);
    static const QRegularExpression trailing(uR"([\s\-–:;,]+$)"_s);

    s.remove(extension);
    constexpr int MaxPasses = 8;
    for (int pass = 0; pass < MaxPasses; ++pass) {
        const QString before = s;
        if (s.contains(unabridged)) {
            out.unabridged = true;
            s.remove(unabridged);
        }
        if (s.contains(abridged)) {
            out.abridged = true;
            s.remove(abridged);
        }
        if (const auto m = edition.match(s); m.hasMatch()) {
            out.editionNote = m.captured(1);
            s.remove(m.capturedStart(), m.capturedLength());
        }
        s.remove(noise);
        const QString withoutDisc = QString(s).remove(disc);
        if (!withoutDisc.trimmed().isEmpty())
            s = withoutDisc;
        s.remove(partOf);
        s.remove(trailing);
        s = s.trimmed();
        if (s == before)
            break;
    }
    if (s.isEmpty())
        s = simplify(raw);

    static const QRegularExpression parenSeries(
        uR"(^(.+?)\s*\(([^()]+?),?\s+(?:(?:vol(?:ume)?\.?|book|bk\.?)\s*|#\s*)(\d{1,3}(?:\.\d{1,2})?)\)$)"_s,
        Ci);
    if (const auto m = parenSeries.match(s); m.hasMatch()) {
        out.title = m.captured(1).trimmed();
        out.series = m.captured(2).trimmed();
        out.sequence = numericSequence(m.captured(3));
        return out;
    }
    out.title = s;
    return out;
}

QString titleKey(const QString &title)
{
    QString s = stripDiacritics(cleanTitle(title).title).toCaseFolded();
    s.replace(u'&', u" and "_s);
    s.remove(u'\'');
    s.remove(QChar(0x2019));
    for (QChar &c : s) {
        if (!c.isLetterOrNumber())
            c = u' ';
    }
    s = s.simplified();
    static const QRegularExpression article(uR"(^(?:the|a|an) )"_s);
    s.remove(article);
    return s;
}

QList<PersonName> splitPeople(const QString &raw)
{
    QList<PersonName> out;
    QString s = raw;
    s.replace(QChar(0), u';');
    s = simplify(s);
    if (isPlaceholder(s))
        return out;

    static const QRegularExpression separators(
        uR"(\s*;\s*|\s+&\s+|\s+(?:and|und|et|with)\s+|\s*/\s*)"_s, Ci);
    static const QRegularExpression roleSuffix(
        uR"(\s*(?:[(\[]\s*(narrator|reader|read by|translator|translated by|editor|illustrator|author|introduction|foreword)\s*[)\]]|\s+-\s+(narrator|translator|editor|introduction))\s*$)"_s,
        Ci);

    QSet<QString> seen;
    const auto add = [&](const QString &candidate, std::optional<ContributorRole> role) {
        const QString name = candidate.trimmed();
        if (name.isEmpty() || isPlaceholder(name))
            return;
        const QString key = personKey(name);
        if (key.isEmpty() || seen.contains(key))
            return;
        seen.insert(key);
        out.append(PersonName{name, sortNameFor(name), role});
    };

    for (QString piece : s.split(separators, Qt::SkipEmptyParts)) {
        std::optional<ContributorRole> role;
        if (const auto m = roleSuffix.match(piece); m.hasMatch()) {
            role = roleFromWord(m.captured(1).isEmpty() ? m.captured(2) : m.captured(1));
            piece.truncate(m.capturedStart());
        }
        if (!piece.contains(u',')) {
            add(piece, role);
            continue;
        }
        QStringList chunks;
        for (const QString &chunk : piece.split(u',')) {
            if (!chunk.trimmed().isEmpty())
                chunks.append(chunk.trimmed());
        }
        if (chunks.size() == 2 && isNameSuffix(chunks.at(1))) {
            add(chunks.at(0) + u", "_s + chunks.at(1), role);
        } else if (chunks.size() == 2 && isSurnameLike(chunks.at(0))) {
            add(chunks.at(1) + u' ' + chunks.at(0), role);
        } else {
            for (const QString &chunk : std::as_const(chunks))
                add(chunk, role);
        }
    }
    return out;
}

QStringList peopleNames(const QStringList &values)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString &value : values) {
        for (const PersonName &person : splitPeople(value)) {
            const QString key = personKey(person.name);
            if (!seen.contains(key)) {
                seen.insert(key);
                out.append(person.name);
            }
        }
    }
    return out;
}

QString personKey(const QString &name)
{
    QString s = stripDiacritics(name).toCaseFolded();
    s.remove(u'.');
    for (QChar &c : s) {
        if (!c.isLetterOrNumber())
            c = u' ';
    }
    static const QStringList honorifics{u"sir"_s, u"dr"_s, u"mr"_s, u"mrs"_s, u"ms"_s, u"prof"_s,
                                        u"jr"_s,  u"sr"_s, u"ii"_s, u"iii"_s, u"iv"_s};
    QStringList kept;
    QString initials;
    for (const QString &token : s.split(u' ', Qt::SkipEmptyParts)) {
        if (honorifics.contains(token))
            continue;
        if (token.size() == 1) {
            initials += token;
            continue;
        }
        if (!initials.isEmpty()) {
            kept.append(initials);
            initials.clear();
        }
        kept.append(token);
    }
    if (!initials.isEmpty())
        kept.append(initials);
    return kept.join(u' ');
}

QString sortNameFor(const QString &name)
{
    const QString simple = simplify(name);
    QStringList tokens = simple.split(u' ', Qt::SkipEmptyParts);
    QString suffix;
    if (tokens.size() > 2 && isNameSuffix(tokens.last())) {
        suffix = tokens.takeLast();
        if (tokens.last().endsWith(u','))
            tokens.last().chop(1);
    }
    if (tokens.size() < 2)
        return simple;
    qsizetype surnameStart = tokens.size() - 1;
    while (surnameStart > 1 && nameParticles().contains(tokens.at(surnameStart - 1).toCaseFolded())
           && tokens.at(surnameStart - 1).at(0).isUpper()) {
        --surnameStart;
    }
    QString out =
        tokens.mid(surnameStart).join(u' ') + u", "_s + tokens.mid(0, surnameStart).join(u' ');
    if (!suffix.isEmpty())
        out += u", "_s + suffix;
    return out;
}

bool looksLikePerson(const QString &text)
{
    QString s = simplify(text);
    if (s.count(u',') == 1) {
        const QStringList parts = s.split(u',');
        s = QString(parts.at(1).trimmed() + u' ' + parts.at(0).trimmed()).trimmed();
    }
    static const QRegularExpression andSplit(uR"(\s+(?:and|&)\s+)"_s, Ci);
    const QStringList pieces = s.split(andSplit, Qt::SkipEmptyParts);
    if (pieces.isEmpty())
        return false;

    static const QStringList articles{u"the"_s, u"a"_s,  u"an"_s,  u"der"_s, u"die"_s, u"das"_s,
                                      u"le"_s,  u"la"_s, u"les"_s, u"el"_s,  u"los"_s, u"il"_s};
    static const QStringList banned{u"book"_s,    u"vol"_s,        u"volume"_s,   u"part"_s,
                                    u"series"_s,  u"chapter"_s,    u"disc"_s,     u"disk"_s,
                                    u"cd"_s,      u"unabridged"_s, u"abridged"_s, u"audiobook"_s,
                                    u"edition"_s, u"collection"_s, u"novel"_s,    u"stories"_s};
    static const QStringList particles{u"de"_s, u"del"_s, u"della"_s, u"di"_s,  u"da"_s,
                                       u"du"_s, u"van"_s, u"von"_s,   u"der"_s, u"den"_s,
                                       u"le"_s, u"la"_s,  u"of"_s};
    static const QRegularExpression initial(uR"(^(?:\p{Lu}\.){1,3}$|^\p{Lu}\.?$)"_s);
    constexpr int MinTokens = 2;
    constexpr int MaxTokens = 5;

    for (const QString &piece : pieces) {
        const QStringList tokens = piece.split(u' ', Qt::SkipEmptyParts);
        if (tokens.size() < MinTokens || tokens.size() > MaxTokens)
            return false;
        if (articles.contains(tokens.first().toCaseFolded()))
            return false;
        int named = 0;
        for (const QString &token : tokens) {
            if (std::any_of(token.cbegin(), token.cend(), [](QChar c) { return c.isDigit(); }))
                return false;
            QString bare = token.toCaseFolded();
            bare.remove(u'.');
            bare.remove(u',');
            if (banned.contains(bare))
                return false;
            if (initial.match(token).hasMatch()) {
                ++named;
            } else if (particles.contains(token)) {
                continue;
            } else if (token.at(0).isUpper()) {
                ++named;
            } else {
                return false;
            }
        }
        if (named < MinTokens)
            return false;
    }
    return true;
}

std::optional<SeriesParse> parseSeries(const QString &text)
{
    const QString s = simplify(text);
    if (s.isEmpty())
        return std::nullopt;

    const QString n =
        uR"((\d+\s*-\s*\d+|\d{1,3}(?:\.\d{1,2})?|[ivxlc]{1,7}|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty))"_s;
    // Order matters: the more specific shapes first (research §6.4).
    static const QRegularExpression withTitle(
        uR"(^(.+?)\s*\((.+?),?\s+(?:book\s*|bk\.?\s*|vol(?:ume)?\.?\s*|#\s*))"_s + n + uR"(\)$)"_s,
        Ci);
    static const QRegularExpression paddedWithTitle(uR"(^(.+?)\s+(0\d{1,2})\s+-\s+(.+)$)"_s, Ci);
    static const QRegularExpression bookOf(
        uR"(^(?:book|volume)\s+)"_s + n + uR"(\s+(?:of|in)\s+(?:the\s+)?(.+?)(?:\s+series)?$)"_s,
        Ci);
    static const QRegularExpression separated(
        uR"(^(.+?)\s*[;:,-]\s*(?:book|volume)\s+)"_s + n + uR"((?:\s+of\s+\d+)?$)"_s, Ci);
    static const QRegularExpression hash(uR"(^(.+?)\s*#\s*)"_s + n + uR"($)"_s, Ci);
    static const QRegularExpression marker(
        uR"(^(.+?),?\s+(?:book|bk\.?|vol(?:ume)?\.?|part|no\.?)\s*)"_s + n + uR"($)"_s, Ci);

    const auto clean = [](QString series) {
        static const QRegularExpression edge(uR"(^[\s\[(]+|[\s,;:\-\])]+$)"_s);
        return series.remove(edge);
    };
    const auto make = [&](const QString &series, const QString &sequence,
                          const QString &title) -> std::optional<SeriesParse> {
        const QString seq = numericSequence(sequence);
        const QString name = clean(series);
        if (seq.isEmpty() || name.isEmpty())
            return std::nullopt;
        return SeriesParse{name, seq, title.trimmed()};
    };

    if (const auto m = withTitle.match(s); m.hasMatch()) {
        if (auto r = make(m.captured(2), m.captured(3), m.captured(1)))
            return r;
    }
    if (const auto m = paddedWithTitle.match(s); m.hasMatch()) {
        if (auto r = make(m.captured(1), m.captured(2), m.captured(3)))
            return r;
    }
    if (const auto m = bookOf.match(s); m.hasMatch()) {
        if (auto r = make(m.captured(2), m.captured(1), {}))
            return r;
    }
    for (const QRegularExpression *re : {&separated, &hash, &marker}) {
        if (const auto m = re->match(s); m.hasMatch()) {
            if (auto r = make(m.captured(1), m.captured(2), {}))
                return r;
        }
    }
    return std::nullopt;
}

QString normalizeSequence(const QString &sequence)
{
    const QString numeric = numericSequence(sequence);
    return numeric.isEmpty() ? sequence.trimmed() : numeric;
}

int parseYear(const QString &date)
{
    static const QRegularExpression year(uR"((?<!\d)(1\d{3}|20\d{2})(?!\d))"_s);
    const auto m = year.match(date);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

QString languageCode(const QString &value)
{
    const QString v = value.trimmed();
    if (v.isEmpty())
        return {};
    const auto codeFor = [](QLocale::Language language) {
        QString code = QLocale::languageToCode(language, QLocale::ISO639Part1);
        return code.isEmpty() ? QLocale::languageToCode(language) : code;
    };
    static const QRegularExpression code(uR"(^([A-Za-z]{2,3})(?:[-_]([A-Za-z]{2}|\d{3}))?$)"_s);
    if (const auto m = code.match(v); m.hasMatch()) {
        const QLocale::Language language = QLocale::codeToLanguage(m.captured(1).toLower());
        if (language != QLocale::AnyLanguage) {
            QString out = codeFor(language);
            if (!m.captured(2).isEmpty())
                out += u'-' + m.captured(2).toUpper();
            return out;
        }
    }
    const QString folded = v.toCaseFolded();
    for (int i = QLocale::AnyLanguage + 1; i <= QLocale::LastLanguage; ++i) {
        const auto language = static_cast<QLocale::Language>(i);
        if (QLocale::languageToString(language).toCaseFolded() == folded)
            return codeFor(language);
    }
    return {};
}

QString isbn(const QString &raw)
{
    QString s = raw.toUpper();
    static const QRegularExpression prefix(uR"(^\s*(?:URN:)?ISBN(?:-1[03])?:?)"_s);
    s.remove(prefix);
    s.remove(u' ');
    s.remove(u'-');
    static const QRegularExpression shape(uR"(^(?:\d{9}[\dX]|97[89]\d{10})$)"_s);
    if (!shape.match(s).hasMatch())
        return {};
    int sum = 0;
    if (s.size() == Isbn13Length) {
        for (int i = 0; i < Isbn13Length; ++i)
            sum += s.at(i).digitValue() * (i % 2 == 0 ? 1 : 3);
        return sum % 10 == 0 ? s : QString();
    }
    for (int i = 0; i < Isbn10Length; ++i) {
        const int digit = s.at(i) == u'X' ? 10 : s.at(i).digitValue();
        sum += digit * (Isbn10Length - i);
    }
    return sum % Isbn10Modulus == 0 ? s : QString();
}

QString asin(const QString &raw)
{
    const QString s = raw.trimmed().toUpper();
    static const QRegularExpression shape(uR"(^(?:B0[0-9A-Z]{8}|\d{9}[\dX])$)"_s);
    return shape.match(s).hasMatch() ? s : QString();
}

QStringList splitGenres(const QString &raw, bool splitOnComma)
{
    static const QRegularExpression separators(uR"(\s*(?://|/|;)\s*)"_s);
    static const QRegularExpression separatorsWithComma(uR"(\s*(?://|/|;|,)\s*)"_s);
    QString s = raw;
    s.replace(QChar(0), u';');
    QStringList out;
    QSet<QString> seen;
    for (const QString &part :
         s.split(splitOnComma ? separatorsWithComma : separators, Qt::SkipEmptyParts)) {
        const QString genre = simplify(part);
        const QString key = genre.toCaseFolded();
        if (genre.isEmpty() || isPlaceholder(genre) || seen.contains(key))
            continue;
        seen.insert(key);
        out.append(genre);
    }
    return out;
}

bool isMediaKindGenre(const QString &genre)
{
    static const QStringList kinds{u"audiobook"_s,      u"audiobooks"_s, u"audio book"_s,
                                   u"audio books"_s,    u"speech"_s,     u"spoken word"_s,
                                   u"spoken & audio"_s, u"hörbuch"_s,    u"livre audio"_s,
                                   u"audiolibro"_s,     u"librivox"_s,   u"podcast"_s};
    return kinds.contains(simplify(genre).toCaseFolded());
}

QString htmlToPlainText(const QString &html)
{
    QString s = html;
    static const QRegularExpression br(uR"(<\s*br\s*/?\s*>)"_s, Ci);
    static const QRegularExpression blockEnd(uR"(<\s*/\s*(?:p|div|li|h[1-6]|blockquote)\s*>)"_s,
                                             Ci);
    static const QRegularExpression tag(uR"(<[^>]*>)"_s);
    s.replace(br, u"\n"_s);
    s.replace(blockEnd, u"\n\n"_s);
    s.remove(tag);

    static const QRegularExpression entity(uR"(&(#\d+|#[xX][0-9A-Fa-f]+|[A-Za-z]+);)"_s);
    QString decoded;
    qsizetype last = 0;
    auto it = entity.globalMatch(s);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        decoded += s.mid(last, m.capturedStart() - last);
        decoded += decodeEntity(m.captured(1), m.captured(0));
        last = m.capturedEnd();
    }
    decoded += s.mid(last);

    QStringList lines;
    for (const QString &line : decoded.split(u'\n'))
        lines.append(line.simplified());
    QString out = lines.join(u'\n');
    static const QRegularExpression blankRuns(uR"(\n{3,})"_s);
    out.replace(blankRuns, u"\n\n"_s);
    return out.trimmed();
}

QString decodeText(const QByteArray &bytes)
{
    if (bytes.startsWith("\xEF\xBB\xBF"))
        return QString::fromUtf8(bytes.mid(3));
    if (bytes.startsWith("\xFF\xFE")) {
        QStringDecoder decoder(QStringConverter::Utf16LE);
        return decoder.decode(bytes.mid(2));
    }
    if (bytes.startsWith("\xFE\xFF")) {
        QStringDecoder decoder(QStringConverter::Utf16BE);
        return decoder.decode(bytes.mid(2));
    }
    QStringDecoder utf8(QStringConverter::Utf8);
    const QString text = utf8.decode(bytes);
    if (!utf8.hasError())
        return text;
    return QString::fromLatin1(bytes);
}

qint64 parseClockMs(const QString &text)
{
    const QStringList parts = text.trimmed().split(u':');
    constexpr int MaxParts = 3;
    if (parts.isEmpty() || parts.size() > MaxParts)
        return -1;
    bool ok = false;
    const double seconds = QString(parts.last().trimmed()).replace(u',', u'.').toDouble(&ok);
    if (!ok || seconds < 0)
        return -1;
    constexpr qint64 MsPerSecond = 1000;
    constexpr qint64 MsPerMinute = 60 * MsPerSecond;
    constexpr qint64 SixtyFold = 60;
    qint64 total = qRound64(seconds * double(MsPerSecond));
    qint64 multiplier = MsPerMinute;
    for (qsizetype i = parts.size() - 2; i >= 0; --i) {
        const int value = parts.at(i).trimmed().toInt(&ok);
        if (!ok || value < 0)
            return -1;
        total += value * multiplier;
        multiplier *= SixtyFold;
    }
    return total;
}

void finalizeChapters(QList<Chapter> &chapters, qint64 durationMs)
{
    chapters.removeIf([](const Chapter &c) { return c.startMs < 0; });
    std::stable_sort(chapters.begin(), chapters.end(),
                     [](const Chapter &a, const Chapter &b) { return a.startMs < b.startMs; });
    // Two marks at the same instant: keep the first.
    for (qsizetype i = chapters.size() - 1; i > 0; --i) {
        if (chapters.at(i).startMs == chapters.at(i - 1).startMs)
            chapters.removeAt(i);
    }
    for (qsizetype i = 0; i < chapters.size(); ++i) {
        Chapter &c = chapters[i];
        c.index = int(i);
        if (i + 1 < chapters.size()) {
            c.endMs = chapters.at(i + 1).startMs;
        } else if (durationMs > c.startMs) {
            c.endMs = durationMs;
        } else if (c.endMs < c.startMs) {
            c.endMs = c.startMs;
        }
    }
}

} // namespace dogear::metadata::normalize
