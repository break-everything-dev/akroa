// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>

#include <QDateTime>
#include <QList>
#include <QUrl>

#include <optional>

namespace dogear::storage {

class Database;

/// Whether a library root could be reached when it was last checked
/// (ADR-019, LR-MIS-1). Books under an unreachable root are "offline", which
/// is not the same as missing.
struct LibraryRootStatus {
    bool reachable = true;
    QDateTime lastSeenAt; ///< UTC; last time the root was found reachable.

    friend bool operator==(const LibraryRootStatus &, const LibraryRootStatus &) = default;
};

/// The places the user asked Dogear to watch.
///
/// **Thread-safe** (stateless; uses the calling thread's connection).
class LibraryRootRepository
{
public:
    explicit LibraryRootRepository(Database &database);

    /// Returns the root with its new id. `Conflict` when the URL is already a root.
    [[nodiscard]] Result<LibraryRoot> add(const LibraryRoot &root);
    /// `NotFound` for an unknown id; `Conflict` for a URL another root has.
    [[nodiscard]] Result<void> update(const LibraryRoot &root);
    /// The root's books stay in the library without a root. `NotFound` for an unknown id.
    [[nodiscard]] Result<void> remove(LibraryRootId id);

    [[nodiscard]] Result<LibraryRoot> find(LibraryRootId id) const;
    [[nodiscard]] Result<std::optional<LibraryRoot>> findByUrl(const QUrl &url) const;
    [[nodiscard]] Result<QList<LibraryRoot>> list() const;

    [[nodiscard]] Result<void> setLastScanAt(LibraryRootId id, const QDateTime &at);
    /// Records the outcome of a reachability check made at @p checkedAt.
    [[nodiscard]] Result<void> setReachable(LibraryRootId id, bool reachable,
                                            const QDateTime &checkedAt);
    [[nodiscard]] Result<LibraryRootStatus> status(LibraryRootId id) const;

private:
    Database &m_database;
};

} // namespace dogear::storage
