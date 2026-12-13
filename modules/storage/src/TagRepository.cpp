// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/TagRepository.h>

#include "BookStore.h"
#include "Codes.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Row;
using detail::Session;

namespace {

Tag readTag(const Row &row)
{
    return {TagId(row.int64(0)), detail::tagKindFromCode(row.integer(1)), row.text(2)};
}

Result<Tag> loadTag(Session &session, TagId id)
{
    std::optional<Tag> tag;
    DOGEAR_TRY(session.query(u"SELECT id, kind, name FROM tags WHERE id = ?"_s, {id.value()},
                             "load tag"_L1, [&](const Row &row) { tag = readTag(row); }));
    if (!tag)
        return makeError(ErrorCode::NotFound, u"load tag failed: there is no such tag"_s);
    return *tag;
}

} // namespace

TagRepository::TagRepository(Database &database)
    : m_database(database)
{
}

Result<Tag> TagRepository::upsert(TagKind kind, const QString &name)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<Tag> {
        const Result<TagId> id = detail::upsertTag(session, kind, name);
        if (!id)
            return id.error();
        return loadTag(session, id.value());
    });
}

Result<Tag> TagRepository::find(TagId id) const
{
    return detail::withSession(m_database, [&](Session &session) { return loadTag(session, id); });
}

Result<QList<TagFacet>> TagRepository::listWithBookCounts(std::optional<TagKind> kind) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<QList<TagFacet>> {
        QList<TagFacet> facets;
        QVariantList bindings;
        QString kindCondition;
        if (kind) {
            kindCondition = u"WHERE t.kind = ? "_s;
            bindings.append(detail::toCode(*kind));
        }
        DOGEAR_TRY(session.query(
            u"SELECT t.id, t.kind, t.name, COUNT(DISTINCT bt.book_id) FROM tags t "
            u"JOIN book_tags bt ON bt.tag_id = t.id "
            u"JOIN books b ON b.id = bt.book_id AND b.binned_at IS NULL %1"
            u"GROUP BY t.id ORDER BY t.kind, t.name_key, t.id"_s.arg(kindCondition),
            bindings, "list tags"_L1,
            [&](const Row &row) { facets.append({readTag(row), row.integer(3)}); },
            detail::StatementCache::Transient));
        return facets;
    });
}

} // namespace dogear::storage
