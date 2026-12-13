// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/HtmlText.h>

#include <QStringList>
#include <QStringView>

#include <optional>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype MaxEntityLength = 12;
constexpr char32_t MaxCodePoint = 0x10FFFF;
constexpr int HexBase = 16;
constexpr int DecimalBase = 10;

struct NamedEntity {
    QLatin1StringView name;
    char32_t codePoint;
};

constexpr NamedEntity NamedEntities[] = {
    {QLatin1StringView("amp"), U'&'},    {QLatin1StringView("lt"), U'<'},
    {QLatin1StringView("gt"), U'>'},     {QLatin1StringView("quot"), U'"'},
    {QLatin1StringView("apos"), U'\''},  {QLatin1StringView("nbsp"), U' '},
    {QLatin1StringView("ndash"), U'–'},  {QLatin1StringView("mdash"), U'—'},
    {QLatin1StringView("hellip"), U'…'}, {QLatin1StringView("lsquo"), U'‘'},
    {QLatin1StringView("rsquo"), U'’'},  {QLatin1StringView("ldquo"), U'“'},
    {QLatin1StringView("rdquo"), U'”'},  {QLatin1StringView("copy"), U'©'},
};

bool isBlockTag(const QString &tag)
{
    static const QStringList blocks{u"br"_s, u"p"_s,  u"div"_s, u"li"_s,        u"ul"_s,
                                    u"ol"_s, u"tr"_s, u"h1"_s,  u"h2"_s,        u"h3"_s,
                                    u"h4"_s, u"h5"_s, u"h6"_s,  u"blockquote"_s};
    return blocks.contains(tag);
}

QString tagName(QStringView inside)
{
    qsizetype i = 0;
    if (i < inside.size() && inside[i] == u'/')
        ++i;
    const qsizetype start = i;
    while (i < inside.size() && inside[i].isLetterOrNumber())
        ++i;
    return inside.mid(start, i - start).toString().toLower();
}

std::optional<QString> decodeEntity(QStringView entity)
{
    if (entity.startsWith(u'#')) {
        bool ok = false;
        const bool hex = entity.size() > 1 && (entity[1] == u'x' || entity[1] == u'X');
        const uint code = hex ? entity.mid(2).toString().toUInt(&ok, HexBase)
                              : entity.mid(1).toString().toUInt(&ok, DecimalBase);
        if (!ok || code == 0 || code > MaxCodePoint)
            return std::nullopt;
        const char32_t codePoint = code;
        return QString::fromUcs4(&codePoint, 1);
    }
    for (const NamedEntity &named : NamedEntities) {
        if (entity == named.name)
            return QString::fromUcs4(&named.codePoint, 1);
    }
    return std::nullopt;
}

qsizetype consumeTag(QStringView text, qsizetype at, QString &out)
{
    const qsizetype close = text.indexOf(u'>', at + 1);
    if (close < 0)
        return text.size(); // unterminated tag: drop the rest
    const QStringView inside = text.mid(at + 1, close - at - 1);
    const QString name = tagName(inside);
    const bool opening = !inside.startsWith(u'/');
    if (opening && (name == "script"_L1 || name == "style"_L1)) {
        const qsizetype end = text.indexOf(QString(u"</"_s + name), close + 1, Qt::CaseInsensitive);
        const qsizetype endClose = end < 0 ? -1 : text.indexOf(u'>', end);
        return endClose < 0 ? text.size() : endClose + 1;
    }
    if (isBlockTag(name))
        out.append(QLatin1Char('\n'));
    return close + 1;
}

qsizetype consumeEntity(QStringView text, qsizetype at, QString &out)
{
    const qsizetype semicolon = text.indexOf(u';', at + 1);
    if (semicolon > at + 1 && semicolon - at <= MaxEntityLength) {
        if (const auto decoded = decodeEntity(text.mid(at + 1, semicolon - at - 1))) {
            out.append(*decoded);
            return semicolon + 1;
        }
    }
    out.append(QLatin1Char('&'));
    return at + 1;
}

QString normaliseWhitespace(const QString &raw)
{
    QStringList lines;
    bool pendingBreak = false;
    const QStringList rawLines = raw.split(QLatin1Char('\n'));
    for (const QString &line : rawLines) {
        const QString clean = line.simplified();
        if (clean.isEmpty()) {
            pendingBreak = !lines.isEmpty();
            continue;
        }
        if (pendingBreak)
            lines.append(QString());
        pendingBreak = false;
        lines.append(clean);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

QString htmlToPlainText(const QString &html)
{
    QString out;
    out.reserve(html.size());
    const QStringView text(html);
    qsizetype i = 0;
    while (i < text.size()) {
        const QChar c = text[i];
        if (c == u'<') {
            i = consumeTag(text, i, out);
        } else if (c == u'&') {
            i = consumeEntity(text, i, out);
        } else {
            out.append(c);
            ++i;
        }
    }
    return normaliseWhitespace(out);
}

} // namespace dogear::catalog
