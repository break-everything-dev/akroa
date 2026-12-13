// SPDX-License-Identifier: GPL-3.0-or-later
#include "Annotations.h"

#include "Codes.h"
#include "Convert.h"
#include "Try.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::storage::detail {

namespace {

constexpr auto Operation = "save external ids and links"_L1;

QString prefix(Owner owner)
{
    return owner == Owner::Person ? u"person"_s : u"series"_s;
}

Result<void> insertLink(Session &session, Owner owner, qint64 id, int position, const Link &link)
{
    DOGEAR_TRY(session.execute(
        u"INSERT INTO %1_links (%1_id, position, kind, url, label) "
        u"VALUES (?, ?, ?, ?, ?)"_s.arg(prefix(owner)),
        {id, position, toCode(link.kind), dbUrl(link.url), dbText(link.label)}, Operation));
    return ok();
}

Result<void> upsertExternalIds(Session &session, Owner owner, qint64 id, const ExternalIds &ids)
{
    for (auto it = ids.cbegin(); it != ids.cend(); ++it) {
        DOGEAR_TRY(session.execute(
            u"INSERT INTO %1_external_ids (%1_id, scheme, value) VALUES (?, ?, ?) "
            u"ON CONFLICT (%1_id, scheme) DO UPDATE SET value = excluded.value"_s.arg(
                prefix(owner)),
            {id, dbText(it.key()), dbText(it.value())}, Operation));
    }
    return ok();
}

} // namespace

Result<ExternalIds> loadExternalIds(Session &session, Owner owner, qint64 id)
{
    ExternalIds ids;
    DOGEAR_TRY(session.query(
        u"SELECT scheme, value FROM %1_external_ids WHERE %1_id = ?"_s.arg(prefix(owner)), {id},
        "load external ids"_L1, [&](const Row &row) { ids.insert(row.text(0), row.text(1)); }));
    return ids;
}

Result<QList<Link>> loadLinks(Session &session, Owner owner, qint64 id)
{
    QList<Link> links;
    DOGEAR_TRY(session.query(
        u"SELECT kind, url, label FROM %1_links WHERE %1_id = ? ORDER BY position"_s.arg(
            prefix(owner)),
        {id}, "load links"_L1, [&](const Row &row) {
            links.append({linkKindFromCode(row.integer(0)), urlFromDb(row.text(1)), row.text(2)});
        }));
    return links;
}

Result<void> replaceAnnotations(Session &session, Owner owner, qint64 id, const ExternalIds &ids,
                                const QList<Link> &links)
{
    DOGEAR_TRY(session.execute(u"DELETE FROM %1_external_ids WHERE %1_id = ?"_s.arg(prefix(owner)),
                               {id}, Operation));
    DOGEAR_TRY(session.execute(u"DELETE FROM %1_links WHERE %1_id = ?"_s.arg(prefix(owner)), {id},
                               Operation));
    DOGEAR_TRY(upsertExternalIds(session, owner, id, ids));
    for (qsizetype i = 0; i < links.size(); ++i)
        DOGEAR_TRY(insertLink(session, owner, id, int(i), links.at(i)));
    return ok();
}

Result<void> mergeAnnotations(Session &session, Owner owner, qint64 id, const ExternalIds &ids,
                              const QList<Link> &links)
{
    DOGEAR_TRY(upsertExternalIds(session, owner, id, ids));
    if (links.isEmpty())
        return ok();
    const Result<QList<Link>> stored = loadLinks(session, owner, id);
    if (!stored)
        return stored.error();
    int position = int(stored.value().size());
    for (const Link &link : links) {
        const QUrl url = canonicalUrl(link.url);
        const bool known = std::any_of(stored.value().cbegin(), stored.value().cend(),
                                       [&](const Link &existing) { return existing.url == url; });
        if (!known)
            DOGEAR_TRY(insertLink(session, owner, id, position++, link));
    }
    return ok();
}

Result<qint64> ownerByExternalId(Session &session, Owner owner, const QString &scheme,
                                 const QString &value)
{
    const Result<QVariant> found = session.scalar(
        u"SELECT %1_id FROM %1_external_ids WHERE scheme = ? AND value = ? ORDER BY %1_id "
        u"LIMIT 1"_s.arg(prefix(owner)),
        {scheme, value}, "find by external id"_L1);
    if (!found)
        return found.error();
    return found.value().toLongLong();
}

} // namespace dogear::storage::detail
