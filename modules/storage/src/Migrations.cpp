// SPDX-License-Identifier: GPL-3.0-or-later
#include "Migrations.h"

#include "Session.h"
#include "Try.h"

#include <dogear/storage/Logging.h>

#include <array>

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

namespace {

Result<void> refuseDanglingReferences(Session &session)
{
    int dangling = 0;
    DOGEAR_TRY(session.query(
        u"PRAGMA foreign_key_check"_s, {}, "check foreign keys"_L1,
        [&](const Row &) { ++dangling; }, StatementCache::Transient));
    if (dangling > 0) {
        return makeError(ErrorCode::Database,
                         u"migration left %1 dangling reference(s)"_s.arg(dangling));
    }
    return ok();
}

Result<void> applyInOneTransaction(Session &session, const Migration &migration)
{
    DOGEAR_TRY(session.begin(TransactionMode::Write));
    Result<void> applied = migration.apply(session);
    if (applied)
        applied = refuseDanglingReferences(session);
    if (applied && migration.version == 1) {
        // Stamped with the first schema so that a file is recognisably ours
        // from the moment it has any content.
        const Result<WriteOutcome> stamped =
            session.execute(u"PRAGMA application_id = %1"_s.arg(ApplicationId), {},
                            "stamp database"_L1, StatementCache::Transient);
        if (!stamped)
            applied = stamped.error();
    }
    if (applied) {
        // The version bump is part of the same transaction as the schema change.
        const Result<WriteOutcome> bumped =
            session.execute(u"PRAGMA user_version = %1"_s.arg(migration.version), {},
                            "record schema version"_L1, StatementCache::Transient);
        if (!bumped)
            applied = bumped.error();
    }
    if (!applied) {
        session.rollback();
        return applied;
    }
    return session.commit();
}

Result<void> applyOne(Session &session, const Migration &migration)
{
    if (migration.apply == nullptr) {
        return makeError(ErrorCode::Database,
                         u"migration %1 has no implementation"_s.arg(migration.version));
    }
    // PRAGMA foreign_keys is ignored inside a transaction, hence the bracket.
    if (migration.foreignKeysOff) {
        DOGEAR_TRY(session.execute(u"PRAGMA foreign_keys = OFF"_s, {}, "prepare migration"_L1,
                                   StatementCache::Transient));
    }
    const Result<void> applied = applyInOneTransaction(session, migration);
    if (migration.foreignKeysOff) {
        DOGEAR_TRY(session.execute(u"PRAGMA foreign_keys = ON"_s, {}, "finish migration"_L1,
                                   StatementCache::Transient));
    }
    if (!applied) {
        return makeError(applied.error().code,
                         u"schema migration %1 (%2) failed and was rolled back: %3"_s.arg(
                             QString::number(migration.version), migration.description,
                             applied.error().message));
    }
    qCInfo(lcStorage) << "database schema migrated to version" << migration.version;
    return ok();
}

constexpr std::array BuiltIn = {
    Migration{1, "initial schema"_L1, &createSchemaV1, false},
    // Next: Migration{2, "what it does"_L1, &migrateToV2, false},
};

} // namespace

std::span<const Migration> builtInMigrations()
{
    return BuiltIn;
}

int latestVersion(std::span<const Migration> plan)
{
    return plan.empty() ? 0 : plan.back().version;
}

Result<int> applyMigrations(Session &session, std::span<const Migration> plan, int currentVersion)
{
    int version = currentVersion;
    for (const Migration &migration : plan) {
        if (migration.version <= version)
            continue;
        if (migration.version != version + 1) {
            return makeError(
                ErrorCode::Database,
                u"no migration from schema version %1 to %2"_s.arg(version).arg(version + 1));
        }
        DOGEAR_TRY(applyOne(session, migration));
        version = migration.version;
    }
    return version;
}

} // namespace dogear::storage::detail
