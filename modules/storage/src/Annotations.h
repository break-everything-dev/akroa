// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Session.h"

#include <dogear/core/Book.h>

// External ids and links of people and series, which have the same shape:
// tables <owner>_external_ids / <owner>_links keyed by <owner>_id.
namespace dogear::storage::detail {

enum class Owner {
    Person,
    Series,
};

[[nodiscard]] Result<ExternalIds> loadExternalIds(Session &session, Owner owner, qint64 id);
[[nodiscard]] Result<QList<Link>> loadLinks(Session &session, Owner owner, qint64 id);

/// Replaces everything (an explicit edit).
[[nodiscard]] Result<void> replaceAnnotations(Session &session, Owner owner, qint64 id,
                                              const ExternalIds &ids, const QList<Link> &links);
/// Adds or replaces ids by scheme and appends links whose URL is new (a scan).
[[nodiscard]] Result<void> mergeAnnotations(Session &session, Owner owner, qint64 id,
                                            const ExternalIds &ids, const QList<Link> &links);

/// Id of the owner with this external id, or 0.
[[nodiscard]] Result<qint64> ownerByExternalId(Session &session, Owner owner, const QString &scheme,
                                               const QString &value);

} // namespace dogear::storage::detail
