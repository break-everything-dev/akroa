// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QString>

#include <optional>

namespace dogear::storage {

class Database;

/// A person with the number of books they contributed to (facet browsing).
struct PersonFacet {
    Person person;
    int bookCount = 0;

    friend bool operator==(const PersonFacet &, const PersonFacet &) = default;
};

/// Authors, narrators, translators... Names are the natural key: "Jane
/// Austen", "jane  AUSTEN" and "Jäne Austen" are the same person.
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class PersonRepository
{
public:
    explicit PersonRepository(Database &database);

    /// Finds the person by name (or creates them) and fills in what
    /// @p person brings: non-empty fields replace stored ones, empty ones
    /// leave them alone, external ids are merged by scheme, links are added
    /// when their URL is new. Safe to call on every scan. `person.id` is ignored.
    [[nodiscard]] Result<Person> upsertByName(const Person &person);

    /// Replaces every field of an existing person (an explicit edit).
    /// `NotFound` for an unknown id; `Conflict` when the new name is another person's.
    [[nodiscard]] Result<Person> update(const Person &person);

    [[nodiscard]] Result<Person> find(PersonId id) const;
    [[nodiscard]] Result<std::optional<Person>> findByName(const QString &name) const;
    [[nodiscard]] Result<std::optional<Person>> findByExternalId(const QString &scheme,
                                                                 const QString &value) const;

    /// Everyone with at least one book (in @p role, when given), by sort name.
    [[nodiscard]] Result<QList<PersonFacet>>
    listWithBookCounts(std::optional<ContributorRole> role = std::nullopt) const;

private:
    Database &m_database;
};

} // namespace dogear::storage
