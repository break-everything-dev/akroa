// SPDX-License-Identifier: GPL-3.0-or-later
#include "FacetModel.h"

#include "AppContext.h"
#include "Enums.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/PersonRepository.h>
#include <dogear/storage/SeriesRepository.h>
#include <dogear/storage/TagRepository.h>

#include <QMap>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

QVariantMap facetRow(qint64 id, const QString &name, int bookCount)
{
    return {{u"facetId"_s, static_cast<int>(id)},
            {u"name"_s, name},
            {u"bookCount"_s, bookCount},
            {u"coverUrl"_s, QUrl()}};
}

} // namespace

FacetModel::FacetModel(QObject *parent)
    : RoleListModel({"facetId", "name", "bookCount", "coverUrl"}, parent)
    , m_context(AppContext::current())
{
    connect(this, &FacetModel::inputChanged, this, &FacetModel::rebuild);
    if (m_context)
        connect(m_context, &AppContext::libraryChanged, this, &FacetModel::rebuild);
    rebuild();
}

void FacetModel::rebuild()
{
    namespace Facet = qmlenums::FacetKind;
    if (!m_context)
        return;
    storage::Database &db = m_context->database();
    QList<QVariantMap> rows;
    switch (m_kind) {
    case Facet::Authors:
    case Facet::Narrators: {
        const ContributorRole role =
            m_kind == Facet::Authors ? ContributorRole::Author : ContributorRole::Narrator;
        for (const storage::PersonFacet &f :
             storage::PersonRepository(db).listWithBookCounts(role).valueOr({}))
            rows.append(facetRow(f.person.id.value(), f.person.name, f.bookCount));
        break;
    }
    case Facet::Series:
        for (const storage::SeriesFacet &f :
             storage::SeriesRepository(db).listWithBookCounts().valueOr({}))
            rows.append(facetRow(f.series.id.value(), f.series.name, f.bookCount));
        break;
    case Facet::Languages: {
        QMap<QString, int> counts;
        for (const storage::LibraryEntry &e : m_context->books().list({}).valueOr({})) {
            if (!e.book.language.isEmpty())
                ++counts[e.book.language];
        }
        int position = 0;
        for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
            rows.append(facetRow(++position, it.key(), it.value()));
        break;
    }
    default: {
        const TagKind kind = m_kind == Facet::Genres ? TagKind::Genre
            : m_kind == Facet::Topics                ? TagKind::Topic
            : m_kind == Facet::AgeGroups             ? TagKind::AgeGroup
                                                     : TagKind::Custom;
        for (const storage::TagFacet &f :
             storage::TagRepository(db).listWithBookCounts(kind).valueOr({}))
            rows.append(facetRow(f.tag.id.value(), f.tag.name, f.bookCount));
        break;
    }
    }
    const QString needle = m_filterText.trimmed();
    if (!needle.isEmpty()) {
        rows.removeIf([&needle](const QVariantMap &row) {
            return !row.value(u"name"_s).toString().contains(needle, Qt::CaseInsensitive);
        });
    }
    setRows(rows);
    m_status = rows.isEmpty() ? qmlenums::LoadStatus::Empty : qmlenums::LoadStatus::Ready;
    Q_EMIT statusChanged();
}

} // namespace dogear::app
