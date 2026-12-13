// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Result.h>

#include <QLatin1StringView>

#include <span>

namespace akroa::storage::detail {

class Session;

/// One forward-only schema step. Applied in a single transaction together
/// with the `PRAGMA user_version` bump, so a database is always exactly at
/// one version: a failed or interrupted migration leaves no trace.
struct Migration {
    int version = 0; ///< user_version once applied. Consecutive, starting at 1.
    QLatin1StringView description;
    Result<void> (*apply)(Session &session) = nullptr;
    /// Set for migrations that rebuild tables (SQLite's "12-step ALTER").
    /// Foreign-key enforcement is switched off around the transaction; the
    /// runner still refuses to commit while any reference dangles.
    bool foreignKeysOff = false;
};

/// Marks a file as an Akroa database (`PRAGMA application_id`), "AKRO".
inline constexpr int ApplicationId = 0x414B524F;

/// Every migration this build knows, oldest first. Add new ones at the end
/// (see docs/handoff/storage.md, "Adding a migration").
[[nodiscard]] std::span<const Migration> builtInMigrations();

/// Highest version in @p plan; 0 for an empty plan.
[[nodiscard]] int latestVersion(std::span<const Migration> plan);

/// Applies every migration in @p plan above @p currentVersion and returns the
/// resulting version. Stops at the first failure, leaving the database at the
/// last version that was applied completely.
[[nodiscard]] Result<int> applyMigrations(Session &session, std::span<const Migration> plan,
                                          int currentVersion);

/// Migration 1: the complete initial schema.
[[nodiscard]] Result<void> createSchemaV1(Session &session);

} // namespace akroa::storage::detail
