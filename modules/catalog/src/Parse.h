// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Book.h>
#include <akroa/core/Result.h>

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <utility>

/// Lenient readers for catalogue JSON (research §4.5: ids and counts may be
/// strings or numbers; text fields may be one value or a list).
namespace akroa::catalog::parse {

namespace http {
inline constexpr int Ok = 200;
inline constexpr int PartialContent = 206;
inline constexpr int BadRequest = 400;
inline constexpr int NotFound = 404;
inline constexpr int RangeNotSatisfiable = 416;
inline constexpr int TooManyRequests = 429;
inline constexpr int FirstServerError = 500;
} // namespace http

inline constexpr qint64 MsPerSecond = 1000;

/// String or number as text; anything else is empty.
[[nodiscard]] QString text(const QJsonValue &value);
/// String or number as an integer, else @p fallback.
[[nodiscard]] qint64 integer(const QJsonValue &value, qint64 fallback = -1);
/// A string or an array of strings, as a list without empty entries.
[[nodiscard]] QStringList textList(const QJsonValue &value);
/// true, non-zero, "true" or "1".
[[nodiscard]] bool truthy(const QJsonValue &value);
/// "h:mm:ss", "mm:ss", "ss" or decimal seconds ("1764.5") in ms; -1 if not.
[[nodiscard]] qint64 durationTextToMs(const QString &text);
/// An http(s) URL from catalogue text (a literal space is encoded);
/// invalid for empty or non-http input.
[[nodiscard]] QUrl httpUrl(const QString &text);
/// httpUrl() for an address the app itself will fetch: https, and one of the
/// servers it works with (NetworkPolicy::servedHosts()); otherwise empty.
[[nodiscard]] QUrl servedUrl(const QString &text);
/// A JSON document that must be an object.
[[nodiscard]] Result<QJsonObject> jsonObject(const QByteArray &json);
/// @p url with a query built from @p items, every value percent-encoded
/// exactly once (so '&', '^' and spaces in values are safe).
[[nodiscard]] QUrl withQuery(QUrl url, const QList<std::pair<QString, QString>> &items);
[[nodiscard]] QString lastPathSegment(const QUrl &url);
[[nodiscard]] Link makeLink(LinkKind kind, const QUrl &url, const QString &label = {});

} // namespace akroa::catalog::parse
