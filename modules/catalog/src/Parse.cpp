// SPDX-License-Identifier: MIT
#include "Parse.h"

#include <akroa/catalog/NetworkPolicy.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

#include <cmath>

namespace akroa::catalog::parse {

using namespace Qt::StringLiterals;

namespace {
constexpr double SecondsPerMinute = 60.0;
constexpr int MaxClockParts = 3;
constexpr double LargestExactInteger = 9.0e15;
} // namespace

QString text(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (value.isDouble()) {
        const double number = value.toDouble();
        if (std::floor(number) == number && std::abs(number) < LargestExactInteger)
            return QString::number(static_cast<qint64>(number));
        return QString::number(number);
    }
    return {};
}

qint64 integer(const QJsonValue &value, qint64 fallback)
{
    if (value.isDouble())
        return static_cast<qint64>(value.toDouble());
    if (value.isString()) {
        bool ok = false;
        const qint64 number = value.toString().trimmed().toLongLong(&ok);
        return ok ? number : fallback;
    }
    return fallback;
}

QStringList textList(const QJsonValue &value)
{
    QStringList out;
    if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &entry : array) {
            const QString item = text(entry).trimmed();
            if (!item.isEmpty())
                out.append(item);
        }
        return out;
    }
    const QString item = text(value).trimmed();
    if (!item.isEmpty())
        out.append(item);
    return out;
}

bool truthy(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool();
    if (value.isDouble())
        return value.toDouble() != 0.0;
    const QString s = value.toString().trimmed().toLower();
    return s == "true"_L1 || s == "1"_L1;
}

qint64 durationTextToMs(const QString &input)
{
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return -1;
    const QStringList parts = trimmed.split(u':');
    if (parts.size() > MaxClockParts)
        return -1;
    double seconds = 0.0;
    for (const QString &part : parts) {
        bool ok = false;
        const double value = part.toDouble(&ok);
        if (!ok || value < 0.0)
            return -1;
        seconds = seconds * SecondsPerMinute + value;
    }
    return qRound64(seconds * static_cast<double>(MsPerSecond));
}

QUrl httpUrl(const QString &input)
{
    QString trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return {};
    trimmed.replace(u' ', "%20"_L1);
    QUrl url(trimmed, QUrl::TolerantMode);
    if (!url.isValid() || (url.scheme() != "https"_L1 && url.scheme() != "http"_L1))
        return {};
    return url;
}

QUrl servedUrl(const QString &input)
{
    return catalog::servedUrl(httpUrl(input));
}

Result<QJsonObject> jsonObject(const QByteArray &json)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError)
        return makeError(ErrorCode::Parse, u"invalid JSON: "_s + error.errorString());
    if (!document.isObject())
        return makeError(ErrorCode::Parse, u"JSON is not an object"_s);
    return document.object();
}

QUrl withQuery(QUrl url, const QList<std::pair<QString, QString>> &items)
{
    QByteArray query;
    for (const auto &[key, value] : items) {
        if (!query.isEmpty())
            query += '&';
        query += QUrl::toPercentEncoding(key) + '=' + QUrl::toPercentEncoding(value);
    }
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);
    return url;
}

QString lastPathSegment(const QUrl &url)
{
    return url.path(QUrl::FullyDecoded).section(u'/', -1, -1, QString::SectionSkipEmpty);
}

Link makeLink(LinkKind kind, const QUrl &url, const QString &label)
{
    Link link;
    link.kind = kind;
    link.url = url;
    link.label = label;
    return link;
}

} // namespace akroa::catalog::parse
