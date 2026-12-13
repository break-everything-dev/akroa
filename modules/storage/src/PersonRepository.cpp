// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/PersonRepository.h>

#include "Annotations.h"
#include "BookStore.h"
#include "Codes.h"
#include "Convert.h"
#include "Keys.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Owner;
using detail::Row;
using detail::Session;

namespace {

constexpr auto SaveOperation = "save person"_L1;
const QString PersonColumns = u"p.id, p.name, p.sort_name, p.birth_year, p.death_year, "
                              u"p.biography, p.portrait_source, p.portrait_key"_s;

Person readPerson(const Row &row)
{
    Person person;
    person.id = PersonId(row.int64(0));
    person.name = row.text(1);
    person.sortName = row.text(2);
    person.birthYear = row.integer(3);
    person.deathYear = row.integer(4);
    person.biography = row.text(5);
    person.portrait = {detail::coverSourceFromCode(row.integer(6)), row.text(7)};
    return person;
}

Result<Person> loadPerson(Session &session, qint64 id)
{
    std::optional<Person> person;
    DOGEAR_TRY(session.query(u"SELECT %1 FROM people p WHERE p.id = ?"_s.arg(PersonColumns), {id},
                             "load person"_L1, [&](const Row &row) { person = readPerson(row); }));
    if (!person)
        return makeError(ErrorCode::NotFound, u"load person failed: there is no such person"_s);
    Result<ExternalIds> ids = detail::loadExternalIds(session, Owner::Person, id);
    if (!ids)
        return ids.error();
    person->externalIds = std::move(ids).value();
    Result<QList<Link>> links = detail::loadLinks(session, Owner::Person, id);
    if (!links)
        return links.error();
    person->links = std::move(links).value();
    return *person;
}

Result<std::optional<Person>> loadIfFound(Session &session, qint64 id)
{
    if (id <= 0)
        return std::optional<Person>();
    Result<Person> person = loadPerson(session, id);
    if (!person)
        return person.error();
    return std::optional<Person>(std::move(person).value());
}

QString sortKeyOf(const Person &person)
{
    return detail::nameKey(person.sortName.isEmpty() ? person.name : person.sortName);
}

} // namespace

PersonRepository::PersonRepository(Database &database)
    : m_database(database)
{
}

Result<Person> PersonRepository::upsertByName(const Person &person)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<Person> {
        const Result<PersonId> id = detail::upsertPerson(session, person.name);
        if (!id)
            return id.error();
        const qint64 personId = id.value().value();
        const QVariant sortName = detail::dbText(person.sortName);
        const QVariant biography = detail::dbText(person.biography);
        const QVariant portraitKey = detail::dbText(person.portrait.storeKey);
        // Non-empty fields fill in or replace; empty ones keep what is stored.
        DOGEAR_TRY(session.execute(
            u"UPDATE people SET "
            u"sort_name = CASE WHEN ? <> '' THEN ? ELSE sort_name END, "
            u"sort_key = CASE WHEN ? <> '' THEN ? ELSE sort_key END, "
            u"birth_year = CASE WHEN ? <> 0 THEN ? ELSE birth_year END, "
            u"death_year = CASE WHEN ? <> 0 THEN ? ELSE death_year END, "
            u"biography = CASE WHEN ? <> '' THEN ? ELSE biography END, "
            u"portrait_source = CASE WHEN ? <> '' THEN ? ELSE portrait_source END, "
            u"portrait_key = CASE WHEN ? <> '' THEN ? ELSE portrait_key END "
            u"WHERE id = ?"_s,
            {sortName, sortName, sortName, detail::nameKey(person.sortName), person.birthYear,
             person.birthYear, person.deathYear, person.deathYear, biography, biography,
             portraitKey, detail::toCode(person.portrait.source), portraitKey, portraitKey,
             personId},
            SaveOperation));
        DOGEAR_TRY(detail::mergeAnnotations(session, Owner::Person, personId, person.externalIds,
                                            person.links));
        return loadPerson(session, personId);
    });
}

Result<Person> PersonRepository::update(const Person &person)
{
    const QString key = detail::nameKey(person.name);
    if (key.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"a person needs a name"_s);
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<Person> {
        const auto updated = session.execute(
            u"UPDATE people SET name = ?, name_key = ?, sort_name = ?, sort_key = ?, "
            u"birth_year = ?, death_year = ?, biography = ?, portrait_source = ?, "
            u"portrait_key = ? WHERE id = ?"_s,
            {person.name.simplified(), key, detail::dbText(person.sortName), sortKeyOf(person),
             person.birthYear, person.deathYear, detail::dbText(person.biography),
             detail::toCode(person.portrait.source), detail::dbText(person.portrait.storeKey),
             person.id.value()},
            SaveOperation);
        if (!updated)
            return updated.error();
        if (updated.value().rowsAffected == 0)
            return makeError(ErrorCode::NotFound, u"save person failed: there is no such person"_s);
        DOGEAR_TRY(detail::replaceAnnotations(session, Owner::Person, person.id.value(),
                                              person.externalIds, person.links));
        return loadPerson(session, person.id.value());
    });
}

Result<Person> PersonRepository::find(PersonId id) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) { return loadPerson(session, id.value()); });
}

Result<std::optional<Person>> PersonRepository::findByName(const QString &name) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<std::optional<Person>> {
            const QString key = detail::nameKey(name);
            const Result<QVariant> id =
                session.scalar(u"SELECT id FROM people WHERE name_key = ? UNION ALL "
                               u"SELECT person_id FROM person_aliases WHERE name_key = ?"_s,
                               {key, key}, "find person"_L1);
            if (!id)
                return id.error();
            return loadIfFound(session, id.value().toLongLong());
        });
}

Result<std::optional<Person>> PersonRepository::findByExternalId(const QString &scheme,
                                                                 const QString &value) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<std::optional<Person>> {
            const Result<qint64> id =
                detail::ownerByExternalId(session, Owner::Person, scheme, value);
            if (!id)
                return id.error();
            return loadIfFound(session, id.value());
        });
}

Result<QList<PersonFacet>>
PersonRepository::listWithBookCounts(std::optional<ContributorRole> role) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<QList<PersonFacet>> {
            QList<PersonFacet> facets;
            QVariantList bindings;
            QString roleCondition;
            if (role) {
                roleCondition = u" AND bc.role = ?"_s;
                bindings.append(detail::toCode(*role));
            }
            DOGEAR_TRY(session.query(
                u"SELECT %1, COUNT(DISTINCT bc.book_id) FROM people p "
                u"JOIN book_contributors bc ON bc.person_id = p.id%2 "
                u"JOIN books b ON b.id = bc.book_id AND b.binned_at IS NULL "
                u"GROUP BY p.id ORDER BY p.sort_key, p.id"_s.arg(PersonColumns, roleCondition),
                bindings, "list people"_L1,
                [&](const Row &row) { facets.append({readPerson(row), row.integer(8)}); },
                detail::StatementCache::Transient));
            for (PersonFacet &facet : facets) {
                Result<ExternalIds> ids =
                    detail::loadExternalIds(session, Owner::Person, facet.person.id.value());
                if (!ids)
                    return ids.error();
                facet.person.externalIds = std::move(ids).value();
                Result<QList<Link>> links =
                    detail::loadLinks(session, Owner::Person, facet.person.id.value());
                if (!links)
                    return links.error();
                facet.person.links = std::move(links).value();
            }
            return facets;
        });
}

} // namespace dogear::storage
