// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Migrations.h"

#include <dogear/storage/Database.h>

#include <memory>
#include <span>

namespace dogear::storage::detail {

class SessionPool;

/// The module's private door into Database. Repositories reach their
/// connection through it; white-box tests use it to open a database with a
/// chosen migration plan.
struct DatabaseAccess {
    [[nodiscard]] static const std::shared_ptr<SessionPool> &pool(const Database &database);

    /// Database::open() with an explicit migration plan instead of the built-in one.
    [[nodiscard]] static Result<std::unique_ptr<Database>>
    open(const DatabaseConfig &config, std::span<const Migration> plan, OpenReport *report);

    [[nodiscard]] static Result<std::unique_ptr<Database>>
    openTemporary(SynchronousMode synchronous, std::span<const Migration> plan);
};

} // namespace dogear::storage::detail
