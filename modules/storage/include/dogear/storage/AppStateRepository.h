// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QLatin1StringView>
#include <QString>
#include <QVariant>

#include <optional>

namespace dogear::storage {

class Database;

/// Keys used by more than one module. Others may be added freely.
namespace appstate {
inline constexpr QLatin1StringView LastPlayedBook{"lastPlayedBook"}; ///< qint64 BookId value
} // namespace appstate

/// Small typed key/value pairs that belong with the library rather than with
/// the settings (ARCHITECTURE §3): e.g. the last played book. Not for
/// anything large or frequently written.
///
/// Supported value types: bool, int, qint64, double, QString, QByteArray,
/// QDateTime (stored as UTC milliseconds) and QUrl. A value reads back with
/// the type it was stored with (int reads back as qint64).
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class AppStateRepository
{
public:
    explicit AppStateRepository(Database &database);

    /// `InvalidArgument` for an empty key or an unsupported or null value.
    [[nodiscard]] Result<void> set(const QString &key, const QVariant &value);
    /// nullopt when the key was never set.
    [[nodiscard]] Result<std::optional<QVariant>> value(const QString &key) const;
    /// Removing a key that does not exist is not an error.
    [[nodiscard]] Result<void> remove(const QString &key);

private:
    Database &m_database;
};

} // namespace dogear::storage
