// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QString>

#include <optional>

namespace dogear::storage {

class Database;

struct TagFacet {
    Tag tag;
    int bookCount = 0;

    friend bool operator==(const TagFacet &, const TagFacet &) = default;
};

/// Genres, topics, age groups, eras and the user's own labels. Unique by
/// kind and name (case- and accent-insensitive).
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class TagRepository
{
public:
    explicit TagRepository(Database &database);

    /// The tag with this kind and name, created when new. The stored
    /// spelling is the first one seen. `InvalidArgument` for an empty name.
    [[nodiscard]] Result<Tag> upsert(TagKind kind, const QString &name);
    [[nodiscard]] Result<Tag> find(TagId id) const;

    /// Tags with at least one book, by kind and then name.
    [[nodiscard]] Result<QList<TagFacet>>
    listWithBookCounts(std::optional<TagKind> kind = std::nullopt) const;

private:
    Database &m_database;
};

} // namespace dogear::storage
