// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QString>

#include <optional>

namespace dogear::storage {

class Database;

struct SeriesFacet {
    Series series;
    int bookCount = 0;

    friend bool operator==(const SeriesFacet &, const SeriesFacet &) = default;
};

/// Book series. The name is the natural key (case- and accent-insensitive).
/// Books in a series, in order: BookRepository::booksInSeries().
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class SeriesRepository
{
public:
    explicit SeriesRepository(Database &database);

    /// Same merge rules as PersonRepository::upsertByName().
    [[nodiscard]] Result<Series> upsertByName(const Series &series);
    /// Replaces every field. `NotFound` / `Conflict` as for people.
    [[nodiscard]] Result<Series> update(const Series &series);

    [[nodiscard]] Result<Series> find(SeriesId id) const;
    [[nodiscard]] Result<std::optional<Series>> findByName(const QString &name) const;
    [[nodiscard]] Result<std::optional<Series>> findByExternalId(const QString &scheme,
                                                                 const QString &value) const;

    /// Every series with at least one book, by name.
    [[nodiscard]] Result<QList<SeriesFacet>> listWithBookCounts() const;

private:
    Database &m_database;
};

} // namespace dogear::storage
