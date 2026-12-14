// SPDX-License-Identifier: MIT
#include <akroa/storage/LibraryRootRepository.h>

#include "Convert.h"
#include "Session.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace akroa::storage {

using detail::Row;
using detail::Session;

namespace {

const QString SelectRoot = u"SELECT id, url, display_name, managed_downloads, enabled, "
                           u"last_scan_at FROM library_roots "_s;

LibraryRoot readRoot(const Row &row)
{
    LibraryRoot root;
    root.id = LibraryRootId(row.int64(0));
    root.url = detail::urlFromDb(row.text(1));
    root.displayName = row.text(2);
    root.managedDownloads = row.boolean(3);
    root.enabled = row.boolean(4);
    root.lastScanAt = detail::timeFromDb(row.value(5));
    return root;
}

Error noSuchRoot(QLatin1StringView operation)
{
    return makeError(ErrorCode::NotFound,
                     u"%1 failed: there is no such library root"_s.arg(operation));
}

Result<void> requireChanged(const Result<detail::WriteOutcome> &outcome,
                            QLatin1StringView operation)
{
    if (!outcome)
        return outcome.error();
    if (outcome.value().rowsAffected == 0)
        return noSuchRoot(operation);
    return ok();
}

Result<std::optional<LibraryRoot>> selectOne(Session &session, const QString &where,
                                             const QVariantList &bindings)
{
    std::optional<LibraryRoot> root;
    AKROA_TRY(session.query(SelectRoot + where, bindings, "load library root"_L1,
                            [&](const Row &row) { root = readRoot(row); }));
    return root;
}

} // namespace

LibraryRootRepository::LibraryRootRepository(Database &database)
    : m_database(database)
{
}

Result<LibraryRoot> LibraryRootRepository::add(const LibraryRoot &root)
{
    if (root.url.isEmpty() || !root.url.isValid())
        return makeError(ErrorCode::InvalidArgument, u"a library root needs a valid URL"_s);
    return detail::withSession(m_database, [&](Session &session) -> Result<LibraryRoot> {
        const auto inserted = session.execute(
            u"INSERT INTO library_roots (url, display_name, managed_downloads, enabled, "
            u"last_scan_at) VALUES (?, ?, ?, ?, ?)"_s,
            {detail::dbUrl(root.url), detail::dbText(root.displayName),
             root.managedDownloads ? 1 : 0, root.enabled ? 1 : 0, detail::dbTime(root.lastScanAt)},
            "add library root"_L1);
        if (!inserted)
            return inserted.error();
        LibraryRoot stored = root;
        stored.id = LibraryRootId(inserted.value().lastInsertId);
        stored.url = detail::canonicalUrl(root.url);
        stored.lastScanAt = detail::canonicalTime(root.lastScanAt);
        return stored;
    });
}

Result<void> LibraryRootRepository::update(const LibraryRoot &root)
{
    constexpr auto Operation = "update library root"_L1;
    return detail::withSession(m_database, [&](Session &session) {
        return requireChanged(
            session.execute(u"UPDATE library_roots SET url = ?, display_name = ?, "
                            u"managed_downloads = ?, enabled = ?, last_scan_at = ? WHERE id = ?"_s,
                            {detail::dbUrl(root.url), detail::dbText(root.displayName),
                             root.managedDownloads ? 1 : 0, root.enabled ? 1 : 0,
                             detail::dbTime(root.lastScanAt), root.id.value()},
                            Operation),
            Operation);
    });
}

Result<void> LibraryRootRepository::remove(LibraryRootId id)
{
    constexpr auto Operation = "remove library root"_L1;
    return detail::withSession(m_database, [&](Session &session) {
        return requireChanged(
            session.execute(u"DELETE FROM library_roots WHERE id = ?"_s, {id.value()}, Operation),
            Operation);
    });
}

Result<LibraryRoot> LibraryRootRepository::find(LibraryRootId id) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<LibraryRoot> {
        const Result<std::optional<LibraryRoot>> root =
            selectOne(session, u"WHERE id = ?"_s, {id.value()});
        if (!root)
            return root.error();
        if (!root.value())
            return noSuchRoot("load library root"_L1);
        return *root.value();
    });
}

Result<std::optional<LibraryRoot>> LibraryRootRepository::findByUrl(const QUrl &url) const
{
    return detail::withSession(m_database, [&](Session &session) {
        return selectOne(session, u"WHERE url = ?"_s, {detail::dbUrl(url)});
    });
}

Result<QList<LibraryRoot>> LibraryRootRepository::list() const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<QList<LibraryRoot>> {
        QList<LibraryRoot> roots;
        AKROA_TRY(session.query(SelectRoot + u"ORDER BY id"_s, {}, "list library roots"_L1,
                                [&](const Row &row) { roots.append(readRoot(row)); }));
        return roots;
    });
}

Result<void> LibraryRootRepository::setLastScanAt(LibraryRootId id, const QDateTime &at)
{
    constexpr auto Operation = "record library scan"_L1;
    return detail::withSession(m_database, [&](Session &session) {
        return requireChanged(session.execute(u"UPDATE library_roots SET last_scan_at = ? "
                                              u"WHERE id = ?"_s,
                                              {detail::dbTime(at), id.value()}, Operation),
                              Operation);
    });
}

Result<void> LibraryRootRepository::setReachable(LibraryRootId id, bool reachable,
                                                 const QDateTime &checkedAt)
{
    constexpr auto Operation = "record library root reachability"_L1;
    return detail::withSession(m_database, [&](Session &session) {
        return requireChanged(
            session.execute(
                u"UPDATE library_roots SET reachable = ?, "
                u"last_seen_at = CASE WHEN ? THEN ? ELSE last_seen_at END "
                u"WHERE id = ?"_s,
                {reachable ? 1 : 0, reachable ? 1 : 0, detail::dbTime(checkedAt), id.value()},
                Operation),
            Operation);
    });
}

Result<LibraryRootStatus> LibraryRootRepository::status(LibraryRootId id) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<LibraryRootStatus> {
        std::optional<LibraryRootStatus> status;
        AKROA_TRY(session.query(u"SELECT reachable, last_seen_at FROM library_roots WHERE id = ?"_s,
                                {id.value()}, "load library root"_L1, [&](const Row &row) {
                                    status = LibraryRootStatus{row.boolean(0),
                                                               detail::timeFromDb(row.value(1))};
                                }));
        if (!status)
            return noSuchRoot("load library root"_L1);
        return *status;
    });
}

} // namespace akroa::storage
