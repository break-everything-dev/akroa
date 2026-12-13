// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <QPointer>

namespace dogear::app {

class AppContext;

/// Instantiable QML type `FacetModel { kind; filterText }`: the authors,
/// narrators, series, genres, topics, age groups, languages or tags of the
/// library with their book counts (roles `facetId, name, bookCount,
/// coverUrl`). A row's `name` or `facetId` is what BookListModel.facetValue
/// takes. Languages have no stored id; their facetId is a position.
class FacetModel : public RoleListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int kind MEMBER m_kind NOTIFY inputChanged)
    Q_PROPERTY(QString filterText MEMBER m_filterText NOTIFY inputChanged)
    Q_PROPERTY(int status READ status NOTIFY statusChanged)

public:
    explicit FacetModel(QObject *parent = nullptr);
    [[nodiscard]] int status() const { return m_status; }
    /// Re-reads now (normally on input or library changes).
    void rebuild();

Q_SIGNALS:
    void inputChanged();
    void statusChanged();

private:
    QPointer<AppContext> m_context;
    int m_kind = 0;
    QString m_filterText;
    int m_status = 0;
};

} // namespace dogear::app
