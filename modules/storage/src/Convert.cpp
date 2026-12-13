// SPDX-License-Identifier: GPL-3.0-or-later
#include "Convert.h"

#include <QTimeZone>

namespace dogear::storage::detail {

namespace {

QDateTime fromEpochMs(qint64 milliseconds)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QDateTime::fromMSecsSinceEpoch(milliseconds, QTimeZone::UTC);
#else
    return QDateTime::fromMSecsSinceEpoch(milliseconds, Qt::UTC);
#endif
}

} // namespace

QVariant dbText(const QString &text)
{
    // Some driver versions bind a null QString as SQL NULL, which the NOT NULL
    // text columns would reject.
    return QVariant(text.isNull() ? QStringLiteral("") : text);
}

QVariant dbTime(const QDateTime &time)
{
    return time.isValid() ? QVariant(time.toMSecsSinceEpoch()) : QVariant();
}

QDateTime timeFromDb(const QVariant &value)
{
    return value.isNull() ? QDateTime() : fromEpochMs(value.toLongLong());
}

QDateTime canonicalTime(const QDateTime &time)
{
    return time.isValid() ? fromEpochMs(time.toMSecsSinceEpoch()) : QDateTime();
}

QVariant dbUrl(const QUrl &url)
{
    return dbText(url.toString(QUrl::FullyEncoded));
}

QUrl urlFromDb(const QString &text)
{
    return text.isEmpty() ? QUrl() : QUrl(text);
}

QUrl canonicalUrl(const QUrl &url)
{
    return urlFromDb(url.toString(QUrl::FullyEncoded));
}

} // namespace dogear::storage::detail
