// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <QPointer>

namespace dogear::app {

class AppContext;

/// Instantiable QML type `BookListModel`: a filtered, sorted, paged list of
/// local books with the contract's book roles. Pages of PageSize rows are
/// loaded as views ask for more (fetchMore); a change of any input or of the
/// library re-queries the rows already loaded.
///
/// Not mapped yet: facetKind/facetValue (needs the library module's facets).
class BookListModel : public RoleListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString filterText MEMBER m_filterText NOTIFY inputChanged)
    Q_PROPERTY(int readingStatusFilter MEMBER m_readingStatusFilter NOTIFY inputChanged)
    Q_PROPERTY(int sort MEMBER m_sort NOTIFY inputChanged)
    Q_PROPERTY(bool descending MEMBER m_descending NOTIFY inputChanged)
    Q_PROPERTY(int personId MEMBER m_personId NOTIFY inputChanged)
    Q_PROPERTY(int seriesId MEMBER m_seriesId NOTIFY inputChanged)
    Q_PROPERTY(int tagId MEMBER m_tagId NOTIFY inputChanged)
    Q_PROPERTY(int facetKind MEMBER m_facetKind NOTIFY inputChanged)
    Q_PROPERTY(QString facetValue MEMBER m_facetValue NOTIFY inputChanged)
    Q_PROPERTY(bool includeMissing MEMBER m_includeMissing NOTIFY inputChanged)
    Q_PROPERTY(bool missingOnly MEMBER m_missingOnly NOTIFY inputChanged)
    Q_PROPERTY(int status READ status NOTIFY statusChanged)

public:
    static constexpr int PageSize = 100;

    explicit BookListModel(QObject *parent = nullptr);

    [[nodiscard]] int status() const { return m_status; }
    [[nodiscard]] bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

    /// Queries now instead of on the next event-loop turn (tests).
    void rebuildNow();

Q_SIGNALS:
    void inputChanged();
    void statusChanged();

private:
    void schedule();

    QPointer<AppContext> m_context;
    QString m_filterText;
    int m_readingStatusFilter = -1;
    int m_sort = 3; // BookSort.LastPlayed, as the mock
    bool m_descending = true;
    int m_personId = 0;
    int m_seriesId = 0;
    int m_tagId = 0;
    int m_facetKind = -1;
    QString m_facetValue;
    bool m_includeMissing = true;
    bool m_missingOnly = false;
    int m_status = 0;
    int m_limit = PageSize;
    int m_total = 0;
    bool m_scheduled = false;
};

} // namespace dogear::app
