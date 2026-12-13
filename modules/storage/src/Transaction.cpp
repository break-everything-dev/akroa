// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/Transaction.h>

#include "Session.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

Transaction::Transaction(Database &database, TransactionMode mode)
    : m_database(database)
{
    const Result<detail::Session *> session = detail::Session::current(database);
    if (!session) {
        m_error = session.error();
        return;
    }
    if (const Result<void> begun = session.value()->begin(mode); !begun) {
        m_error = begun.error();
        return;
    }
    m_active = true;
}

Transaction::~Transaction()
{
    rollback();
}

Result<void> Transaction::commit()
{
    if (!m_active)
        return makeError(ErrorCode::InvalidArgument, u"the transaction is not active"_s);
    m_active = false;
    const Result<detail::Session *> session = detail::Session::current(m_database);
    if (!session)
        return session.error();
    return session.value()->commit();
}

void Transaction::rollback()
{
    if (!m_active)
        return;
    m_active = false;
    if (const Result<detail::Session *> session = detail::Session::current(m_database))
        session.value()->rollback();
}

} // namespace dogear::storage
