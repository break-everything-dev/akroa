// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDebug>
#include <QHashFunctions>
#include <QMetaType>

#include <compare>

namespace dogear {

/// A database row id that cannot be mixed up with ids of other entities.
/// Zero (the default) means "not persisted yet / no such entity".
template <typename Tag>
class StrongId
{
public:
    constexpr StrongId() noexcept = default;
    constexpr explicit StrongId(qint64 value) noexcept
        : m_value(value)
    {
    }

    [[nodiscard]] constexpr bool isValid() const noexcept { return m_value > 0; }
    [[nodiscard]] constexpr qint64 value() const noexcept { return m_value; }

    friend constexpr auto operator<=>(StrongId, StrongId) noexcept = default;

    friend size_t qHash(StrongId id, size_t seed = 0) noexcept { return ::qHash(id.m_value, seed); }

    friend QDebug operator<<(QDebug debug, StrongId id)
    {
        QDebugStateSaver saver(debug);
        debug.nospace() << '#' << id.m_value;
        return debug;
    }

private:
    qint64 m_value = 0;
};

using BookId = StrongId<struct BookIdTag>;
using TrackId = StrongId<struct TrackIdTag>;
using PersonId = StrongId<struct PersonIdTag>;
using SeriesId = StrongId<struct SeriesIdTag>;
using TagId = StrongId<struct TagIdTag>;
using BookmarkId = StrongId<struct BookmarkIdTag>;
using LibraryRootId = StrongId<struct LibraryRootIdTag>;
using ListeningEventId = StrongId<struct ListeningEventIdTag>;

} // namespace dogear

Q_DECLARE_METATYPE(dogear::BookId)
Q_DECLARE_METATYPE(dogear::TrackId)
Q_DECLARE_METATYPE(dogear::PersonId)
Q_DECLARE_METATYPE(dogear::SeriesId)
Q_DECLARE_METATYPE(dogear::TagId)
Q_DECLARE_METATYPE(dogear::BookmarkId)
Q_DECLARE_METATYPE(dogear::LibraryRootId)
