// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/AppStateRepository.h>

#include "Convert.h"
#include "Session.h"
#include "Try.h"

#include <QDateTime>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;

namespace {

// Stored type codes: part of the on-disk format, never renumber.
enum class StoredType {
    Bool = 0,
    Integer = 1,
    Real = 2,
    Text = 3,
    Bytes = 4,
    Time = 5,
    Url = 6,
};

std::optional<std::pair<StoredType, QVariant>> encode(const QVariant &value)
{
    if (value.isNull())
        return std::nullopt;
    switch (value.metaType().id()) {
    case QMetaType::Bool:
        return std::pair{StoredType::Bool, QVariant(value.toBool() ? 1 : 0)};
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
        return std::pair{StoredType::Integer, QVariant(value.toLongLong())};
    case QMetaType::Double:
        return std::pair{StoredType::Real, value};
    case QMetaType::QString:
        return std::pair{StoredType::Text, value};
    case QMetaType::QByteArray:
        return std::pair{StoredType::Bytes, value};
    case QMetaType::QDateTime:
        return std::pair{StoredType::Time, detail::dbTime(value.toDateTime())};
    case QMetaType::QUrl:
        return std::pair{StoredType::Url, detail::dbUrl(value.toUrl())};
    default:
        return std::nullopt;
    }
}

QVariant decode(int type, const QVariant &stored)
{
    switch (static_cast<StoredType>(type)) {
    case StoredType::Bool:
        return QVariant(stored.toLongLong() != 0);
    case StoredType::Integer:
        return QVariant(stored.toLongLong());
    case StoredType::Real:
        return QVariant(stored.toDouble());
    case StoredType::Text:
        return QVariant(stored.toString());
    case StoredType::Bytes:
        return QVariant(stored.toByteArray());
    case StoredType::Time:
        return QVariant(detail::timeFromDb(stored));
    case StoredType::Url:
        return QVariant(detail::urlFromDb(stored.toString()));
    }
    return {}; // written by a newer app: unknown to us
}

} // namespace

AppStateRepository::AppStateRepository(Database &database)
    : m_database(database)
{
}

Result<void> AppStateRepository::set(const QString &key, const QVariant &value)
{
    const auto encoded = encode(value);
    if (key.isEmpty() || !encoded)
        return makeError(ErrorCode::InvalidArgument, u"unsupported app state key or value"_s);
    return detail::withSession(m_database, [&](Session &session) -> Result<void> {
        DOGEAR_TRY(session.execute(u"INSERT INTO app_state (key, type, value) VALUES (?, ?, ?) "
                                   u"ON CONFLICT (key) DO UPDATE SET type = excluded.type, "
                                   u"value = excluded.value"_s,
                                   {key, static_cast<int>(encoded->first), encoded->second},
                                   "save app state"_L1));
        return ok();
    });
}

Result<std::optional<QVariant>> AppStateRepository::value(const QString &key) const
{
    return detail::withSession(
        m_database, [&](Session &session) -> Result<std::optional<QVariant>> {
            std::optional<QVariant> found;
            DOGEAR_TRY(session.query(
                u"SELECT type, value FROM app_state WHERE key = ?"_s, {key}, "load app state"_L1,
                [&](const Row &row) { found = decode(row.integer(0), row.value(1)); }));
            return found;
        });
}

Result<void> AppStateRepository::remove(const QString &key)
{
    return detail::withSession(m_database, [&](Session &session) -> Result<void> {
        DOGEAR_TRY(session.execute(u"DELETE FROM app_state WHERE key = ?"_s, {key},
                                   "remove app state"_L1));
        return ok();
    });
}

} // namespace dogear::storage
