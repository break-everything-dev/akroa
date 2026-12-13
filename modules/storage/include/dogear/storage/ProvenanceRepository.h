// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>
#include <dogear/core/Metadata.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QString>

#include <optional>

namespace dogear::storage {

class Database;

/// Which source supplied each metadata field of a book (OB-16).
///
/// Precedence, enforced here so that no caller can get it wrong:
///  - a value from a weaker MetadataSource never replaces a stronger one
///    (equal strength may replace);
///  - a locked field (the user edited it) is replaced only by the user;
///  - MetadataSource::User always wins.
///
/// The metadata merger asks canSet() before it puts a value into a book and
/// records the outcome with set(). **Thread-safe** (stateless).
class ProvenanceRepository
{
public:
    explicit ProvenanceRepository(Database &database);

    [[nodiscard]] Result<std::optional<FieldProvenance>> get(BookId book,
                                                             const QString &field) const;
    /// All fields of the book, by field name.
    [[nodiscard]] Result<QList<FieldProvenance>> list(BookId book) const;

    /// Whether set() without force would accept @p provenance.
    [[nodiscard]] Result<bool> canSet(BookId book, const FieldProvenance &provenance) const;

    /// Records @p provenance. `Conflict` (nothing changed) when precedence
    /// refuses it and @p force is false; `NotFound` for an unknown book;
    /// `InvalidArgument` for an empty field or a confidence outside 0..1.
    [[nodiscard]] Result<void> set(BookId book, const FieldProvenance &provenance,
                                   bool force = false);

    /// Forgets the field's provenance (and lock), so that the next source to
    /// supply it wins. For "reset to automatic" in the UI.
    [[nodiscard]] Result<void> release(BookId book, const QString &field);

private:
    Database &m_database;
};

} // namespace dogear::storage
