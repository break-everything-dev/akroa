// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/storage/SeriesRepository.h>

#include "Annotations.h"
#include "BookStore.h"
#include "Convert.h"
#include "Keys.h"
#include "Try.h"

using namespace Qt::StringLiterals;

namespace dogear::storage {

using detail::Owner;
using detail::Row;
using detail::Session;

namespace {

Result<Series> loadSeries(Session &session, qint64 id)
{
    std::optional<Series> series;
    DOGEAR_TRY(session.query(u"SELECT id, name, description FROM series WHERE id = ?"_s, {id},
                             "load series"_L1, [&](const Row &row) {
                                 series = Series{
                                     SeriesId(row.int64(0)), row.text(1), row.text(2), {}, {}};
                             }));
    if (!series)
        return makeError(ErrorCode::NotFound, u"load series failed: there is no such series"_s);
    Result<ExternalIds> ids = detail::loadExternalIds(session, Owner::Series, id);
    if (!ids)
        return ids.error();
    series->externalIds = std::move(ids).value();
    Result<QList<Link>> links = detail::loadLinks(session, Owner::Series, id);
    if (!links)
        return links.error();
    series->links = std::move(links).value();
    return *series;
}

Result<std::optional<Series>> loadIfFound(Session &session, qint64 id)
{
    if (id <= 0)
        return std::optional<Series>();
    Result<Series> series = loadSeries(session, id);
    if (!series)
        return series.error();
    return std::optional<Series>(std::move(series).value());
}

} // namespace

SeriesRepository::SeriesRepository(Database &database)
    : m_database(database)
{
}

Result<Series> SeriesRepository::upsertByName(const Series &series)
{
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<Series> {
        const Result<SeriesId> id = detail::upsertSeries(session, series.name);
        if (!id)
            return id.error();
        const qint64 seriesId = id.value().value();
        if (!series.description.isEmpty()) {
            DOGEAR_TRY(session.execute(u"UPDATE series SET description = ? WHERE id = ?"_s,
                                       {series.description, seriesId}, "save series"_L1));
        }
        DOGEAR_TRY(detail::mergeAnnotations(session, Owner::Series, seriesId, series.externalIds,
                                            series.links));
        return loadSeries(session, seriesId);
    });
}

Result<Series> SeriesRepository::update(const Series &series)
{
    const QString key = detail::nameKey(series.name);
    if (key.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"a series needs a name"_s);
    return detail::inWriteTransaction(m_database, [&](Session &session) -> Result<Series> {
        const auto updated = session.execute(
            u"UPDATE series SET name = ?, name_key = ?, description = ? WHERE id = ?"_s,
            {series.name.simplified(), key, detail::dbText(series.description), series.id.value()},
            "save series"_L1);
        if (!updated)
            return updated.error();
        if (updated.value().rowsAffected == 0)
            return makeError(ErrorCode::NotFound, u"save series failed: there is no such series"_s);
        DOGEAR_TRY(detail::replaceAnnotations(session, Owner::Series, series.id.value(),
                                              series.externalIds, series.links));
        return loadSeries(session, series.id.value());
    });
}

Result<Series> SeriesRepository::find(SeriesId id) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) { return loadSeries(session, id.value()); });
}

Result<std::optional<Series>> SeriesRepository::findByName(const QString &name) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<std::optional<Series>> {
            const Result<QVariant> id =
                session.scalar(u"SELECT id FROM series WHERE name_key = ?"_s,
                               {detail::nameKey(name)}, "find series"_L1);
            if (!id)
                return id.error();
            return loadIfFound(session, id.value().toLongLong());
        });
}

Result<std::optional<Series>> SeriesRepository::findByExternalId(const QString &scheme,
                                                                 const QString &value) const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<std::optional<Series>> {
            const Result<qint64> id =
                detail::ownerByExternalId(session, Owner::Series, scheme, value);
            if (!id)
                return id.error();
            return loadIfFound(session, id.value());
        });
}

Result<QList<SeriesFacet>> SeriesRepository::listWithBookCounts() const
{
    return detail::inReadTransaction(
        m_database, [&](Session &session) -> Result<QList<SeriesFacet>> {
            QList<std::pair<qint64, int>> counts;
            DOGEAR_TRY(session.query(u"SELECT s.id, COUNT(DISTINCT bs.book_id) FROM series s "
                                     u"JOIN book_series bs ON bs.series_id = s.id "
                                     u"JOIN books b ON b.id = bs.book_id AND b.binned_at IS NULL "
                                     u"GROUP BY s.id ORDER BY s.name_key, s.id"_s,
                                     {}, "list series"_L1, [&](const Row &row) {
                                         counts.append({row.int64(0), row.integer(1)});
                                     }));
            QList<SeriesFacet> facets;
            for (const auto &[id, count] : counts) {
                Result<Series> series = loadSeries(session, id);
                if (!series)
                    return series.error();
                facets.append({std::move(series).value(), count});
            }
            return facets;
        });
}

} // namespace dogear::storage
