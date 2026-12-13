// SPDX-License-Identifier: GPL-3.0-or-later
#include "PersonDetails.h"

#include "AppContext.h"
#include "BookRows.h"
#include "Enums.h"

#include <dogear/catalog/LinkResolver.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/PersonRepository.h>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

QList<QVariantMap> linkRows(const QList<Link> &links)
{
    QList<QVariantMap> rows;
    for (const Link &l : links)
        rows.append({{u"kind"_s, static_cast<int>(l.kind)},
                     {u"url"_s, l.url.toString()},
                     {u"label"_s, l.label}});
    return rows;
}

} // namespace

PersonDetails::PersonDetails(QObject *parent)
    : QObject(parent)
    , m_context(AppContext::current())
    , m_written(new RoleListModel(bookRoleNames(), this))
    , m_narrated(new RoleListModel(bookRoleNames(), this))
    , m_links(new RoleListModel({"kind", "url", "label"}, this))
{
    if (m_context)
        connect(m_context, &AppContext::libraryChanged, this, &PersonDetails::refresh);
}

void PersonDetails::setPersonId(int personId)
{
    if (personId == m_personId)
        return;
    m_personId = personId;
    Q_EMIT inputChanged();
    refresh();
}

void PersonDetails::refresh()
{
    namespace Load = qmlenums::LoadStatus;
    if (!m_context || m_personId <= 0) {
        m_status = Load::Idle;
        Q_EMIT detailsChanged();
        return;
    }
    const PersonId id(m_personId);
    const auto person = storage::PersonRepository(m_context->database()).find(id);
    if (!person) {
        m_status = Load::Error;
        Q_EMIT detailsChanged();
        return;
    }
    const Person &p = person.value();
    m_name = p.name;
    m_biography = p.biography;
    m_birthYear = p.birthYear;
    m_deathYear = p.deathYear;
    m_portraitUrl = coverUrl(p.portrait, m_context->coversDirectory());
    const RowContext rc = m_context->rowContext();
    m_written->setRows(
        bookRows(m_context->books().booksByPerson(id, ContributorRole::Author).valueOr({}), rc));
    m_narrated->setRows(
        bookRows(m_context->books().booksByPerson(id, ContributorRole::Narrator).valueOr({}), rc));
    m_links->setRows(linkRows(p.links));
    m_status = Load::Ready;
    Q_EMIT detailsChanged();
    if (p.links.isEmpty() && p.externalIds.contains(externalid::LibriVox))
        resolveLinks(p.externalIds.value(externalid::LibriVox));
}

void PersonDetails::resolveLinks(const QString &libriVoxId)
{
    catalog::LinkResolver &resolver = m_context->links();
    if (!resolver.config().thirdPartyLookupsAllowed)
        return; // ADR-018: only with the listener's consent
    const int person = m_personId;
    resolver.linksForLibriVoxAuthor(libriVoxId, this,
                                    [this, person](const Result<catalog::EntityLinks> &found) {
                                        if (found && person == m_personId)
                                            m_links->setRows(linkRows(found.value().links));
                                    });
}

} // namespace dogear::app
