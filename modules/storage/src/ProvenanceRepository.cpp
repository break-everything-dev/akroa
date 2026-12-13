// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/ProvenanceRepository.h>

#include "BookStore.h"
#include "Rows.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Session;

ProvenanceRepository::ProvenanceRepository(Database &database)
    : m_database(database)
{
}

Result<std::optional<FieldProvenance>> ProvenanceRepository::get(BookId book,
                                                                 const QString &field) const
{
    return detail::withSession(m_database, [&](Session &session) {
        return detail::storedProvenance(session, book, field);
    });
}

Result<QList<FieldProvenance>> ProvenanceRepository::list(BookId book) const
{
    return detail::withSession(
        m_database, [&](Session &session) { return detail::loadProvenance(session, book); });
}

Result<bool> ProvenanceRepository::canSet(BookId book, const FieldProvenance &provenance) const
{
    return detail::withSession(m_database, [&](Session &session) -> Result<bool> {
        const Result<std::optional<FieldProvenance>> stored =
            detail::storedProvenance(session, book, provenance.field);
        if (!stored)
            return stored.error();
        return detail::mayReplace(stored.value(), provenance);
    });
}

Result<void> ProvenanceRepository::set(BookId book, const FieldProvenance &provenance, bool force)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<void> {
        DOGEAR_TRY(detail::requireBook(session, book, "save provenance"_L1));
        const Result<bool> applied = detail::applyProvenance(session, book, provenance, force);
        if (!applied)
            return applied.error();
        if (!applied.value()) {
            return makeError(ErrorCode::Conflict,
                             u"save provenance refused: the field comes from a stronger source "
                             u"or was edited by the user"_s);
        }
        return ok();
    });
}

Result<void> ProvenanceRepository::release(BookId book, const QString &field)
{
    return detail::withSession(m_database, [&](Session &session) -> Result<void> {
        DOGEAR_TRY(
            session.execute(u"DELETE FROM book_field_provenance WHERE book_id = ? AND field = ?"_s,
                            {book.value(), field}, "release provenance"_L1));
        return ok();
    });
}

} // namespace dogear::storage
